#pragma once

#include <windows.h>

#include <functional>

#include "Settings.h"

bool ShowSettingsDialog(HWND owner, HINSTANCE instance, const BandSettings& initial,
                        const std::function<void(const BandSettings&)>& onApply);

bool PickFontDialog(HWND owner, UINT dpi, FontSettings& font, const wchar_t* fallbackFamily,
                    int fallbackSize, bool fallbackBold, COLORREF fallbackColor);
