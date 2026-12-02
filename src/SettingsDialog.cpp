#include "SettingsDialog.h"

#include <commdlg.h>

#include <algorithm>
#include <cstdlib>
#include <cwchar>
#include <string>

#include "Renderer.h"

namespace
{
constexpr wchar_t kDialogClass[] = L"DeskBandSettingsWindow";
constexpr wchar_t kPreviewClass[] = L"DeskBandSettingsPreview";

enum ControlId : int
{
    ID_THEME = 100,
    ID_SUBTITLE,
    ID_SHOW_PROGRESS,
    ID_SHOW_ART,
    ID_SHOW_EMPTYART,
    ID_SCROLL_TEXT,
    ID_FLYOUT_ALIGN,
    ID_EMPTY_TEXT,
    ID_TITLE_FONT,
    ID_ARTIST_FONT,
    ID_DEFAULTS = 200,
    ID_APPLY,
};

struct DialogState
{
    HINSTANCE instance = nullptr;
    HWND      hwnd = nullptr;
    HWND      preview = nullptr;
    HWND      themeCombo = nullptr;
    HWND      subtitleCombo = nullptr;
    HWND      showProgressCheck = nullptr;
    HWND      showArt = nullptr;
    HWND      showEmptyArt = nullptr;
    HWND      emptyEdit = nullptr;
    HWND      titleFontButton = nullptr;
    HWND      artistFontButton = nullptr;
    HWND      scrollCombo = nullptr;
    HWND      flyoutAlignCombo = nullptr;
    UINT      dpi = 96;
    BandSettings draft;
    std::function<void(const BandSettings&)> onApply;
    bool* accepted = nullptr;

    int S(int value) const
    {
        return MulDiv(value, static_cast<int>(dpi), 96);
    }
};

HWND CreateControl(HWND parent, HINSTANCE instance, const wchar_t* className,
                   const wchar_t* text, DWORD style, int x, int y, int width, int height,
                   int id, HFONT font)
{
    HWND control = CreateWindowExW(
        0, className, text, WS_CHILD | WS_VISIBLE | style, x, y, width, height, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    if (control && font)
    {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
    return control;
}

std::wstring DescribeFont(const FontSettings& font, const wchar_t* fallbackFamily,
                          int fallbackSize, bool fallbackBold)
{
    std::wstring text = font.family.empty() ? L"Theme default \u2014 " : L"";
    text += font.family.empty() ? fallbackFamily : font.family;
    text += L", ";
    text += std::to_wstring(font.sizePx > 0 ? font.sizePx : fallbackSize);
    text += L" px";

    const bool bold = font.family.empty() ? fallbackBold : font.bold;
    if (bold)
    {
        text += L", Bold";
    }
    if (font.italic)
    {
        text += L", Italic";
    }
    if (font.color != CLR_INVALID)
    {
        text += L", custom colour";
    }
    return text;
}

bool PickFont(HWND owner, UINT dpi, FontSettings& font, const wchar_t* fallbackFamily,
              int fallbackSize, bool fallbackBold, COLORREF fallbackColor)
{
    LOGFONTW logFont{};
    const std::wstring family = font.family.empty() ? fallbackFamily : font.family;
    const int size = font.sizePx > 0 ? font.sizePx : fallbackSize;

    logFont.lfHeight = -MulDiv(size, static_cast<int>(dpi), 96);
    logFont.lfWeight = (font.family.empty() ? fallbackBold : font.bold) ? FW_BOLD : FW_NORMAL;
    logFont.lfItalic = font.italic ? TRUE : FALSE;
    logFont.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(logFont.lfFaceName, family.c_str(), _TRUNCATE);

    CHOOSEFONTW choose{};
    choose.lStructSize = sizeof(choose);
    choose.hwndOwner = owner;
    choose.lpLogFont = &logFont;
    choose.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_EFFECTS | CF_FORCEFONTEXIST;
    choose.rgbColors = font.color == CLR_INVALID ? fallbackColor : font.color;

    if (!ChooseFontW(&choose))
    {
        return false;
    }

    font.family = logFont.lfFaceName;
    font.sizePx = std::clamp(MulDiv(std::abs(logFont.lfHeight), 96, static_cast<int>(dpi)), 6,
                             200);
    font.bold = logFont.lfWeight >= FW_BOLD;
    font.italic = logFont.lfItalic != 0;
    font.color = choose.rgbColors;
    return true;
}

void UpdateFontButtons(DialogState* state)
{
    const std::wstring title = DescribeFont(state->draft.titleFont, L"Segoe UI Semibold", 13,
                                            false);
    const std::wstring artist = DescribeFont(state->draft.artistFont, L"Segoe UI", 10, false);
    SetWindowTextW(state->titleFontButton, title.c_str());
    SetWindowTextW(state->artistFontButton, artist.c_str());
}

void WriteControls(DialogState* state)
{
    if (SendMessageW(state->themeCombo, CB_GETCOUNT, 0, 0) == 0)
    {
        for (int i = 0; i < ThemeCount(); ++i)
        {
            SendMessageW(state->themeCombo, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(ThemeDisplayName(static_cast<ThemeId>(i))));
        }
    }

    if (SendMessageW(state->subtitleCombo, CB_GETCOUNT, 0, 0) == 0)
    {
        for (int i = 0; i < SubtitleCount(); ++i)
        {
            SendMessageW(state->subtitleCombo, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(SubtitleDisplayName(static_cast<SubtitleMode>(i))));
        }
    }

    if (SendMessageW(state->scrollCombo, CB_GETCOUNT, 0, 0) == 0)
    {
        for (int i = 0; i < ScrollCount(); ++i)
        {
            SendMessageW(state->scrollCombo, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(ScrollDisplayName(static_cast<ScrollMode>(i))));
        }
    }
    if (SendMessageW(state->flyoutAlignCombo, CB_GETCOUNT, 0, 0) == 0)
    {
        for (int i = 0; i < FlyoutAlignmentCount(); ++i)
        {
            SendMessageW(state->flyoutAlignCombo, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(FlyoutAlignmentDisplayName(
                    static_cast<FlyoutAlignment>(i))));
        }
    }
    SendMessageW(state->scrollCombo, CB_SETCURSEL,
        static_cast<WPARAM>(state->draft.scrollMode), 0);
    SendMessageW(state->flyoutAlignCombo, CB_SETCURSEL,
        static_cast<WPARAM>(state->draft.flyoutAlignment), 0);

    SendMessageW(state->themeCombo, CB_SETCURSEL,
        static_cast<WPARAM>(state->draft.theme), 0);
    SendMessageW(state->subtitleCombo, CB_SETCURSEL,
        static_cast<WPARAM>(state->draft.subtitle), 0);

    SendMessageW(state->showProgressCheck, BM_SETCHECK,
        state->draft.showProgress ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(state->showArt, BM_SETCHECK,
        state->draft.showArt ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(state->showEmptyArt, BM_SETCHECK,
        state->draft.showEmptyArt ? BST_CHECKED : BST_UNCHECKED, 0);

    SetWindowTextW(state->emptyEdit, state->draft.emptyText.c_str());
    UpdateFontButtons(state);
}

void ReadControls(DialogState* state)
{
    const int theme = static_cast<int>(SendMessageW(state->themeCombo, CB_GETCURSEL, 0, 0));
    if (theme >= 0 && theme < ThemeCount())
    {
        state->draft.theme = static_cast<ThemeId>(theme);
    }

    const int subtitle = static_cast<int>(SendMessageW(state->subtitleCombo, CB_GETCURSEL, 0, 0));
    if (subtitle >= 0 && subtitle < SubtitleCount())
    {
        state->draft.subtitle = static_cast<SubtitleMode>(subtitle);
    }

    const int scroll = static_cast<int>(SendMessageW(state->scrollCombo, CB_GETCURSEL, 0, 0));
    if (scroll >= 0 && scroll < ScrollCount())
    {
        state->draft.scrollMode = static_cast<ScrollMode>(scroll);
    }

    const int align =
        static_cast<int>(SendMessageW(state->flyoutAlignCombo, CB_GETCURSEL, 0, 0));
    if (align >= 0 && align < FlyoutAlignmentCount())
    {
        state->draft.flyoutAlignment = static_cast<FlyoutAlignment>(align);
    }

    state->draft.showProgress =
        SendMessageW(state->showProgressCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;

    state->draft.showEmptyArt =
        SendMessageW(state->showEmptyArt, BM_GETCHECK, 0, 0) == BST_CHECKED;

    state->draft.showArt =
        SendMessageW(state->showArt, BM_GETCHECK, 0, 0) == BST_CHECKED;

    wchar_t empty[256]{};
    GetWindowTextW(state->emptyEdit, empty, ARRAYSIZE(empty));
    state->draft.emptyText = empty;
    if (state->draft.emptyText.empty())
    {
        state->draft.emptyText = L"Nothing playing";
        SetWindowTextW(state->emptyEdit, state->draft.emptyText.c_str());
    }
}

void ApplySettings(DialogState* state)
{
    ReadControls(state);
    state->draft.Save();
    if (state->onApply)
    {
        state->onApply(state->draft);
    }
    UpdateFontButtons(state);
    InvalidateRect(state->preview, nullptr, TRUE);
}

void CreateControls(DialogState* state)
{
    HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HWND parent = state->hwnd;
    const auto S = [state](int value) { return state->S(value); };

    state->preview = CreateWindowExW(
        0, kPreviewClass, L"", WS_CHILD | WS_VISIBLE | WS_BORDER, S(16), S(14), S(438), S(58),
        parent, nullptr, state->instance, state);

    CreateControl(parent, state->instance, L"BUTTON", L"Appearance", BS_GROUPBOX, S(16), S(84),
                  S(438), S(188), 0, font);
    CreateControl(parent, state->instance, L"STATIC", L"Theme:", SS_LEFT, S(28), S(110), S(64),
                  S(20), 0, font);
    state->themeCombo = CreateControl(
        parent, state->instance, L"COMBOBOX", L"",
        CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, S(100), S(106), S(210), S(200), ID_THEME,
        font);

    CreateControl(parent, state->instance, L"STATIC", L"Subtitle:", SS_LEFT, S(28), S(144),
                  S(64), S(20), 0, font);
    state->subtitleCombo = CreateControl(
        parent, state->instance, L"COMBOBOX", L"",
        CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, S(100), S(140), S(210), S(200),
        ID_SUBTITLE, font);

    state->showProgressCheck = CreateControl(
        parent, state->instance, L"BUTTON", L"Show progress", BS_AUTOCHECKBOX | WS_TABSTOP,
        S(28), S(174), S(120), S(22), ID_SHOW_PROGRESS, font);

    CreateControl(parent, state->instance, L"STATIC", L"Scroll:", SS_LEFT, S(180), S(178),
        S(44), S(20), 0, font);
    state->scrollCombo = CreateControl(
        parent, state->instance, L"COMBOBOX", L"",
        CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, S(228), S(174), S(150), S(200),
        ID_SCROLL_TEXT, font);

    CreateControl(parent, state->instance, L"STATIC", L"Flyout Align:", SS_LEFT, S(28), S(212),
        S(70), S(20), 0, font);
    state->flyoutAlignCombo = CreateControl(
        parent, state->instance, L"COMBOBOX", L"",
        CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, S(100), S(208), S(210), S(200),
        ID_FLYOUT_ALIGN, font);

    state->showArt = CreateControl(
        parent, state->instance, L"BUTTON", L"Show art", BS_AUTOCHECKBOX | WS_TABSTOP,
        S(28), S(238), S(120), S(22), ID_SHOW_ART, font);

    CreateControl(parent, state->instance, L"BUTTON", L"Text", BS_GROUPBOX, S(16), S(282),
                  S(438), S(165), 0, font);
    CreateControl(parent, state->instance, L"STATIC", L"Title font:", SS_LEFT, S(28), S(300),
                  S(70), S(20), 0, font);
    state->titleFontButton = CreateControl(
        parent, state->instance, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, S(100), S(296),
        S(330), S(28), ID_TITLE_FONT, font);
    CreateControl(parent, state->instance, L"STATIC", L"Artist font:", SS_LEFT, S(28), S(336),
                  S(70), S(20), 0, font);
    state->artistFontButton = CreateControl(
        parent, state->instance, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, S(100), S(332),
        S(330), S(28), ID_ARTIST_FONT, font);

    CreateControl(parent, state->instance, L"STATIC", L"Empty text:", SS_LEFT, S(28), S(372),
                  S(70), S(20), 0, font);
                  
    state->emptyEdit = CreateControl(
        parent, state->instance, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, S(100), S(368),
        S(330), S(24), ID_EMPTY_TEXT, font);

    state->showEmptyArt = CreateControl(
        parent, state->instance, L"BUTTON", L"Show empty art placeholder ( Won't work with arts disabled )", BS_AUTOCHECKBOX | WS_TABSTOP,
        S(28), S(395), S(320), S(32), ID_SHOW_EMPTYART, font);

    CreateControl(parent, state->instance, L"BUTTON", L"Defaults", BS_PUSHBUTTON | WS_TABSTOP,
                  S(16), S(466), S(110), S(30), ID_DEFAULTS, font);
    CreateControl(parent, state->instance, L"BUTTON", L"Apply", BS_PUSHBUTTON | WS_TABSTOP,
                  S(210), S(466), S(80), S(30), ID_APPLY, font);
    CreateControl(parent, state->instance, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP,
                  S(300), S(466), S(80), S(30), IDCANCEL, font);
    CreateControl(parent, state->instance, L"BUTTON", L"OK",
                  BS_DEFPUSHBUTTON | WS_TABSTOP, S(390), S(466), S(64), S(30), IDOK, font);
}

std::wstring PreviewSubtitle(const BandSettings& settings)
{
    switch (settings.subtitle)
    {
    case SubtitleMode::Album:
        return L"Album title";
    case SubtitleMode::ArtistAndAlbum:
        return L"Artist \u2014 Album title";
    case SubtitleMode::None:
        return L"";
    case SubtitleMode::Artist:
    default:
        return L"Artist";
    }
}

void PaintPreview(HWND hwnd, HDC hdc)
{
    auto* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    RECT rc{};
    GetClientRect(hwnd, &rc);

    const bool taskbarTheme = state->draft.theme == ThemeId::Taskbar;
    const COLORREF fill = taskbarTheme ? RGB(238, 240, 244) : RGB(30, 31, 36);
    HBRUSH background = CreateSolidBrush(RGB(30, 31, 36));
    if (background)
    {
        FillRect(hdc, &rc, background);
        DeleteObject(background);
    }

    if (state)
    {
        TrackView view;
        view.hasSession = true;
        view.isPlaying = true;
        view.title = L"Now Playing";
        view.subtitle = PreviewSubtitle(state->draft);
        view.positionMs = 60000;
        view.durationMs = 180000;
        view.accent = RGB(0x8B, 0x5C, 0xF6);
        view.settings = &state->draft;
        view.background = fill;
        view.hasBackground = true;
        view.isPreview = true;
        DrawTrackView(hdc, rc, GetDpiForWindow(hwnd), view);
    }
}

LRESULT CALLBACK PreviewProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_CREATE)
    {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return 0;
    }

    switch (message)
    {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
    {
        PAINTSTRUCT paint{};
        HDC hdc = BeginPaint(hwnd, &paint);
        PaintPreview(hwnd, hdc);
        EndPaint(hwnd, &paint);
        return 0;
    }

    case WM_PRINT:
    case WM_PRINTCLIENT:
        PaintPreview(hwnd, reinterpret_cast<HDC>(wParam));
        return 0;

    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

LRESULT CALLBACK DialogProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_CREATE)
    {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return 0;
    }

    auto* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (message)
    {
    case WM_COMMAND:
    {
        if (!state)
        {
            break;
        }

        const int id = LOWORD(wParam);
        const int notification = HIWORD(wParam);

        switch (id)
        {
        case ID_THEME:
            if (notification == CBN_SELCHANGE)
            {
                const int theme =
                    static_cast<int>(SendMessageW(state->themeCombo, CB_GETCURSEL, 0, 0));
                if (theme >= 0 && theme < ThemeCount())
                {
                    state->draft.theme = static_cast<ThemeId>(theme);
                }
                UpdateFontButtons(state);
                InvalidateRect(state->preview, nullptr, TRUE);
            }
            break;

        case ID_SUBTITLE:
            if (notification == CBN_SELCHANGE)
            {
                const int subtitle =
                    static_cast<int>(SendMessageW(state->subtitleCombo, CB_GETCURSEL, 0, 0));
                if (subtitle >= 0 && subtitle < SubtitleCount())
                {
                    state->draft.subtitle = static_cast<SubtitleMode>(subtitle);
                }
                InvalidateRect(state->preview, nullptr, TRUE);
            }
            break;

        case ID_SHOW_PROGRESS:
            state->draft.showProgress =
                SendMessageW(state->showProgressCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
            InvalidateRect(state->preview, nullptr, TRUE);
            break;

        case ID_SHOW_ART:
            state->draft.showArt =
                SendMessageW(state->showArt, BM_GETCHECK, 0, 0) == BST_CHECKED;
            InvalidateRect(state->preview, nullptr, TRUE);
            break;

        case ID_SHOW_EMPTYART:
            state->draft.showEmptyArt =
                SendMessageW(state->showEmptyArt, BM_GETCHECK, 0, 0) == BST_CHECKED;
            InvalidateRect(state->preview, nullptr, TRUE);
            break;

        case ID_SCROLL_TEXT:
            if (notification == CBN_SELCHANGE)
            {
                const int scroll =
                    static_cast<int>(SendMessageW(state->scrollCombo, CB_GETCURSEL, 0, 0));
                if (scroll >= 0 && scroll < ScrollCount())
                {
                    state->draft.scrollMode = static_cast<ScrollMode>(scroll);
                }
                InvalidateRect(state->preview, nullptr, TRUE);
            }
            break;

        case ID_FLYOUT_ALIGN:
            if (notification == CBN_SELCHANGE)
            {
                const int align = static_cast<int>(
                    SendMessageW(state->flyoutAlignCombo, CB_GETCURSEL, 0, 0));
                if (align >= 0 && align < FlyoutAlignmentCount())
                {
                    state->draft.flyoutAlignment = static_cast<FlyoutAlignment>(align);
                }
                InvalidateRect(state->preview, nullptr, TRUE);
            }
            break;

        case ID_TITLE_FONT:
            PickFont(hwnd, state->dpi, state->draft.titleFont, L"Segoe UI Semibold", 13, false,
                     RGB(246, 247, 250));
            UpdateFontButtons(state);
            InvalidateRect(state->preview, nullptr, TRUE);
            break;

        case ID_ARTIST_FONT:
            PickFont(hwnd, state->dpi, state->draft.artistFont, L"Segoe UI", 10, false,
                     RGB(160, 166, 181));
            UpdateFontButtons(state);
            InvalidateRect(state->preview, nullptr, TRUE);
            break;

        case ID_DEFAULTS:
            state->draft.Reset();
            WriteControls(state);
            InvalidateRect(state->preview, nullptr, TRUE);
            break;

        case ID_APPLY:
            ApplySettings(state);
            break;

        case IDOK:
            ReadControls(state);
            state->draft.Save();
            if (state->onApply)
            {
                state->onApply(state->draft);
            }
            if (state->accepted)
            {
                *state->accepted = true;
            }
            DestroyWindow(hwnd);
            break;

        case IDCANCEL:
            DestroyWindow(hwnd);
            break;

        default:
            break;
        }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        delete state;
        return DefWindowProcW(hwnd, message, wParam, lParam);

    default:
        break;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void RegisterWindowClasses(HINSTANCE instance)
{
    static bool registered = false;
    if (registered)
    {
        return;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kDialogClass;
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpfnWndProc = DialogProc;
    RegisterClassExW(&wc);

    wc.hbrBackground = nullptr;
    wc.lpszClassName = kPreviewClass;
    wc.lpfnWndProc = PreviewProc;
    RegisterClassExW(&wc);

    registered = true;
}
} // namespace

bool ShowSettingsDialog(HWND owner, HINSTANCE instance, const BandSettings& initial,
                        const std::function<void(const BandSettings&)>& onApply)
{
    RegisterWindowClasses(instance);

    auto* state = new DialogState();
    state->instance = instance;
    state->draft = initial;
    state->onApply = onApply;
    state->dpi = owner ? GetDpiForWindow(owner) : 96;
    if (state->dpi == 0)
    {
        state->dpi = 96;
    }

    bool accepted = false;
    state->accepted = &accepted;

    RECT rc{ 0, 0, state->S(470), state->S(512) };
    AdjustWindowRectEx(&rc, WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_TOOLWINDOW);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;

    RECT work{};
    const HMONITOR monitor = MonitorFromWindow(owner ? owner : GetDesktopWindow(),
        MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{ sizeof(info) };
    if (GetMonitorInfoW(monitor, &info))
    {
        work = info.rcWork;
    }
    else
    {
        SetRect(&work, 0, 0, GetSystemMetrics(SM_CXSCREEN),
            GetSystemMetrics(SM_CYSCREEN));
    }

    const int workLeft   = static_cast<int>(work.left);
    const int workTop    = static_cast<int>(work.top);
    const int workRight  = static_cast<int>(work.right);
    const int workBottom = static_cast<int>(work.bottom);

    int x = workLeft + ((workRight - workLeft) - width) / 2;
    int y = workTop + ((workBottom - workTop) - height) / 2;

    if (width < workRight - workLeft)
    {
        x = std::clamp(x, workLeft, workRight - width);
    }
    else
    {
        x = workLeft;
    }
    if (height < workBottom - workTop)
    {
        y = std::clamp(y, workTop, workBottom - height);
    }
    else
    {
        y = workTop;
    }

    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, kDialogClass, L"DeskBand Settings",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, width, height, owner,
                                nullptr, instance, state);
    if (!hwnd)
    {
        delete state;
        return false;
    }

    state->hwnd = hwnd;
    CreateControls(state);
    WriteControls(state);

    if (owner)
    {
        EnableWindow(owner, FALSE);
    }
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);

    bool running = true;
    while (running && IsWindow(hwnd))
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                PostQuitMessage(static_cast<int>(message.wParam));
                running = false;
                break;
            }
            if (!IsDialogMessageW(hwnd, &message))
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }

        if (!running || !IsWindow(hwnd))
        {
            break;
        }

        MsgWaitForMultipleObjects(0, nullptr, FALSE, INFINITE, QS_ALLINPUT);
    }

    if (owner)
    {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }

    return accepted;
}

bool PickFontDialog(HWND owner, UINT dpi, FontSettings& font, const wchar_t* fallbackFamily,
                    int fallbackSize, bool fallbackBold, COLORREF fallbackColor)
{
    if (dpi == 0)
    {
        dpi = 96;
    }
    return PickFont(owner, dpi, font, fallbackFamily, fallbackSize, fallbackBold,
                    fallbackColor);
}
