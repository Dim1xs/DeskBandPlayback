#include "Settings.h"

#include <algorithm>
#include <vector>

namespace
{
constexpr wchar_t kKeyPath[] = L"Software\\DeskBandPlayback";

DWORD ReadDword(HKEY key, const wchar_t* name, DWORD fallback)
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &value, &size) !=
        ERROR_SUCCESS)
    {
        return fallback;
    }
    return value;
}

std::wstring ReadString(HKEY key, const wchar_t* name, const wchar_t* fallback)
{
    DWORD bytes = 0;
    if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) !=
            ERROR_SUCCESS ||
        bytes < sizeof(wchar_t))
    {
        return fallback;
    }

    std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
    DWORD size = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
    if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, buffer.data(), &size) !=
        ERROR_SUCCESS)
    {
        return fallback;
    }
    return std::wstring(buffer.data());
}

void WriteDword(HKEY key, const wchar_t* name, DWORD value)
{
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value),
                   sizeof(value));
}

void WriteString(HKEY key, const wchar_t* name, const std::wstring& value)
{
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
}

int ClampTheme(int value)
{
    return std::clamp(value, 0, ThemeCount() - 1);
}

int ClampSubtitle(int value)
{
    return std::clamp(value, 0, SubtitleCount() - 1);
}

int ClampScroll(int value)
{
    return std::clamp(value, 0, ScrollCount() - 1);
}

int ClampFlyoutAlignment(int value)
{
    return std::clamp(value, 0, FlyoutAlignmentCount() - 1);
}
} // namespace

const wchar_t* ThemeDisplayName(ThemeId theme)
{
    switch (theme)
    {
    case ThemeId::Midnight:
        return L"Midnight";
    case ThemeId::Win9x:
        return L"Win9x";
    case ThemeId::LiquidGlass:
        return L"Liquid Glass";
    case ThemeId::Uwp:
        return L"UWP";
    case ThemeId::Black:
        return L"Black";
    case ThemeId::Taskbar:
        return L"Taskbar";
    case ThemeId::Neon:
        return L"Neon";
    case ThemeId::Paper:
        return L"Paper";
    default:
        return L"Midnight";
    }
}

const wchar_t* SubtitleDisplayName(SubtitleMode mode)
{
    switch (mode)
    {
    case SubtitleMode::Artist:
        return L"Artist";
    case SubtitleMode::Album:
        return L"Album";
    case SubtitleMode::ArtistAndAlbum:
        return L"Artist and album";
    case SubtitleMode::None:
        return L"None";
    default:
        return L"Artist";
    }
}

const wchar_t* ScrollDisplayName(ScrollMode mode)
{
    switch (mode)
    {
    case ScrollMode::Marquee:  return L"Scroll (restart)";
    case ScrollMode::Infinite: return L"Infinite loop";
    case ScrollMode::Off:
    default:                   return L"Off";
    }
}

const wchar_t* FlyoutAlignmentDisplayName(FlyoutAlignment alignment)
{
    switch (alignment)
    {
    case FlyoutAlignment::Left:   return L"Left border";
    case FlyoutAlignment::Center: return L"Center";
    case FlyoutAlignment::Right:  return L"Right border";
    default:                      return L"Center";
    }
}

int ScrollCount()
{
    return static_cast<int>(ScrollMode::Count);
}

int ThemeCount()
{
    return static_cast<int>(ThemeId::Count);
}

int SubtitleCount()
{
    return static_cast<int>(SubtitleMode::Count);
}

int FlyoutAlignmentCount()
{
    return static_cast<int>(FlyoutAlignment::Count);
}

void BandSettings::Reset()
{
    *this = BandSettings{};
}

void BandSettings::Load()
{
    Reset();

    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kKeyPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
    {
        return;
    }

    theme = static_cast<ThemeId>(ClampTheme(static_cast<int>(ReadDword(key, L"Theme", 0))));
    subtitle = static_cast<SubtitleMode>(
        ClampSubtitle(static_cast<int>(ReadDword(key, L"Subtitle", 0))));
    showProgress = ReadDword(key, L"ShowProgress", 1) != 0;
    showArt = ReadDword(key, L"ShowArt", 1) != 0;
    showEmptyArt = ReadDword(key, L"ShowEmptyArt", 1) != 0;
    DWORD scrollRaw = ReadDword(key, L"ScrollMode", 0xFFFFFFFFu);
    if (scrollRaw == 0xFFFFFFFFu)
    {
        scrollRaw = ReadDword(key, L"ScrollLongText", 0) != 0 ? 1u : 0u;
    }
    scrollMode = static_cast<ScrollMode>(ClampScroll(static_cast<int>(scrollRaw)));
    flyoutAlignment = static_cast<FlyoutAlignment>(ClampFlyoutAlignment(
        static_cast<int>(ReadDword(key, L"FlyoutAlignment",
            static_cast<DWORD>(FlyoutAlignment::Center)))));
    emptyText = ReadString(key, L"EmptyText", L"Nothing playing");
    if (emptyText.empty())
    {
        emptyText = L"Nothing playing";
    }

    titleFont.family = ReadString(key, L"TitleFamily", L"");
    titleFont.sizePx = std::clamp(static_cast<int>(ReadDword(key, L"TitleSize", 0)), 0, 200);
    titleFont.bold = ReadDword(key, L"TitleBold", 0) != 0;
    titleFont.italic = ReadDword(key, L"TitleItalic", 0) != 0;
    titleFont.color = static_cast<COLORREF>(ReadDword(key, L"TitleColor", CLR_INVALID));

    artistFont.family = ReadString(key, L"ArtistFamily", L"");
    artistFont.sizePx = std::clamp(static_cast<int>(ReadDword(key, L"ArtistSize", 0)), 0, 200);
    artistFont.bold = ReadDword(key, L"ArtistBold", 0) != 0;
    artistFont.italic = ReadDword(key, L"ArtistItalic", 0) != 0;
    artistFont.color = static_cast<COLORREF>(ReadDword(key, L"ArtistColor", CLR_INVALID));

    RegCloseKey(key);
}

void BandSettings::Save() const
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kKeyPath, 0, nullptr, REG_OPTION_NON_VOLATILE,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
    {
        return;
    }

    WriteDword(key, L"Theme", static_cast<DWORD>(theme));
    WriteDword(key, L"Subtitle", static_cast<DWORD>(subtitle));
    WriteDword(key, L"ShowProgress", showProgress ? 1u : 0u);
    WriteDword(key, L"ShowArt", showArt ? 1u : 0u);
    WriteDword(key, L"ShowEmptyArt", showEmptyArt ? 1u : 0u);
    WriteDword(key, L"ScrollMode", static_cast<DWORD>(scrollMode));
    WriteDword(key, L"FlyoutAlignment", static_cast<DWORD>(flyoutAlignment));
    WriteString(key, L"EmptyText", emptyText);

    WriteString(key, L"TitleFamily", titleFont.family);
    WriteDword(key, L"TitleSize", static_cast<DWORD>(titleFont.sizePx));
    WriteDword(key, L"TitleBold", titleFont.bold ? 1u : 0u);
    WriteDword(key, L"TitleItalic", titleFont.italic ? 1u : 0u);
    WriteDword(key, L"TitleColor", static_cast<DWORD>(titleFont.color));

    WriteString(key, L"ArtistFamily", artistFont.family);
    WriteDword(key, L"ArtistSize", static_cast<DWORD>(artistFont.sizePx));
    WriteDword(key, L"ArtistBold", artistFont.bold ? 1u : 0u);
    WriteDword(key, L"ArtistItalic", artistFont.italic ? 1u : 0u);
    WriteDword(key, L"ArtistColor", static_cast<DWORD>(artistFont.color));

    RegCloseKey(key);
}
