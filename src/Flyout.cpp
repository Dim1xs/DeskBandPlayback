#include "Flyout.h"
#include <windowsx.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>

namespace
{
constexpr wchar_t kFlyoutClass[] = L"DeskBandPlaybackFlyout";
constexpr UINT_PTR kAnimTimer = 1;
constexpr UINT_PTR kFrameTimer = 2;
constexpr UINT kFrameMs = 33;   // ~30 fps
constexpr ULONGLONG kShowMs = 180;
constexpr ULONGLONG kHideMs = 140;
constexpr int kContentWidth = 320;
constexpr int kContentHeight = 420;
constexpr int kShadowMargin = 10;
constexpr float kSlidePx = 14.0f;

float EaseOutCubic(float t)
{
    const float p = 1.0f - t;
    return 1.0f - p * p * p;
}

bool ContainsPoint(const RECT& rect, POINT pt)
{
    return PtInRect(&rect, pt) != FALSE;
}
} // namespace

CFlyout::~CFlyout()
{
    Destroy();
}

void CFlyout::SetActions(FlyoutActions actions)
{
    m_actions = std::move(actions);
}

void CFlyout::EnsureWindow(HINSTANCE instance)
{
    if (m_hwnd)
    {
        return;
    }
    m_instance = instance;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kFlyoutClass;
    wc.hbrBackground = nullptr;
    RegisterClassExW(&wc);   // повторно — вернёт 0, это нормально

    m_hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        kFlyoutClass, nullptr, WS_POPUP, 0, 0, 0, 0,
        nullptr, nullptr, instance, this);
}

void CFlyout::CreateSurface()
{
    DeleteSurface();
    HDC screen = GetDC(nullptr);
    if (!screen)
    {
        return;
    }
    m_memdc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = m_width;
    bi.bmiHeader.biHeight = -m_height;   // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    m_dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &m_dibBits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (m_memdc && m_dib)
    {
        SelectObject(m_memdc, m_dib);
    }
}

void CFlyout::DeleteSurface()
{
    if (m_memdc)
    {
        DeleteDC(m_memdc);
        m_memdc = nullptr;
    }
    if (m_dib)
    {
        DeleteObject(m_dib);
        m_dib = nullptr;
    }
    m_dibBits = nullptr;
}

void CFlyout::ComputePosition(HWND band)
{
    APPBARDATA abd{ sizeof(abd) };
    SHAppBarMessage(ABM_GETTASKBARPOS, &abd);

    RECT bandRect{};
    GetWindowRect(band, &bandRect);
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(MonitorFromWindow(band, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT& work = mi.rcWork;
    const float scale = static_cast<float>(m_dpi) / 96.0f;
    const int shadow = static_cast<int>(std::lround(kShadowMargin * scale));

    const auto alignedX = [&]() -> int
    {
        switch (m_settings.flyoutAlignment)
        {
        case FlyoutAlignment::Left:
            return static_cast<int>(bandRect.left) - shadow;
        case FlyoutAlignment::Right:
            return static_cast<int>(bandRect.right) - m_width + shadow;
        case FlyoutAlignment::Center:
        default:
            return ((bandRect.left + bandRect.right) / 2) - m_width / 2;
        }
    };

    const auto alignedY = [&]() -> int
    {
        switch (m_settings.flyoutAlignment)
        {
        case FlyoutAlignment::Left:
            return static_cast<int>(bandRect.top) - shadow;
        case FlyoutAlignment::Right:
            return static_cast<int>(bandRect.bottom) - m_height + shadow;
        case FlyoutAlignment::Center:
        default:
            return ((bandRect.top + bandRect.bottom) / 2) - m_height / 2;
        }
    };

    switch (abd.uEdge)
    {
    case ABE_TOP:
        m_basePos.x = alignedX();
        m_basePos.y = abd.rc.bottom + 4;
        m_slideSign = -1;
        m_horizontalSlide = false;
        break;
    case ABE_LEFT:
        m_basePos.x = abd.rc.right + 4;
        m_basePos.y = alignedY();
        m_slideSign = -1;
        m_horizontalSlide = true;
        break;
    case ABE_RIGHT:
        m_basePos.x = abd.rc.left - m_width - 4;
        m_basePos.y = alignedY();
        m_slideSign = 1;
        m_horizontalSlide = true;
        break;
    case ABE_BOTTOM:
    default:
        m_basePos.x = alignedX();
        m_basePos.y = abd.rc.top - m_height - 4;
        m_slideSign = 1;
        m_horizontalSlide = false;
        break;
    }

    m_basePos.x = static_cast<LONG>(std::clamp(static_cast<int>(m_basePos.x),
        static_cast<int>(work.left) + 4,
        std::max(static_cast<int>(work.left) + 4,
            static_cast<int>(work.right) - m_width - 4)));
    m_basePos.y = static_cast<LONG>(std::clamp(static_cast<int>(m_basePos.y),
        static_cast<int>(work.top) + 4,
        std::max(static_cast<int>(work.top) + 4,
            static_cast<int>(work.bottom) - m_height - 4)));
}

void CFlyout::RenderContent()
{
    if (!m_bitmap || m_bitmap->GetWidth() != static_cast<UINT>(m_width) ||
        m_bitmap->GetHeight() != static_cast<UINT>(m_height))
    {
        m_bitmap = std::make_unique<Gdiplus::Bitmap>(m_width, m_height,
            PixelFormat32bppPARGB);
    }
    {
        Gdiplus::Graphics graphics(m_bitmap.get());
        RECT rc{ 0, 0, m_width, m_height };
        m_view.hover = m_hover;
        m_layout = DrawFlyoutView(graphics, rc, m_dpi, m_view);
    }

    if (m_dibBits)
    {
        Gdiplus::BitmapData data{};
        const Gdiplus::Rect lockRect(0, 0, m_width, m_height);
        if (m_bitmap->LockBits(&lockRect, 0x0001,
            PixelFormat32bppPARGB, &data) == Gdiplus::Ok)
        {
            for (int y = 0; y < m_height; ++y)
            {
                memcpy(static_cast<BYTE*>(m_dibBits) +
                           static_cast<size_t>(y) * static_cast<size_t>(m_width) * 4,
                       static_cast<const BYTE*>(data.Scan0) +
                           static_cast<size_t>(y) * static_cast<size_t>(data.Stride),
                       static_cast<size_t>(m_width) * 4);
            }
            m_bitmap->UnlockBits(&data);
        }
    }

    UpdateFrameTimer();
}

void CFlyout::UpdateFrameTimer()
{
    const bool want = m_visible && m_actions.snapshot && m_layout.scrollActive;
    if (want && !m_frameTimer && m_hwnd)
    {
        SetTimer(m_hwnd, kFrameTimer, kFrameMs, nullptr);
        m_frameTimer = true;
    }
    else if (!want && m_frameTimer)
    {
        KillTimer(m_hwnd, kFrameTimer);
        m_frameTimer = false;
    }
}

void CFlyout::FrameTick()
{
    if (!m_visible || !m_actions.snapshot)
    {
        return;
    }
    RefreshContent(m_actions.snapshot());
}

void CFlyout::Present(float k)
{
    m_lastK = k;
    if (!m_hwnd || !m_memdc || !m_dib)
    {
        return;
    }
    const float scale = static_cast<float>(m_dpi) / 96.0f;
    const float slide = (1.0f - k) * kSlidePx * scale * static_cast<float>(m_slideSign);
    POINT pos = m_basePos;
    if (m_horizontalSlide)
    {
        pos.x += static_cast<LONG>(std::lround(slide));
    }
    else
    {
        pos.y += static_cast<LONG>(std::lround(slide));
    }
    SIZE size{ m_width, m_height };
    POINT src{ 0, 0 };
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = static_cast<BYTE>(std::lround(255.0f * k));
    blend.AlphaFormat = AC_SRC_ALPHA;

    UpdateLayeredWindow(m_hwnd, nullptr, &pos, &size, m_memdc, &src, 0, &blend,
        ULW_ALPHA);
}

void CFlyout::Tick()
{
    const ULONGLONG duration = m_showing ? kShowMs : kHideMs;
    const ULONGLONG elapsed = GetTickCount64() - m_animStart;
    const float t = static_cast<float>(
        std::min(1.0, static_cast<double>(elapsed) / static_cast<double>(duration)));
    const float e = EaseOutCubic(t);
    Present(m_showing ? e : 1.0f - e);
    if (t >= 1.0f)
    {
        KillTimer(m_hwnd, kAnimTimer);
        if (!m_showing)
        {
            m_visible = false;
            if (m_frameTimer)
            {
                KillTimer(m_hwnd, kFrameTimer);
                m_frameTimer = false;
            }
            ShowWindow(m_hwnd, SW_HIDE);
            if (m_captured)
            {
                ReleaseCapture();
                m_captured = false;
            }
        }
    }
}

void CFlyout::ApplyView(const TrackView& view)
{
    m_settings = view.settings ? *view.settings : BandSettings{};
    m_view = view;
    m_view.settings = &m_settings;

    if (view.art != m_artSource)
    {
        m_artSource = view.art;
        if (view.art && view.art->GetLastStatus() == Gdiplus::Ok)
        {
            m_art.reset(view.art->Clone(0, 0, view.art->GetWidth(),
                view.art->GetHeight(), PixelFormat32bppPARGB));
        }
        else
        {
            m_art.reset();
            m_artSource = nullptr;
        }
    }
    m_view.art = m_art.get();

    m_view.hover = m_hover;
    if (m_seeking)
    {
        m_view.seeking = true;
        m_view.seekFraction = m_dragFraction;
    }
    if (m_draggingVolume)
    {
        m_view.volume = m_dragFraction;
        m_view.muted = false;
    }
}

void CFlyout::Show(HWND band, HINSTANCE instance, const TrackView& view, UINT dpi)
{
    m_band = band;
    m_dpi = dpi ? dpi : 96;
    EnsureWindow(instance);

    const float scale = static_cast<float>(m_dpi) / 96.0f;
    m_width = static_cast<int>(std::lround((kContentWidth + 2 * kShadowMargin) * scale));
    m_height = static_cast<int>(std::lround((kContentHeight + 2 * kShadowMargin) * scale));

    m_hover = BandControl::None;
    m_drag = BandControl::None;
    m_seeking = false;
    m_draggingVolume = false;

    ApplyView(view);
    CreateSurface();
    RenderContent();
    ComputePosition(band);

    m_showing = true;
    m_visible = true;
    m_animStart = GetTickCount64();
    SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    Present(0.0f);
    UpdateFrameTimer();
    SetTimer(m_hwnd, kAnimTimer, 16, nullptr);
    if (!m_captured)
    {
        SetCapture(m_hwnd);
        m_captured = true;
    }
}

void CFlyout::Hide()
{
    if (!m_visible)
    {
        return;
    }
    m_showing = false;
    m_animStart = GetTickCount64();
    SetTimer(m_hwnd, kAnimTimer, 16, nullptr);
}

void CFlyout::RefreshContent(const TrackView& view)
{
    if (!m_visible)
    {
        return;
    }
    ApplyView(view);
    RenderContent();
    Present(m_lastK);
}

void CFlyout::Destroy()
{
    if (!m_hwnd)
    {
        return;
    }
    KillTimer(m_hwnd, kAnimTimer);
    KillTimer(m_hwnd, kFrameTimer);
    m_frameTimer = false;
    if (m_captured)
    {
        ReleaseCapture();
        m_captured = false;
    }
    HWND hwnd = m_hwnd;
    m_hwnd = nullptr;
    m_visible = false;
    DeleteSurface();
    DestroyWindow(hwnd);
}

float CFlyout::FractionFromRect(const RECT& rect, POINT client) const
{
    const int width = rect.right - rect.left;
    if (width <= 0)
    {
        return 0.0f;
    }
    return std::clamp(static_cast<float>(client.x - rect.left) /
                          static_cast<float>(width),
        0.0f, 1.0f);
}

BandControl CFlyout::HitTest(POINT client) const
{
    if (m_layout.hasPrevious && ContainsPoint(m_layout.previous, client))
    {
        return BandControl::Previous;
    }
    if (m_layout.hasPlayPause && ContainsPoint(m_layout.playPause, client))
    {
        return BandControl::PlayPause;
    }
    if (m_layout.hasNext && ContainsPoint(m_layout.next, client))
    {
        return BandControl::Next;
    }
    if (m_layout.hasProgress && ContainsPoint(m_layout.progress, client))
    {
        return BandControl::Progress;
    }
    if (m_layout.hasVolume && ContainsPoint(m_layout.volume, client))
    {
        return BandControl::Volume;
    }
    if (m_layout.hasMute && ContainsPoint(m_layout.mute, client))
    {
        return BandControl::Mute;
    }
    return BandControl::None;
}

void CFlyout::SetHover(BandControl control)
{
    if (control == m_hover)
    {
        return;
    }
    m_hover = control;
    RenderContent();
    Present(m_lastK);
}

void CFlyout::BeginDrag(BandControl control, POINT client)
{
    m_drag = control;
    m_hover = control;
    if (control == BandControl::Progress)
    {
        m_seeking = true;
        m_dragFraction = FractionFromRect(m_layout.progress, client);
        m_view.seeking = true;
        m_view.seekFraction = m_dragFraction;
    }
    else if (control == BandControl::Volume)
    {
        m_draggingVolume = true;
        m_dragFraction = FractionFromRect(m_layout.volume, client);
        m_view.volume = m_dragFraction;
        m_view.muted = false;
        if (m_actions.volume)
        {
            m_actions.volume(m_dragFraction);
        }
    }
    RenderContent();
    Present(m_lastK);
}

void CFlyout::UpdateDrag(POINT client, bool commit)
{
    if (m_drag == BandControl::Progress)
    {
        m_dragFraction = FractionFromRect(m_layout.progress, client);
        m_view.seeking = true;
        m_view.seekFraction = m_dragFraction;
        m_view.positionMs = static_cast<long long>(
            static_cast<double>(m_view.durationMs) * m_dragFraction);
        if (commit && m_view.durationMs > 0 && m_actions.seek)
        {
            m_actions.seek(m_view.positionMs);
        }
    }
    else if (m_drag == BandControl::Volume)
    {
        m_dragFraction = FractionFromRect(m_layout.volume, client);
        m_view.volume = m_dragFraction;
        m_view.muted = false;
        if (m_actions.volume)
        {
            m_actions.volume(m_dragFraction);
        }
    }
    RenderContent();
    Present(m_lastK);
}

void CFlyout::EndDrag(POINT client)
{
    if (m_drag == BandControl::None)
    {
        return;
    }

    UpdateDrag(client, true);
    if (m_drag == BandControl::Progress)
    {
        m_seeking = false;
        m_view.seeking = false;
    }
    else if (m_drag == BandControl::Volume)
    {
        m_draggingVolume = false;
    }
    m_drag = BandControl::None;
    m_hover = HitTest(client);
    RenderContent();
    Present(m_lastK);
}

void CFlyout::Activate(BandControl control)
{
    switch (control)
    {
    case BandControl::Previous:
        if (m_actions.previous)
        {
            m_actions.previous();
        }
        break;
    case BandControl::PlayPause:
        if (m_actions.playPause)
        {
            m_actions.playPause();
        }
        break;
    case BandControl::Next:
        if (m_actions.next)
        {
            m_actions.next();
        }
        break;
    case BandControl::Mute:
        if (m_actions.mute)
        {
            m_actions.mute();
        }
        break;
    case BandControl::None:
    default:
        break;
    }
}

LRESULT CALLBACK CFlyout::WndProc(HWND hwnd, UINT message, WPARAM wParam,
    LPARAM lParam)
{
    auto* self = reinterpret_cast<CFlyout*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_CREATE)
    {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return 0;
    }
    if (!self)
    {
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    switch (message)
    {
    case WM_TIMER:
        if (wParam == kAnimTimer)
        {
            self->Tick();
            return 0;
        }
        if (wParam == kFrameTimer)
        {
            self->FrameTick();
            return 0;
        }
        break;

    case WM_MOUSEMOVE:
    {
        POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (self->m_drag != BandControl::None)
        {
            self->UpdateDrag(pt, false);
        }
        else
        {
            self->SetHover(self->HitTest(pt));
        }
        return 0;
    }

    case WM_LBUTTONDOWN:
    {
        POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        const BandControl control = self->HitTest(pt);
        if (control == BandControl::Progress || control == BandControl::Volume)
        {
            self->BeginDrag(control, pt);
            return 0;
        }
        return 0;
    }

    case WM_LBUTTONUP:
    {
        POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (self->m_drag != BandControl::None)
        {
            self->EndDrag(pt);
            return 0;
        }

        POINT screen = pt;
        ClientToScreen(hwnd, &screen);
        RECT rc{};
        GetWindowRect(hwnd, &rc);
        if (!PtInRect(&rc, screen))
        {
            self->Hide();
            return 0;
        }

        const BandControl control = self->HitTest(pt);
        if (control != BandControl::None)
        {
            self->Activate(control);
        }
        return 0;
    }

    case WM_SETCURSOR:
    {
        POINT pt{};
        if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt) &&
            self->HitTest(pt) != BandControl::None)
        {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return TRUE;
    }

    case WM_RBUTTONUP:
        self->Hide();
        return 0;

    case WM_CAPTURECHANGED:
        self->m_captured = false;
        if (self->m_visible)
        {
            self->Hide();
        }
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE)
        {
            self->Hide();
        }
        return 0;

    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;   // не отбираем фокус у приложения пользователя

    case WM_ERASEBKGND:
        return 1;

    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->m_hwnd = nullptr;
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}
