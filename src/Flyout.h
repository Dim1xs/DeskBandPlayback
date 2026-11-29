#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <memory>
#include "Renderer.h"

// Всплывающая карточка трека с анимацией в стиле flyout'а громкости:
// fade + slide от края панели задач через UpdateLayeredWindow.
class CFlyout
{
public:
    CFlyout() = default;
    ~CFlyout();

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

    HDC     m_memdc   = nullptr;
    HBITMAP m_dib     = nullptr;
    void*   m_dibBits = nullptr;

    HWND m_hwnd = nullptr;
    HWND m_band = nullptr;
    HINSTANCE m_instance = nullptr;
    std::unique_ptr<Gdiplus::Bitmap> m_bitmap;
    std::unique_ptr<Gdiplus::Bitmap> m_art;   // клон обложки банда
    BandSettings m_settings;                  // своя копия настроек
    TrackView m_view{};                       // ссылается на m_settings/m_art
    UINT m_dpi = 96;
    int m_width = 0;
    int m_height = 0;
    POINT m_basePos{ 0, 0 };
    int m_slideSign = 1;
    bool m_horizontalSlide = false;
    bool m_visible = false;
    bool m_showing = false;
    bool m_captured = false;
    float m_lastK = 0.0f;
    ULONGLONG m_animStart = 0;
};