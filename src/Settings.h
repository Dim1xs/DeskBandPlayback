#pragma once

#include <windows.h>

#include <string>

enum class ThemeId : int
{
    Midnight = 0,
    Win9x,
    LiquidGlass,
    Uwp,
    Black,
    Taskbar,
    Neon,
    Paper,
    Count
};

enum class SubtitleMode : int
{
    Artist = 0,
    Album,
    ArtistAndAlbum,
    None,
    Count
};

struct FontSettings
{
    std::wstring family;
    int          sizePx = 0;
    bool         bold = false;
    bool         italic = false;
    COLORREF     color = CLR_INVALID;
};

enum class ScrollMode : int
{
    Off = 0,
    Marquee = 1,
    Infinite = 2,
    Count
};

enum class FlyoutAlignment : int
{
    Left = 0,
    Center,
    Right,
    Count
};

struct BandSettings
{
    ThemeId      theme = ThemeId::Midnight;
    SubtitleMode subtitle = SubtitleMode::Artist;
    bool         showProgress = true;
    bool         showEmptyArt = true;
    bool         showArt = true;
    ScrollMode scrollMode = ScrollMode::Off;
    FlyoutAlignment flyoutAlignment = FlyoutAlignment::Center;
    std::wstring emptyText = L"Nothing playing";

    FontSettings titleFont;
    FontSettings artistFont;

    void Load();
    void Save() const;
    void Reset();
};


const wchar_t* ThemeDisplayName(ThemeId theme);
const wchar_t* SubtitleDisplayName(SubtitleMode mode);
const wchar_t* ScrollDisplayName(ScrollMode mode);
const wchar_t* FlyoutAlignmentDisplayName(FlyoutAlignment alignment);
int            ScrollCount();
int            ThemeCount();
int            SubtitleCount();
int            FlyoutAlignmentCount();
