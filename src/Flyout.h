#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <functional>
#include <memory>
#include "Renderer.h"

// Callbacks used by the player flyout to drive the media session.  The
// flyout itself never owns media state; CDeskBand supplies the actions.
struct FlyoutActions
{
    std::function<void()> previous;
    std::function<void()> playPause;
    std::function<void()> next;
    std::function<void(long long)> seek;
    std::function<void(float)> volume;
    std::function<void()> mute;
    std::function<void()> settings;
    std::function<TrackView()> snapshot;
};

// Всплывающая карточка плеера с анимацией в стиле flyout'а громкости:
// fade + slide от края панели задач через UpdateLayeredWindow.
class CFlyout
{
public:
    CFlyout() = default;
    ~CFlyout();

    void SetActions(FlyoutActions actions);
    void Show(HWND band, HINSTANCE instance, const TrackView& view, UINT dpi);
    void Hide();                 // плавно
    void Destroy();              // немедленно, освободить окно
    bool IsVisible() const { return m_visible; }
    void RefreshContent(const TrackView& view);

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam,
        LPARAM lParam);

private:
    void EnsureWindow(HINSTANCE instance);
    void RenderContent();
    void ComputePosition(HWND band);
    void Present(float k);       // k: 0 = скрыт, 1 = показан
    void Tick();
    void CreateSurface();
    void DeleteSurface();
    void ApplyView(const TrackView& view);
    void UpdateFrameTimer();
    void FrameTick();
    void SetHover(BandControl control);
    BandControl HitTest(POINT client) const;
    void BeginDrag(BandControl control, POINT client);
    void UpdateDrag(POINT client, bool commit);
    void EndDrag(POINT client);
    void Activate(BandControl control);
    float FractionFromRect(const RECT& rect, POINT client) const;

    HDC     m_memdc   = nullptr;
    HBITMAP m_dib     = nullptr;
    void*   m_dibBits = nullptr;

    HWND m_hwnd = nullptr;
    HWND m_band = nullptr;
    HINSTANCE m_instance = nullptr;
    std::unique_ptr<Gdiplus::Bitmap> m_bitmap;
    std::unique_ptr<Gdiplus::Bitmap> m_art;
    const Gdiplus::Bitmap* m_artSource = nullptr;
    BandSettings m_settings;
    TrackView m_view{};
    FlyoutActions m_actions;
    FlyoutLayout m_layout;
    BandControl m_hover = BandControl::None;
    BandControl m_drag = BandControl::None;
    UINT m_dpi = 96;
    int m_width = 0;
    int m_height = 0;
    float m_dragFraction = 0.0f;
    POINT m_basePos{ 0, 0 };
    int m_slideSign = 1;
    bool m_horizontalSlide = false;
    bool m_visible = false;
    bool m_showing = false;
    bool m_captured = false;
    bool m_seeking = false;
    bool m_draggingVolume = false;
    bool m_frameTimer = false;
    float m_lastK = 0.0f;
    ULONGLONG m_animStart = 0;
};
