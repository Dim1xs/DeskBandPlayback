#pragma once

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#define WM_DESKBAND_PLAYBACK_UPDATED (WM_APP + 42)

struct PlaybackSnapshot
{
    bool        hasSession = false;
    bool        isPlaying  = false;
    std::wstring title;
    std::wstring artist;
    std::wstring album;
    std::wstring sourceAppId;
    long long   positionMs = 0;
    long long   durationMs = 0;

    int         playbackType = 0;   // Windows.Media.MediaPlaybackType

    bool        hasVolume = false;
    float       volume = 1.0f;
    bool        muted = false;

    uint64_t                                  artToken = 0;
    std::shared_ptr<const std::vector<uint8_t>> art;
};

class CMediaSession
{
public:
    CMediaSession();
    ~CMediaSession();

    CMediaSession(const CMediaSession&) = delete;
    CMediaSession& operator=(const CMediaSession&) = delete;

    void Start(HWND notifyWindow);
    void Stop();

    std::shared_ptr<const PlaybackSnapshot> TakeLatest();

    void TogglePlayPause();
    void PreviousTrack();
    void NextTrack();
    void SeekTo(long long positionMs);
    void SetVolume(float level);
    void ToggleMute();

private:
    static DWORD WINAPI ThreadProc(LPVOID param);
    void Run();
    void Publish(std::shared_ptr<const PlaybackSnapshot> snapshot);

    HWND      m_hwnd      = nullptr;
    HANDLE    m_stopEvent = nullptr;
    HANDLE    m_wakeEvent = nullptr;
    HANDLE    m_thread    = nullptr;
    std::mutex m_mutex;
    std::shared_ptr<const PlaybackSnapshot> m_latest;
    std::atomic<bool> m_postPending{ false };
    std::atomic<int>  m_command{ 0 };
    std::atomic<long long> m_seekMs{ 0 };
    std::atomic<float> m_volumeLevel{ 1.0f };
};
