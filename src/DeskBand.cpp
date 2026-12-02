#include <windows.h>
#include <windowsx.h>
#include <uxtheme.h>
#include <gdiplus.h>
#include <shlwapi.h>

#include <algorithm>
#include <cwctype>

#include "DeskBand.h"
#include "Renderer.h"
#include "SettingsDialog.h"
#include "Flyout.h"

#define RECTWIDTH(x)   ((x).right - (x).left)
#define RECTHEIGHT(x)  ((x).bottom - (x).top)

namespace
{
std::wstring SourceDisplayName(const std::wstring& appId)
{
    if (appId.empty())
    {
        return L"";
    }

    std::wstring lower = appId;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });

    struct Mapping
    {
        const wchar_t* token;
        const wchar_t* name;
    };
    static const Mapping mappings[] = {
        { L"spotify",     L"Spotify" },
        { L"zunemusic",   L"Media Player" },
        { L"mediaplayer", L"Media Player" },
        { L"wmplayer",    L"Windows Media Player" },
        { L"msedge",      L"Edge" },
        { L"chrome",      L"Chrome" },
        { L"firefox",     L"Firefox" },
        { L"librewolf",   L"LibreWolf" },
        { L"opera",       L"Opera" },
        { L"brave",       L"Brave" },
        { L"vivaldi",     L"Vivaldi" },
        { L"vlc",         L"VLC" },
        { L"aimp",        L"AIMP" },
        { L"musicbee",    L"MusicBee" },
        { L"foobar",      L"foobar2000" },
        { L"telegram",    L"Telegram" },
        { L"yandex",      L"Yandex Music" },
        { L"itunes",      L"iTunes" },
        { L"groove",      L"Groove" },
        { L"deezer",      L"Deezer" },
        { L"tidal",       L"TIDAL" },
        { L"amazonmusic", L"Amazon Music" },
        { L"soundcloud",  L"SoundCloud" },
        { L"potplayer",   L"PotPlayer" },
    };

    for (const Mapping& mapping : mappings)
    {
        if (lower.find(mapping.token) != std::wstring::npos)
        {
            return mapping.name;
        }
    }

    std::wstring name = appId;
    const size_t cut = name.find_last_of(L"\\/!");
    if (cut != std::wstring::npos && cut + 1 < name.size())
    {
        name = name.substr(cut + 1);
    }
    if (name.size() > 4 &&
        _wcsicmp(name.c_str() + name.size() - 4, L".exe") == 0)
    {
        name.resize(name.size() - 4);
    }
    if (name.empty())
    {
        name = appId;
    }
    if (!name.empty())
    {
        name[0] = static_cast<wchar_t>(std::towupper(name[0]));
    }
    return name;
}
} // namespace

extern long         g_cDllRef;
extern HINSTANCE    g_hInst;
constexpr int kMinBandWidth = 180;

extern CLSID CLSID_DeskBandPlayback;

static const WCHAR g_szDeskBandPlaybackClass[] = L"DeskBandPlaybackClass";

//
// GDI+ is process-wide; keep it alive while any band instance exists.
//
static ULONG_PTR g_gdiplusToken = 0;
static LONG      g_gdiplusUsers = 0;
constexpr UINT_PTR kScrollTimerId = 1001;

static void AcquireGdiplus()
{
    if (InterlockedIncrement(&g_gdiplusUsers) == 1)
    {
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr) != Gdiplus::Ok)
        {
            g_gdiplusToken = 0;
        }
    }
}

static void ReleaseGdiplus()
{
    if (InterlockedDecrement(&g_gdiplusUsers) == 0 && g_gdiplusToken)
    {
        Gdiplus::GdiplusShutdown(g_gdiplusToken);
        g_gdiplusToken = 0;
    }
}

CDeskBand::CDeskBand() :
    m_cRef(1), m_pSite(NULL), m_pInputObjectSite(NULL), m_fHasFocus(FALSE), m_fIsDirty(FALSE),
    m_fCompositionEnabled(FALSE), m_dwBandID(0), m_hwnd(NULL), m_hwndParent(NULL)
{
    AcquireGdiplus();
    m_settings.Load();
    InterlockedIncrement(&g_cDllRef);
}

CDeskBand::~CDeskBand()
{
    m_media.Stop();
    m_art.reset();
    ReleaseGdiplus();

    if (m_pSite)
    {
        m_pSite->Release();
    }
    if (m_pInputObjectSite)
    {
        m_pInputObjectSite->Release();
    }
    InterlockedDecrement(&g_cDllRef);
}

//
// IUnknown
//
STDMETHODIMP CDeskBand::QueryInterface(REFIID riid, void **ppv)
{
    HRESULT hr = S_OK;

    if (IsEqualIID(IID_IUnknown, riid)       ||
        IsEqualIID(IID_IOleWindow, riid)     ||
        IsEqualIID(IID_IDockingWindow, riid) ||
        IsEqualIID(IID_IDeskBand, riid)      ||
        IsEqualIID(IID_IDeskBand2, riid))
    {
        *ppv = static_cast<IOleWindow *>(this);
    }
    else if (IsEqualIID(IID_IPersist, riid) ||
             IsEqualIID(IID_IPersistStream, riid))
    {
        *ppv = static_cast<IPersist *>(this);
    }
    else if (IsEqualIID(IID_IObjectWithSite, riid))
    {
        *ppv = static_cast<IObjectWithSite *>(this);
    }
    else if (IsEqualIID(IID_IInputObject, riid))
    {
        *ppv = static_cast<IInputObject *>(this);
    }
    else
    {
        hr = E_NOINTERFACE;
        *ppv = NULL;
    }

    if (*ppv)
    {
        AddRef();
    }

    return hr;
}

STDMETHODIMP_(ULONG) CDeskBand::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) CDeskBand::Release()
{
    ULONG cRef = InterlockedDecrement(&m_cRef);
    if (0 == cRef)
    {
        delete this;
    }

    return cRef;
}

//
// IOleWindow
//
STDMETHODIMP CDeskBand::GetWindow(HWND *phwnd)
{
    *phwnd = m_hwnd;
    return S_OK;
}

STDMETHODIMP CDeskBand::ContextSensitiveHelp(BOOL)
{
    return E_NOTIMPL;
}

//
// IDockingWindow
//
STDMETHODIMP CDeskBand::ShowDW(BOOL fShow)
{
    if (m_hwnd)
    {
        ShowWindow(m_hwnd, fShow ? SW_SHOW : SW_HIDE);
    }

    return S_OK;
}

STDMETHODIMP CDeskBand::CloseDW(DWORD)
{
    if (m_flyout)
    {
        m_flyout->Destroy();
    }
    
    if (m_hwnd)
    {
        ShowWindow(m_hwnd, SW_HIDE);
        DestroyWindow(m_hwnd);
        m_hwnd = NULL;
    }

    return S_OK;
}

STDMETHODIMP CDeskBand::ResizeBorderDW(const RECT *, IUnknown *, BOOL)
{
    return E_NOTIMPL;
}

//
// IDeskBand
//
STDMETHODIMP CDeskBand::GetBandInfo(DWORD dwBandID, DWORD, DESKBANDINFO *pdbi)
{
    HRESULT hr = E_INVALIDARG;

    if (pdbi)
    {
        m_dwBandID = dwBandID;

        UINT dpi = 96;
        if (m_hwndParent)
        {
            const UINT windowDpi = GetDpiForWindow(m_hwndParent);
            if (windowDpi != 0)
            {
                dpi = windowDpi;
            }
        }
        const auto scaled = [dpi](int value)
        {
            return MulDiv(value, static_cast<int>(dpi), 96);
        };

        if (pdbi->dwMask & DBIM_MINSIZE)
        {
            pdbi->ptMinSize.x = scaled(kMinBandWidth);   // минимум под контролем
            pdbi->ptMinSize.y = scaled(32);
        }
        if (pdbi->dwMask & DBIM_MAXSIZE)
        {
            pdbi->ptMaxSize.y = -1;
        }
        if (pdbi->dwMask & DBIM_INTEGRAL)
        {
            pdbi->ptIntegral.y = 1;
        }
        if (pdbi->dwMask & DBIM_ACTUAL)
        {
            int actualWidth = scaled(300);
            if (m_hwnd)
            {
                RECT client{};
                GetClientRect(m_hwnd, &client);
                if (RECTWIDTH(client) > 0)
                {
                    actualWidth = RECTWIDTH(client);
                }
            }
            pdbi->ptActual.x = actualWidth;
            pdbi->ptActual.y = scaled(32);
        }

        if (pdbi->dwMask & DBIM_TITLE)
        {
            // Don't show title by removing this flag.
            pdbi->dwMask &= ~DBIM_TITLE;
        }

        if (pdbi->dwMask & DBIM_MODEFLAGS)
        {
            pdbi->dwModeFlags = DBIMF_NORMAL | DBIMF_VARIABLEHEIGHT;
        }

        if (pdbi->dwMask & DBIM_BKCOLOR)
        {
            // Use the default background color by removing this flag.
            pdbi->dwMask &= ~DBIM_BKCOLOR;
        }

        hr = S_OK;
    }

    return hr;
}

//
// IDeskBand2
//
STDMETHODIMP CDeskBand::CanRenderComposited(BOOL *pfCanRenderComposited)
{
    *pfCanRenderComposited = TRUE;

    return S_OK;
}

STDMETHODIMP CDeskBand::SetCompositionState(BOOL fCompositionEnabled)
{
    m_fCompositionEnabled = fCompositionEnabled;

    InvalidateRect(m_hwnd, NULL, TRUE);
    UpdateWindow(m_hwnd);

    return S_OK;
}

STDMETHODIMP CDeskBand::GetCompositionState(BOOL *pfCompositionEnabled)
{
    *pfCompositionEnabled = m_fCompositionEnabled;

    return S_OK;
}

//
// IPersist
//
STDMETHODIMP CDeskBand::GetClassID(CLSID *pclsid)
{
    *pclsid = CLSID_DeskBandPlayback;
    return S_OK;
}

//
// IPersistStream
//
STDMETHODIMP CDeskBand::IsDirty()
{
    return m_fIsDirty ? S_OK : S_FALSE;
}

STDMETHODIMP CDeskBand::Load(IStream * /*pStm*/)
{
    return S_OK;
}

STDMETHODIMP CDeskBand::Save(IStream * /*pStm*/, BOOL fClearDirty)
{
    if (fClearDirty)
    {
        m_fIsDirty = FALSE;
    }

    return S_OK;
}

STDMETHODIMP CDeskBand::GetSizeMax(ULARGE_INTEGER * /*pcbSize*/)
{
    return E_NOTIMPL;
}

//
// IObjectWithSite
//
STDMETHODIMP CDeskBand::SetSite(IUnknown *pUnkSite)
{
    HRESULT hr = S_OK;

    m_hwndParent = NULL;

    if (m_pSite)
    {
        m_pSite->Release();
        m_pSite = NULL;
    }
    if (m_pInputObjectSite)
    {
        m_pInputObjectSite->Release();
        m_pInputObjectSite = NULL;
    }

    if (pUnkSite)
    {
        m_pSite = pUnkSite;
        m_pSite->AddRef();

        IOleWindow *pow;
        hr = pUnkSite->QueryInterface(IID_IOleWindow, reinterpret_cast<void **>(&pow));
        if (SUCCEEDED(hr))
        {
            hr = pow->GetWindow(&m_hwndParent);
            if (SUCCEEDED(hr))
            {
                WNDCLASSW wc = { 0 };
                wc.style         = CS_HREDRAW | CS_VREDRAW;
                wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
                wc.hInstance     = g_hInst;
                wc.lpfnWndProc   = WndProc;
                wc.lpszClassName = g_szDeskBandPlaybackClass;
                wc.hbrBackground = NULL; // WM_PAINT always covers the whole band

                RegisterClassW(&wc);

                CreateWindowExW(0,
                                g_szDeskBandPlaybackClass,
                                NULL,
                                WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                0,
                                0,
                                0,
                                0,
                                m_hwndParent,
                                NULL,
                                g_hInst,
                                this);

                if (!m_hwnd)
                {
                    hr = E_FAIL;
                }
            }

            pow->Release();
        }

        if (SUCCEEDED(hr))
        {
            pUnkSite->QueryInterface(IID_PPV_ARGS(&m_pInputObjectSite));
        }
    }

    return hr;
}

STDMETHODIMP CDeskBand::GetSite(REFIID riid, void **ppv)
{
    HRESULT hr = E_FAIL;

    if (m_pSite)
    {
        hr =  m_pSite->QueryInterface(riid, ppv);
    }
    else
    {
        *ppv = NULL;
    }

    return hr;
}

//
// IInputObject
//
STDMETHODIMP CDeskBand::UIActivateIO(BOOL fActivate, MSG *)
{
    if (fActivate)
    {
        SetFocus(m_hwnd);
    }

    return S_OK;
}

STDMETHODIMP CDeskBand::HasFocusIO()
{
    return m_fHasFocus ? S_OK : S_FALSE;
}

STDMETHODIMP CDeskBand::TranslateAcceleratorIO(MSG *)
{
    return S_FALSE;
};

void CDeskBand::OnFocus(const BOOL fFocus)
{
    m_fHasFocus = fFocus;

    if (m_pInputObjectSite)
    {
        m_pInputObjectSite->OnFocusChangeIS(static_cast<IOleWindow*>(this), m_fHasFocus);
    }
}

void CDeskBand::OnPaint(const HDC hdcIn)
{
    PAINTSTRUCT ps{};
    HDC hdc = hdcIn;
    bool ownPaint = false;

    if (!hdc)
    {
        hdc = BeginPaint(m_hwnd, &ps);
        ownPaint = true;
    }

    if (!hdc)
    {
        return;
    }

    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    if (RECTWIDTH(rc) <= 0 || RECTHEIGHT(rc) <= 0)
    {
        if (ownPaint)
        {
            EndPaint(m_hwnd, &ps);
        }
        return;
    }

    // Paint into a 32bpp buffer so the rounded card can blend over the taskbar
    // background instead of leaving hard GDI corners.
    HDC hdcPaint = nullptr;
    HPAINTBUFFER hBufferedPaint = BeginBufferedPaint(hdc, &rc, BPBF_TOPDOWNDIB, nullptr, &hdcPaint);
    if (!hBufferedPaint || !hdcPaint)
    {
        hdcPaint = hdc;
    }

    const bool transparentBackground =
        ThemeHasTransparentBackground(m_settings.theme) && m_fCompositionEnabled;

    if (!transparentBackground)
    {
        HBRUSH background = CreateSolidBrush(RGB(30, 31, 36));
        if (background)
        {
            FillRect(hdcPaint, &rc, background);
            DeleteObject(background);
        }
    }

    if (hBufferedPaint)
    {
        DrawThemeParentBackground(m_hwnd, hdcPaint, &rc);
    }

    COLORREF sampledBackground = 0;
    bool haveSampledBackground = false;
    if (hBufferedPaint)
    {
        RGBQUAD* bits = nullptr;
        int rowPixels = 0;
        if (SUCCEEDED(GetBufferedPaintBits(hBufferedPaint, &bits, &rowPixels))
            && bits && rowPixels > 0)
        {
            const int columns = RECTWIDTH(rc);
            const int rows = RECTHEIGHT(rc);
            const int stride = (rowPixels >= columns) ? rowPixels : columns;
            const int stepY = std::max(1, rows / 4);
            const int stepX = std::max(1, columns / 8);
            unsigned long long r = 0, g = 0, b = 0, a = 0;
            int count = 0;
            for (int y = stepY / 2; y < rows; y += stepY)
            {
                for (int x = stepX / 2; x < columns; x += stepX)
                {
                    const RGBQUAD& px = bits[static_cast<size_t>(y) * stride + x];
                    if (px.rgbReserved == 0)
                    {
                        continue;
                    }
                    // Буфер premultiplied — возвращаем прямые цвета
                    r += (px.rgbRed   * 255) / px.rgbReserved;
                    g += (px.rgbGreen * 255) / px.rgbReserved;
                    b += (px.rgbBlue  * 255) / px.rgbReserved;
                    a += px.rgbReserved;
                    ++count;
                }
            }
            if (count > 0 && (a / count) > 40)
            {
                sampledBackground = RGB(static_cast<BYTE>(r / count),
                                        static_cast<BYTE>(g / count),
                                        static_cast<BYTE>(b / count));
                haveSampledBackground = true;
            }
        }
    }

    TrackView view = BuildTrackView();
    view.hasSession   = m_hasSession;
    view.isPlaying    = m_isPlaying;
    view.seeking      = m_seeking;
    view.seekFraction = m_seekFraction;
    view.title        = m_title;
    view.background    = sampledBackground;
    view.hasBackground = haveSampledBackground;
    view.subtitle     = BuildSubtitle();
    view.emptyText    = m_settings.emptyText;
    view.positionMs   = m_positionMs;
    view.durationMs   = m_durationMs;
    view.art          = m_art.get();
    view.accent       = m_accent;
    view.hover        = m_hover;
    view.settings     = &m_settings;
    view.scrollMode      = m_settings.scrollMode;
    view.scrollElapsedMs = GetTickCount64() - m_scrollEpochMs;

    UINT dpi = GetDpiForWindow(m_hwnd);
    if (dpi == 0)
    {
        dpi = 96;
    }

    const BandLayout layout = DrawTrackView(hdcPaint, rc, dpi, view);
    m_badgeRect = layout.badge;
    m_previousRect = layout.previous;
    m_nextRect = layout.next;
    m_progressRect = layout.progress;
    m_hasBadge = layout.hasBadge;
    m_hasPrevious = layout.hasPrevious;
    m_hasNext = layout.hasNext;
    m_hasProgress = layout.hasProgress;

    const bool wantScrollTimer =
        m_settings.scrollMode != ScrollMode::Off && layout.scrollActive;
    if (wantScrollTimer && !m_scrollTimer)
    {
        m_scrollEpochMs = GetTickCount64();
        m_scrollTimer = SetTimer(m_hwnd, kScrollTimerId, 33, nullptr); // ~30fps
    }
    else if (!wantScrollTimer && m_scrollTimer)
    {
        KillTimer(m_hwnd, kScrollTimerId);
        m_scrollTimer = 0;
    }

    if (hBufferedPaint)
    {
        if (!transparentBackground)
        {
            RGBQUAD* bits = nullptr;
            int rowPixels = 0;
            if (SUCCEEDED(GetBufferedPaintBits(hBufferedPaint, &bits, &rowPixels))
                && bits && rowPixels > 0)
            {
                const int rows = RECTHEIGHT(rc);
                const int columns = RECTWIDTH(rc);
                const int stride = (rowPixels >= columns) ? rowPixels : columns;
                for (int y = 0; y < rows; ++y)
                {
                    RGBQUAD* row = bits + static_cast<size_t>(y) * static_cast<size_t>(stride);
                    for (int x = 0; x < columns; ++x)
                    {
                        row[x].rgbReserved = 255;
                    }
                }
            }
        }
        EndBufferedPaint(hBufferedPaint, TRUE);
    }

    if (ownPaint)
    {
        EndPaint(m_hwnd, &ps);
    }
}

void CDeskBand::OnPlaybackUpdated()
{
    auto snapshot = m_media.TakeLatest();
    if (!snapshot)
    {
        return;
    }

    m_hasSession = snapshot->hasSession;
    m_isPlaying  = snapshot->isPlaying;
    m_positionMs = snapshot->positionMs;
    m_durationMs = snapshot->durationMs;
    m_artist     = snapshot->artist;
    m_album      = snapshot->album;
    m_sourceName = SourceDisplayName(snapshot->sourceAppId);
    m_playbackType = snapshot->playbackType;
    m_hasVolume  = snapshot->hasVolume;
    m_volume     = snapshot->volume;
    m_muted      = snapshot->muted;

    if (snapshot->title != m_title)
    {
        m_scrollEpochMs = GetTickCount64();
    }
    m_title = snapshot->title;

    if (!m_hasSession && m_hover != BandControl::None)
    {
        m_hover = BandControl::None;
    }

    if (snapshot->artToken != m_artToken)
    {
        m_artToken = snapshot->artToken;
        m_art.reset();
        m_accent = RGB(0x8B, 0x5C, 0xF6);

        if (snapshot->art && !snapshot->art->empty())
        {
            DecodeArt(*snapshot->art);
        }
    }

    if (m_hwnd)
    {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    if (m_flyout && m_flyout->IsVisible())
    {
        m_flyout->RefreshContent(BuildTrackView( true ));
    }
}

void CDeskBand::DecodeArt(const std::vector<uint8_t>& bytes)
{
    if (bytes.empty())
    {
        return;
    }

    IStream* stream = SHCreateMemStream(bytes.data(), static_cast<UINT>(bytes.size()));
    if (!stream)
    {
        return;
    }

    auto source = std::unique_ptr<Gdiplus::Bitmap>(
        Gdiplus::Bitmap::FromStream(stream, FALSE));
    stream->Release();

    if (!source || source->GetLastStatus() != Gdiplus::Ok)
    {
        return;
    }

    // Clone into a standalone bitmap so the stream can go away immediately.
    auto copy = std::unique_ptr<Gdiplus::Bitmap>(
        source->Clone(0, 0, source->GetWidth(), source->GetHeight(), PixelFormat32bppPARGB));
    if (!copy || copy->GetLastStatus() != Gdiplus::Ok)
    {
        return;
    }

    m_accent = ExtractAccent(*copy);
    m_art = std::move(copy);
}

BandControl CDeskBand::HitTest(POINT pt) const
{
    if (m_hasPrevious && PtInRect(&m_previousRect, pt) != FALSE)
    {
        return BandControl::Previous;
    }
    if (m_hasBadge && PtInRect(&m_badgeRect, pt) != FALSE)
    {
        return BandControl::PlayPause;
    }
    if (m_hasNext && PtInRect(&m_nextRect, pt) != FALSE)
    {
        return BandControl::Next;
    }
    if (m_hasProgress && PtInRect(&m_progressRect, pt) != FALSE)
    {
        return BandControl::Progress;
    }
    return BandControl::None;
}

void CDeskBand::UpdateHover(POINT pt)
{
    const BandControl hover = HitTest(pt);
    if (hover != m_hover)
    {
        m_hover = hover;
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

LRESULT CALLBACK CDeskBand::WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CDeskBand *pDeskBand = reinterpret_cast<CDeskBand *>(GetWindowLongPtr(hwnd, GWLP_USERDATA));

    if (uMsg == WM_CREATE)
    {
        pDeskBand = reinterpret_cast<CDeskBand *>(reinterpret_cast<CREATESTRUCT *>(lParam)->lpCreateParams);
        pDeskBand->m_hwnd = hwnd;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pDeskBand));
        pDeskBand->m_media.Start(hwnd);
        return 0;
    }

    if (!pDeskBand)
    {
        return DefWindowProc(hwnd, uMsg, wParam, lParam);
    }

    switch (uMsg)
    {
    case WM_DESTROY:
        if (pDeskBand->m_scrollTimer)
        {
            KillTimer(hwnd, pDeskBand->m_scrollTimer);
            pDeskBand->m_scrollTimer = 0;
        }
        pDeskBand->m_media.Stop();

        if (pDeskBand->m_flyout)
        {
            pDeskBand->m_flyout->Destroy();
        }
        return 0;

    case WM_SETFOCUS:
        pDeskBand->OnFocus(TRUE);
        break;

    case WM_KILLFOCUS:
        pDeskBand->OnFocus(FALSE);
        break;

    case WM_PAINT:
        pDeskBand->OnPaint(NULL);
        return 0;

    case WM_PRINTCLIENT:
        pDeskBand->OnPaint(reinterpret_cast<HDC>(wParam));
        return 0;

    case WM_DESKBAND_PLAYBACK_UPDATED:
        pDeskBand->OnPlaybackUpdated();
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE:
        {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            if (!pDeskBand->m_trackingMouse)
            {
                TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, hwnd, 0 };
                pDeskBand->m_trackingMouse = TrackMouseEvent(&track) != FALSE;
            }
            if (pDeskBand->m_seeking)
            {
                pDeskBand->UpdateSeek(pt);
            }
            else
            {
                pDeskBand->UpdateHover(pt);
            }
        }
        return 0;

    case WM_MOUSELEAVE:
        pDeskBand->m_trackingMouse = false;
        if (!pDeskBand->m_seeking)
        {
            pDeskBand->UpdateHover(POINT{ -1, -1 });
        }
        return 0;

    case WM_LBUTTONDOWN:
        {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            if (pDeskBand->HitTest(pt) == BandControl::Progress)
            {
                pDeskBand->BeginSeek(pt);
                return 0;
            }
        }
        break;

    case WM_LBUTTONUP:
        {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            if (pDeskBand->m_seeking)
            {
                pDeskBand->EndSeek(pt);
                return 0;
            }
            switch (pDeskBand->HitTest(pt))
            {
            case BandControl::Previous:
                pDeskBand->m_media.PreviousTrack();
                break;
            case BandControl::PlayPause:
                pDeskBand->m_media.TogglePlayPause();
                break;
            case BandControl::Next:
                pDeskBand->m_media.NextTrack();
                break;
            case BandControl::None:
            default:
                pDeskBand->ToggleFlyout();
                break;
            }
        }
        return 0;

    case WM_CAPTURECHANGED:
        pDeskBand->CancelSeek();
        return 0;

    case WM_CONTEXTMENU:
        {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            if (pt.x == -1 && pt.y == -1)
            {
                RECT rc{};
                GetWindowRect(hwnd, &rc);
                pt.x = (rc.left + rc.right) / 2;
                pt.y = (rc.top + rc.bottom) / 2;
            }
            pDeskBand->ShowContextMenu(pt);
        }
        return 0;

    case WM_RBUTTONUP:
        {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ClientToScreen(hwnd, &pt);
            pDeskBand->ShowContextMenu(pt);
        }
        return 0;

    case WM_SETCURSOR:
        {
            POINT pt{};
            if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt) &&
                pDeskBand->HitTest(pt) != BandControl::None)
            {
                SetCursor(LoadCursor(NULL, IDC_HAND));
                return TRUE;
            }
        }
        break;

    case WM_TIMER:
        if (wParam == kScrollTimerId)
        {
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        break;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}


void CDeskBand::BeginSeek(POINT pt)
{
    m_seeking = true;
    m_hover = BandControl::Progress;
    SetCapture(m_hwnd);
    SeekFromPoint(pt, false);
}

void CDeskBand::UpdateSeek(POINT pt)
{
    if (m_seeking)
    {
        SeekFromPoint(pt, false);
    }
}

void CDeskBand::EndSeek(POINT pt)
{
    if (!m_seeking)
    {
        return;
    }

    SeekFromPoint(pt, true);
    m_seeking = false;

    if (GetCapture() == m_hwnd)
    {
        ReleaseCapture();
    }

    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void CDeskBand::CancelSeek()
{
    if (!m_seeking)
    {
        return;
    }

    m_seeking = false;
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void CDeskBand::SeekFromPoint(POINT pt, bool commit)
{
    const int width = m_progressRect.right - m_progressRect.left;
    if (width <= 0)
    {
        return;
    }

    float fraction = static_cast<float>(pt.x - m_progressRect.left) /
                     static_cast<float>(width);
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    m_seekFraction = fraction;

    if (commit && m_durationMs > 0)
    {
        const long long target =
            static_cast<long long>(static_cast<double>(fraction) *
                                   static_cast<double>(m_durationMs));
        m_positionMs = target;
        m_media.SeekTo(target);
    }

    InvalidateRect(m_hwnd, nullptr, FALSE);
}

std::wstring CDeskBand::BuildSubtitle( bool keepSubtitle /* = false */ ) const
{
    if ( keepSubtitle )
        return m_artist.empty() ? m_album : m_artist; 

    switch (m_settings.subtitle)
    {
    case SubtitleMode::Album:
        return m_album;
    case SubtitleMode::ArtistAndAlbum:
        if (m_artist.empty())
        {
            return m_album;
        }
        if (m_album.empty())
        {
            return m_artist;
        }
        return m_artist + L" \u2014 " + m_album;
    case SubtitleMode::None:
        return L"";
    case SubtitleMode::Artist:
    default:
        return m_artist.empty() ? m_album : m_artist;
    }
}

void CDeskBand::ShowSettings()
{
    ShowSettingsDialog(m_hwnd, g_hInst, m_settings,
                       [this](const BandSettings& settings)
                       {
                           m_settings = settings;
                           ApplySettings();
                       });
}

void CDeskBand::ApplySettings()
{
    if (!m_hwnd)
    {
        return;
    }

    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    UINT dpi = GetDpiForWindow(m_hwnd);
    if (dpi == 0)
    {
        dpi = 96;
    }

    InvalidateRect(m_hwnd, nullptr, TRUE);

    if (m_flyout && m_flyout->IsVisible())
    {
        m_flyout->RefreshContent(BuildTrackView( true ));
    }
}

void CDeskBand::PickTitleFont()
{
    UINT dpi = m_hwnd ? GetDpiForWindow(m_hwnd) : 96;
    if (PickFontDialog(m_hwnd, dpi, m_settings.titleFont, L"Segoe UI Semibold", 13, false,
                       RGB(246, 247, 250)))
    {
        m_settings.Save();
        ApplySettings();
    }
}

void CDeskBand::PickArtistFont()
{
    UINT dpi = m_hwnd ? GetDpiForWindow(m_hwnd) : 96;
    if (PickFontDialog(m_hwnd, dpi, m_settings.artistFont, L"Segoe UI", 10, false,
                       RGB(160, 166, 181)))
    {
        m_settings.Save();
        ApplySettings();
    }
}

void CDeskBand::ShowContextMenu(POINT screenPoint)
{
    enum : UINT
    {
        kSettings = 1,
        kThemeBase = 100,
        kTitleFont = 200,
        kArtistFont = 201,
        kToggleArt = 300,
        kReset = 301,
    };

    HMENU menu = CreatePopupMenu();
    if (!menu)
    {
        return;
    }

    AppendMenuW(menu, MF_STRING, kSettings, L"Settings\u2026");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU themes = CreatePopupMenu();
    for (int i = 0; i < ThemeCount(); ++i)
    {
        const UINT flags = MF_STRING |
                           (static_cast<int>(m_settings.theme) == i ? MF_CHECKED : 0u);
        AppendMenuW(themes, flags, kThemeBase + static_cast<UINT>(i),
                    ThemeDisplayName(static_cast<ThemeId>(i)));
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(themes), L"Theme");

    /*
    static const int kWidths[] = { 220, 260, 300, 360, 420, 500 };
    HMENU widths = CreatePopupMenu();
    for (const int value : kWidths)
    {
        const UINT flags = MF_STRING | (m_settings.width == value ? MF_CHECKED : 0u);
        const std::wstring label = std::to_wstring(value) + L" px";
        AppendMenuW(widths, flags, kWidthBase + static_cast<UINT>(value), label.c_str());
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(widths), L"Width");
    */

    HMENU fonts = CreatePopupMenu();
    AppendMenuW(fonts, MF_STRING, kTitleFont, L"Title font\u2026");
    AppendMenuW(fonts, MF_STRING, kArtistFont, L"Artist font\u2026");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(fonts), L"Fonts");
    AppendMenuW(menu, MF_STRING, kToggleArt, L"Toggle art");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kReset, L"Reset all settings");

    SetForegroundWindow(m_hwnd);
    HWND hPopupOwner = CreateWindowExW(0, L"Static", L"", WS_POPUP,
        screenPoint.x, screenPoint.y, 1, 1, nullptr, nullptr, g_hInst, nullptr);
    ShowWindow(hPopupOwner, SW_SHOWNA);

    const UINT command = static_cast<UINT>(TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screenPoint.x, screenPoint.y, 0,
        hPopupOwner, nullptr));

    PostMessageW(m_hwnd, WM_NULL, 0, 0);
    DestroyWindow(hPopupOwner);
    DestroyMenu(menu);

    if (command == 0)
    {
        return;
    }

    if (command == kSettings)
    {
        ShowSettings();
    }
    else if (command == kToggleArt)
    {
        m_settings.showArt = !m_settings.showArt;
        ApplySettings();
    }
    else if (command == kReset)
    {
        m_settings.Reset();
        m_settings.Save();
        ApplySettings();
    }
    else if (command == kTitleFont)
    {
        PickTitleFont();
    }
    else if (command == kArtistFont)
    {
        PickArtistFont();
    }
    else if (command >= kThemeBase && command < kThemeBase + static_cast<UINT>(ThemeCount()))
    {
        m_settings.theme = static_cast<ThemeId>(command - kThemeBase);
        m_settings.Save();
        ApplySettings();
    }
}

TrackView CDeskBand::BuildTrackView( bool keepSubtitle /* = false */ ) const
{
    TrackView view;
    view.hasSession   = m_hasSession;
    view.isPlaying    = m_isPlaying;
    view.seeking      = m_seeking;
    view.seekFraction = m_seekFraction;
    view.title        = m_title;
    view.subtitle   = BuildSubtitle( keepSubtitle );
    view.sourceName = m_sourceName;
    view.emptyText  = m_settings.emptyText;
    view.positionMs = m_positionMs;
    view.durationMs = m_durationMs;
    view.playbackType = m_playbackType;
    view.hasVolume  = m_hasVolume;
    view.volume     = m_volume;
    view.muted      = m_muted;
    view.art        = m_art.get();
    view.accent     = m_accent;
    view.hover      = m_hover;
    view.settings   = &m_settings;
    view.scrollMode = m_settings.scrollMode;
    view.scrollElapsedMs = GetTickCount64() - m_scrollEpochMs;
    return view;
}

void CDeskBand::ToggleFlyout()
{
    if (!m_flyout)
    {
        m_flyout = std::make_unique<CFlyout>();

        FlyoutActions actions;
        actions.previous = [this]() { m_media.PreviousTrack(); };
        actions.playPause = [this]() { m_media.TogglePlayPause(); };
        actions.next = [this]() { m_media.NextTrack(); };
        actions.seek = [this](long long positionMs)
        {
            m_positionMs = positionMs;
            m_media.SeekTo(positionMs);
            if (m_hwnd)
            {
                InvalidateRect(m_hwnd, nullptr, FALSE);
            }
        };
        actions.volume = [this](float level)
        {
            m_volume = level;
            m_muted = false;
            m_media.SetVolume(level);
        };
        actions.mute = [this]()
        {
            m_muted = !m_muted;
            m_media.ToggleMute();
            if (m_flyout && m_flyout->IsVisible())
            {
                m_flyout->RefreshContent(BuildTrackView( true ));
            }
        };
        actions.settings = [this]()
        {
            if (m_flyout)
            {
                m_flyout->Hide();
            }
            ShowSettings();
        };
        actions.snapshot = [this]() { return BuildTrackView(true); };
        m_flyout->SetActions(std::move(actions));
    }
    if (m_flyout->IsVisible())
    {
        m_flyout->Hide();
        return;
    }
    UINT dpi = GetDpiForWindow(m_hwnd);
    if (dpi == 0)
    {
        dpi = 96;
    }
    m_flyout->Show(m_hwnd, g_hInst, BuildTrackView( true ), dpi);
}