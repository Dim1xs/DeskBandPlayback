#include "MediaSession.h"

#include "AudioVolume.h"

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>

using namespace winrt;
using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Storage::Streams;

namespace
{
constexpr int kPollIntervalMs = 500;

enum class Command : int
{
    None = 0,
    TogglePlayPause = 1,
    PreviousTrack = 2,
    NextTrack = 3,
    Seek = 4,
    SetVolume = 7,
    ToggleMute = 8,
};

std::shared_ptr<std::vector<uint8_t>> ReadThumbnail(IRandomAccessStreamReference const& reference)
{
    auto stream = reference.OpenReadAsync().get();
    if (!stream)
    {
        return nullptr;
    }

    const uint64_t size = stream.Size();
    if (size == 0 || size > 16ull * 1024 * 1024)
    {
        return nullptr;
    }

    DataReader reader(stream);
    reader.InputStreamOptions(InputStreamOptions::None);

    const uint32_t loaded = reader.LoadAsync(static_cast<uint32_t>(size)).get();
    if (loaded == 0)
    {
        return nullptr;
    }

    auto bytes = std::make_shared<std::vector<uint8_t>>(loaded);
    reader.ReadBytes(winrt::array_view<uint8_t>(bytes->data(), bytes->data() + bytes->size()));
    return bytes;
}

std::wstring ToWString(hstring const& value)
{
    return std::wstring(value.c_str(), value.size());
}

bool SameBytes(const std::vector<uint8_t>& bytes,
               const std::shared_ptr<const std::vector<uint8_t>>& existing)
{
    return existing && existing->size() == bytes.size() &&
           std::equal(bytes.begin(), bytes.end(), existing->begin());
}

bool SameVisualState(PlaybackSnapshot const& a, PlaybackSnapshot const& b)
{
    return a.hasSession == b.hasSession &&
           a.isPlaying == b.isPlaying &&
           a.title == b.title &&
           a.artist == b.artist &&
           a.album == b.album &&
           a.sourceAppId == b.sourceAppId &&
           a.playbackType == b.playbackType &&
           a.hasVolume == b.hasVolume &&
           a.muted == b.muted &&
           static_cast<int>(a.volume * 100.0f) == static_cast<int>(b.volume * 100.0f) &&
           a.artToken == b.artToken &&
           a.durationMs == b.durationMs &&
           (a.positionMs / 1000) == (b.positionMs / 1000);
}
} // namespace

CMediaSession::CMediaSession() = default;

CMediaSession::~CMediaSession()
{
    Stop();
}

void CMediaSession::Start(HWND notifyWindow)
{
    if (m_thread)
    {
        return;
    }

    m_hwnd = notifyWindow;
    m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    m_wakeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_stopEvent || !m_wakeEvent)
    {
        Stop();
        return;
    }

    m_thread = CreateThread(nullptr, 0, &CMediaSession::ThreadProc, this, 0, nullptr);
    if (!m_thread)
    {
        Stop();
    }
}

void CMediaSession::Stop()
{
    if (m_stopEvent)
    {
        SetEvent(m_stopEvent);
    }

    if (m_thread)
    {
        WaitForSingleObject(m_thread, INFINITE);
        CloseHandle(m_thread);
        m_thread = nullptr;
    }

    if (m_stopEvent)
    {
        CloseHandle(m_stopEvent);
        m_stopEvent = nullptr;
    }

    if (m_wakeEvent)
    {
        CloseHandle(m_wakeEvent);
        m_wakeEvent = nullptr;
    }

    m_hwnd = nullptr;
}

std::shared_ptr<const PlaybackSnapshot> CMediaSession::TakeLatest()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_postPending = false;
    auto snapshot = std::move(m_latest);
    m_latest.reset();
    return snapshot;
}

void CMediaSession::TogglePlayPause()
{
    m_command = static_cast<int>(Command::TogglePlayPause);
    if (m_wakeEvent)
    {
        SetEvent(m_wakeEvent);
    }
}

void CMediaSession::PreviousTrack()
{
    m_command = static_cast<int>(Command::PreviousTrack);
    if (m_wakeEvent)
    {
        SetEvent(m_wakeEvent);
    }
}

void CMediaSession::NextTrack()
{
    m_command = static_cast<int>(Command::NextTrack);
    if (m_wakeEvent)
    {
        SetEvent(m_wakeEvent);
    }
}

void CMediaSession::SeekTo(long long positionMs)
{
    m_seekMs = positionMs < 0 ? 0 : positionMs;
    m_command = static_cast<int>(Command::Seek);
    if (m_wakeEvent)
    {
        SetEvent(m_wakeEvent);
    }
}

void CMediaSession::SetVolume(float level)
{
    m_volumeLevel = std::clamp(level, 0.0f, 1.0f);
    m_command = static_cast<int>(Command::SetVolume);
    if (m_wakeEvent)
    {
        SetEvent(m_wakeEvent);
    }
}

void CMediaSession::ToggleMute()
{
    m_command = static_cast<int>(Command::ToggleMute);
    if (m_wakeEvent)
    {
        SetEvent(m_wakeEvent);
    }
}

void CMediaSession::Publish(std::shared_ptr<const PlaybackSnapshot> snapshot)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latest = std::move(snapshot);
    }

    if (!m_postPending.exchange(true))
    {
        if (!PostMessageW(m_hwnd, WM_DESKBAND_PLAYBACK_UPDATED, 0, 0))
        {
            m_postPending = false;
        }
    }
}

DWORD WINAPI CMediaSession::ThreadProc(LPVOID param)
{
    auto self = static_cast<CMediaSession*>(param);

    bool apartmentInitialized = false;
    try
    {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        apartmentInitialized = true;
    }
    catch (...)
    {
        return 0;
    }

    self->Run();

    if (apartmentInitialized)
    {
        try
        {
            winrt::uninit_apartment();
        }
        catch (...)
        {
        }
    }
    return 0;
}

void CMediaSession::Run()
{
    GlobalSystemMediaTransportControlsSessionManager manager{ nullptr };
    GlobalSystemMediaTransportControlsSession session{ nullptr };

    CSystemVolume volume;
    volume.Initialize();
    float lastVolume = -1.0f;
    bool lastMuted = false;
    bool lastHasVolume = false;

    std::wstring lastKey;
    std::shared_ptr<const std::vector<uint8_t>> art;
    uint64_t artToken = 0;
    uint64_t artGeneration = 0;
    int artRefreshTicks = 0;
    int artRetryTicks = 0;

    long long lastPositionTicks = -1;
    long long lastPollTime = 0;

    PlaybackSnapshot last;
    bool haveLast = false;

    const auto clearArt = [&]()
    {
        if (art)
        {
            art.reset();
            artToken = ++artGeneration;
        }
    };

    HANDLE handles[2] = { m_stopEvent, m_wakeEvent };

    while (WaitForMultipleObjects(2, handles, FALSE, kPollIntervalMs) != WAIT_OBJECT_0)
    {
        const Command command =
            static_cast<Command>(m_command.exchange(static_cast<int>(Command::None)));

        if (command == Command::SetVolume)
        {
            volume.SetLevel(m_volumeLevel.load());
        }
        else if (command == Command::ToggleMute)
        {
            float level = 0.0f;
            bool muted = false;
            if (volume.Get(level, muted))
            {
                volume.SetMuted(!muted);
            }
        }
        else if (session && command != Command::None)
        {
            try
            {
                switch (command)
                {
                case Command::TogglePlayPause:
                    session.TryTogglePlayPauseAsync().get();
                    break;
                case Command::PreviousTrack:
                    session.TrySkipPreviousAsync().get();
                    break;
                case Command::NextTrack:
                    session.TrySkipNextAsync().get();
                    break;
                case Command::Seek:
                    // The projection takes 100 ns ticks.
                    session.TryChangePlaybackPositionAsync(m_seekMs.load() * 10000).get();
                    break;
                default:
                    break;
                }
            }
            catch (...)
            {
            }
        }

        PlaybackSnapshot snapshot;

        try
        {
            if (!manager)
            {
                manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
            }
            if (manager)
            {
                session = manager.GetCurrentSession();
            }
        }
        catch (...)
        {
            manager = nullptr;
            session = nullptr;
        }

        if (!session)
        {
            lastKey.clear();
            clearArt();
            artRefreshTicks = 0;
            artRetryTicks = 0;
            lastPositionTicks = -1;
            snapshot.hasSession = false;
        }
        else
        {
            try
            {
                snapshot.hasSession = true;
                snapshot.sourceAppId = ToWString(session.SourceAppUserModelId());

                double playbackRate = 1.0;
                auto playbackInfo = session.GetPlaybackInfo();
                if (playbackInfo)
                {
                    snapshot.isPlaying =
                        playbackInfo.PlaybackStatus() ==
                        GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
                    if (auto rate = playbackInfo.PlaybackRate())
                    {
                        playbackRate = rate.Value();
                    }
                }
                if (!(playbackRate > 0.0))
                {
                    playbackRate = 1.0;
                }

                auto timeline = session.GetTimelineProperties();
                if (timeline)
                {
                    const long long start = timeline.StartTime().count();
                    const long long end = timeline.EndTime().count();
                    const long long rawPosition = timeline.Position().count();
                    const long long now = winrt::clock::now().time_since_epoch().count();
                    long long position = rawPosition;

                    if (snapshot.isPlaying)
                    {
                        const long long updated =
                            timeline.LastUpdatedTime().time_since_epoch().count();
                        bool extrapolated = false;
                        if (updated > 0 && now > updated)
                        {
                            const long long elapsed = now - updated;
                            if (elapsed < 3600LL * 10000000LL)
                            {
                                position += static_cast<long long>(
                                    static_cast<double>(elapsed) * playbackRate);
                                extrapolated = true;
                            }
                        }

                        if (!extrapolated && rawPosition == lastPositionTicks &&
                            lastPollTime > 0 && now > lastPollTime)
                        {
                            position += now - lastPollTime;
                        }
                    }

                    lastPositionTicks = rawPosition;
                    lastPollTime = now;

                    if (end > start)
                    {
                        position = std::clamp(position, start, end);
                    }
                    snapshot.durationMs = (end - start) / 10000;
                    snapshot.positionMs = (position - start) / 10000;
                }
                else
                {
                    lastPositionTicks = -1;
                }

                auto properties = session.TryGetMediaPropertiesAsync().get();
                if (properties)
                {
                    snapshot.title = ToWString(properties.Title());
                    snapshot.artist = ToWString(properties.Artist());
                    snapshot.album = ToWString(properties.AlbumTitle());
                    if (snapshot.artist.empty())
                    {
                        snapshot.artist = ToWString(properties.AlbumArtist());
                    }
                    if (auto type = properties.PlaybackType())
                    {
                        snapshot.playbackType = static_cast<int>(type.Value());
                    }

                    const std::wstring key =
                        snapshot.sourceAppId + L'\x1f' + snapshot.title + L'\x1f' +
                        snapshot.artist + L'\x1f' + snapshot.album;
                    const bool keyChanged = key != lastKey;

                    if (keyChanged)
                    {
                        lastKey = key;
                        clearArt();
                        artRefreshTicks = 8; // watch ~4 s for a late thumbnail
                        artRetryTicks = 0;
                    }

                    const bool refreshDue =
                        artRefreshTicks > 0 && (artRefreshTicks % 2) == 0;
                    const bool retryDue = !art && artRetryTicks <= 0;

                    if (keyChanged || refreshDue || retryDue)
                    {
                        artRetryTicks = 12; // ~6 seconds
                        auto thumbnail = properties.Thumbnail();
                        if (thumbnail)
                        {
                            try
                            {
                                auto bytes = ReadThumbnail(thumbnail);
                                if (bytes && !bytes->empty() &&
                                    !SameBytes(*bytes, art))
                                {
                                    art = bytes;
                                    artToken = ++artGeneration;
                                    snapshot.art = bytes;
                                    artRetryTicks = 0;
                                }
                            }
                            catch (...)
                            {
                            }
                        }
                    }
                    else if (!art && artRetryTicks > 0)
                    {
                        --artRetryTicks;
                    }

                    if (artRefreshTicks > 0)
                    {
                        --artRefreshTicks;
                    }
                }
            }
            catch (...)
            {
                session = nullptr;
                lastKey.clear();
                clearArt();
                artRefreshTicks = 0;
                artRetryTicks = 0;
                lastPositionTicks = -1;
                snapshot = PlaybackSnapshot{};
            }
        }

        float level = 1.0f;
        bool muted = false;
        if (volume.Get(level, muted))
        {
            lastHasVolume = true;
            lastVolume = level;
            lastMuted = muted;
        }
        snapshot.hasVolume = lastHasVolume;
        snapshot.volume = lastVolume < 0.0f ? 1.0f : lastVolume;
        snapshot.muted = lastMuted;

        snapshot.artToken = artToken;

        if (!haveLast || !SameVisualState(snapshot, last) || snapshot.art)
        {
            last = snapshot;
            haveLast = true;
            Publish(std::make_shared<PlaybackSnapshot>(std::move(snapshot)));
        }
    }
}
