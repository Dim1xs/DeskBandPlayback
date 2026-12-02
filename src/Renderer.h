#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>

#include "MediaSession.h"
#include "Settings.h"

namespace Gdiplus
{
class Bitmap;
class Graphics;
}

enum class BandControl
{
    None = 0,
    Previous,
    PlayPause,
    Next,
    Progress,
    Volume,
    Mute,
};

struct TrackView
{
    bool         hasSession = false;
    bool         isPlaying  = false;
    bool         seeking    = false;
    bool         hasBackground = false;
    bool         isPreview = false;
    ScrollMode   scrollMode = ScrollMode::Off;
    std::wstring title;
    std::wstring subtitle;
    std::wstring sourceName;
    std::wstring emptyText;
    long long    positionMs = 0;
    long long    durationMs = 0;
    long long    scrollElapsedMs = 0;
    float        seekFraction = 0.0f; // used while dragging the progress bar
    int          playbackType = 0;
    bool         hasVolume = false;
    float        volume = 1.0f;
    bool         muted = false;
    Gdiplus::Bitmap* art   = nullptr; // borrowed, may be null
    COLORREF     accent    = RGB(0x8B, 0x5C, 0xF6);
    COLORREF     background  = 0;
    BandControl  hover     = BandControl::None;
    const BandSettings* settings = nullptr;
};

struct BandLayout
{
    RECT badge{};
    RECT previous{};
    RECT next{};
    RECT progress{};
    bool hasBadge = false;
    bool hasPrevious = false;
    bool hasNext = false;
    bool hasProgress = false;
    bool scrollActive = false;
};

struct FlyoutLayout
{
    RECT previous{};
    RECT playPause{};
    RECT next{};
    RECT progress{};
    RECT volume{};
    RECT mute{};

    bool hasPrevious = false;
    bool hasPlayPause = false;
    bool hasNext = false;
    bool hasProgress = false;
    bool hasVolume = false;
    bool hasMute = false;
    bool scrollActive = false;   // long text is scrolling: repaint continuously
};

BandLayout DrawTrackView(HDC hdc, const RECT& rc, UINT dpi, const TrackView& view);

COLORREF ExtractAccent(const Gdiplus::Bitmap& art);

bool ThemeHasTransparentBackground(ThemeId theme);

FlyoutLayout DrawFlyoutView(Gdiplus::Graphics& graphics, const RECT& rc, UINT dpi,
    const TrackView& view);