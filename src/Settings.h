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

struct BandSettings
{
    ThemeId      theme = ThemeId::Midnight;
    int          width = 300;
    SubtitleMode subtitle = SubtitleMode::Artist;
    bool         showProgress = true;
    bool         uppercaseTitle = false;
    bool         scrollLongText = false;
    std::wstring emptyText = L"Nothing playing";

    FontSettings titleFont;
    FontSettings artistFont;

    void Load();
    void Save() const;
    void Reset();
};

const wchar_t* ThemeDisplayName(ThemeId theme);
const wchar_t* SubtitleDisplayName(SubtitleMode mode);
int            ThemeCount();
int            SubtitleCount();
