#include "Renderer.h"

#include <objidl.h>
#include <gdiplus.h>
// #include <iostream>
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Gdiplus;

namespace
{
constexpr COLORREF kDefaultAccent = RGB(0x8B, 0x5C, 0xF6);

struct Palette
{
    Color cardTop;
    Color cardBottom;
    Color border;
    Color title;
    Color subtitle;
    Color accentFallback;
    float radius;
    float artRounding;
    bool  bevel;
    bool  glossy;
    bool  textShadow;
    bool  glow;
    const wchar_t* titleFamily;
    const wchar_t* subtitleFamily;
    bool  titleBold;
    int   button;   // 0 circle, 1 3D square, 2 glass, 3 flat, 4 outline
    int   progress; // 0 rounded, 1 sunken, 2 glass, 3 flat, 4 glow
    bool  useTaskbarBackground;
};

Palette PaletteFor(ThemeId theme)
{
    switch (theme)
    {
    case ThemeId::Win9x:
        return { Color(255, 192, 192, 192), Color(255, 192, 192, 192),
                 Color(255, 0, 0, 0), Color(255, 0, 0, 0), Color(255, 64, 64, 64),
                 Color(255, 0, 0, 128), 0.0f, 0.0f, true, false, false, false,
                 L"MS Sans Serif", L"MS Sans Serif", true, 1, 1, false };
    case ThemeId::LiquidGlass:
        return { Color(190, 246, 249, 255), Color(150, 200, 214, 238),
                 Color(160, 255, 255, 255), Color(255, 255, 255, 255),
                 Color(235, 236, 246, 255), Color(255, 150, 190, 255), 15.0f,
                 0.24f, false, true, true, false, L"Segoe UI Semibold", L"Segoe UI",
                 false, 2, 2, false };
    case ThemeId::Uwp:
        return { Color(255, 32, 32, 32), Color(255, 26, 26, 26), Color(0, 0, 0, 0),
                 Color(255, 255, 255, 255), Color(255, 170, 170, 170),
                 Color(255, 0, 120, 215), 4.0f, 0.06f, false, false, false, false,
                 L"Segoe UI Semibold", L"Segoe UI", false, 3, 3, false };
    case ThemeId::Black:
        return { Color(0, 0, 0, 0), Color(0, 0, 0, 0), Color(0, 0, 0, 0),
                 Color(255, 255, 255, 255), Color(255, 170, 170, 170),
                 Color(255, 0, 120, 215), 4.0f, 0.06f, false, false, false, false,
                 L"Segoe UI Semibold", L"Segoe UI", false, 3, 3, false };
    case ThemeId::Taskbar:
        return { Color(0, 0, 0, 0), Color(0, 0, 0, 0), Color(0, 0, 0, 0),
                 Color(255, 255, 255, 255), Color(200, 220, 225, 235),
                 Color(255, 0, 120, 215), 0.0f, 0.16f, false, false, true, false,
                 L"Segoe UI Semibold", L"Segoe UI", false, 0, 0, true };
    case ThemeId::Neon:
        return { Color(16, 16, 16, 1), Color(16, 16, 16, 1), Color(255, 0, 230, 255),
                 Color(255, 230, 250, 255), Color(255, 120, 220, 255),
                 Color(255, 0, 230, 255), 6.0f, 0.12f, false, false, false, true,
                 L"Consolas", L"Consolas", true, 4, 4, false };
    case ThemeId::Paper:
        return { Color(255, 250, 247, 240), Color(255, 242, 238, 228),
                 Color(255, 216, 210, 196), Color(255, 43, 43, 43),
                 Color(255, 107, 100, 89), Color(255, 181, 101, 29), 3.0f, 0.02f,
                 false, false, false, false, L"Georgia", L"Georgia", true, 3, 3, false };
    case ThemeId::Midnight:
    default:
        return { Color(240, 38, 40, 47), Color(248, 20, 21, 26), Color(32, 255, 255, 255),
                 Color(255, 246, 247, 250), Color(255, 160, 166, 181),
                 Color(255, 0x8B, 0x5C, 0xF6), 9.0f, 0.16f, false, false, false, false,
                 L"Segoe UI Semibold", L"Segoe UI", false, 0, 0, false };
    }
}

Color ToColor(COLORREF value)
{
    return Color(255, GetRValue(value), GetGValue(value), GetBValue(value));
}

Color Mix(Color a, Color b, float amount)
{
    const auto mix = [amount](BYTE x, BYTE y)
    {
        return static_cast<BYTE>(x + (y - x) * amount);
    };
    return Color(a.GetA(), mix(a.GetR(), b.GetR()), mix(a.GetG(), b.GetG()),
                 mix(a.GetB(), b.GetB()));
}

Color WithAlpha(Color value, BYTE alpha)
{
    return Color(alpha, value.GetR(), value.GetG(), value.GetB());
}

float Luminance(Color c)
{
    return (0.2126f * c.GetR() + 0.7152f * c.GetG() + 0.0722f * c.GetB()) / 255.0f;
}

Color ResolveAccent(ThemeId theme, COLORREF artAccent)
{
    const Color accent = ToColor(artAccent);
    switch (theme)
    {
    case ThemeId::Win9x:
        return Color(255, 0, 0, 128);
    case ThemeId::Paper:
        return Color(255, 181, 101, 29);
    case ThemeId::LiquidGlass:
        return Mix(accent, Color(255, 255, 255, 255), 0.38f);
    case ThemeId::Neon:
        return Mix(accent, Color(255, 255, 255, 255), 0.22f);
    default:
        return accent;
    }
}

void AddRoundedRect(GraphicsPath& path, const RectF& rect, float radius)
{
    float diameter = radius * 2.0f;
    diameter = std::min(diameter, std::min(rect.Width, rect.Height));
    if (diameter <= 0.0f)
    {
        path.AddRectangle(rect);
        return;
    }

    path.AddArc(rect.X, rect.Y, diameter, diameter, 180.0f, 90.0f);
    path.AddArc(rect.X + rect.Width - diameter, rect.Y, diameter, diameter, 270.0f, 90.0f);
    path.AddArc(rect.X + rect.Width - diameter, rect.Y + rect.Height - diameter,
                diameter, diameter, 0.0f, 90.0f);
    path.AddArc(rect.X, rect.Y + rect.Height - diameter, diameter, diameter, 90.0f, 90.0f);
    path.CloseFigure();
}

void RgbToHsl(double r, double g, double b, double& h, double& s, double& l)
{
    const double maximum = std::max({ r, g, b });
    const double minimum = std::min({ r, g, b });
    l = (maximum + minimum) * 0.5;
    const double delta = maximum - minimum;
    if (delta < 1e-6)
    {
        h = 0.0;
        s = 0.0;
        return;
    }

    s = (l > 0.5) ? delta / (2.0 - maximum - minimum) : delta / (maximum + minimum);
    if (maximum == r)
    {
        h = (g - b) / delta + (g < b ? 6.0 : 0.0);
    }
    else if (maximum == g)
    {
        h = (b - r) / delta + 2.0;
    }
    else
    {
        h = (r - g) / delta + 4.0;
    }
    h /= 6.0;
}

double HueToRgb(double p, double q, double t)
{
    if (t < 0.0) t += 1.0;
    if (t > 1.0) t -= 1.0;
    if (t < 1.0 / 6.0) return p + (q - p) * 6.0 * t;
    if (t < 0.5) return q;
    if (t < 2.0 / 3.0) return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
    return p;
}

void HslToRgb(double h, double s, double l, double& r, double& g, double& b)
{
    if (s <= 0.0)
    {
        r = g = b = l;
        return;
    }
    const double q = (l < 0.5) ? l * (1.0 + s) : l + s - l * s;
    const double p = 2.0 * l - q;
    r = HueToRgb(p, q, h + 1.0 / 3.0);
    g = HueToRgb(p, q, h);
    b = HueToRgb(p, q, h - 1.0 / 3.0);
}

void DrawBevel(Graphics& graphics, const RectF& box, float scale, bool pressed)
{
    SolidBrush face(Color(255, 192, 192, 192));
    graphics.FillRectangle(&face, box);

    Pen black(Color(255, 0, 0, 0), 1.0f * scale);
    graphics.DrawRectangle(&black, RectF(box.X, box.Y, box.Width - 1.0f * scale,
                                         box.Height - 1.0f * scale));

    const Color light = pressed ? Color(255, 128, 128, 128) : Color(255, 255, 255, 255);
    const Color dark = pressed ? Color(255, 255, 255, 255) : Color(255, 128, 128, 128);

    Pen lightPen(light, 1.0f * scale);
    Pen darkPen(dark, 1.0f * scale);
    graphics.DrawLine(&lightPen, box.X + 1.0f * scale, box.Y + 1.0f * scale,
                      box.X + box.Width - 2.0f * scale, box.Y + 1.0f * scale);
    graphics.DrawLine(&lightPen, box.X + 1.0f * scale, box.Y + 1.0f * scale,
                      box.X + 1.0f * scale, box.Y + box.Height - 2.0f * scale);
    graphics.DrawLine(&darkPen, box.X + 1.0f * scale, box.Y + box.Height - 2.0f * scale,
                      box.X + box.Width - 2.0f * scale, box.Y + box.Height - 2.0f * scale);
    graphics.DrawLine(&darkPen, box.X + box.Width - 2.0f * scale, box.Y + 1.0f * scale,
                      box.X + box.Width - 2.0f * scale, box.Y + box.Height - 2.0f * scale);
}

void DrawPlayPauseGlyph(Graphics& graphics, const RectF& box, bool playing, Color color,
                        float scale)
{
    SolidBrush brush(color);
    const float centerX = box.X + box.Width * 0.5f;
    const float centerY = box.Y + box.Height * 0.5f;

    if (playing)
    {
        const float barWidth = 2.5f * scale;
        const float barHeight = 7.0f * scale;
        const float gap = 2.6f * scale;
        graphics.FillRectangle(&brush, RectF(centerX - gap * 0.5f - barWidth,
                                             centerY - barHeight * 0.5f, barWidth, barHeight));
        graphics.FillRectangle(&brush, RectF(centerX + gap * 0.5f,
                                             centerY - barHeight * 0.5f, barWidth, barHeight));
    }
    else
    {
        const float glyphHeight = 7.0f * scale;
        const float glyphWidth = 6.0f * scale;
        const PointF triangle[3] = {
            PointF(centerX - glyphWidth * 0.5f + 0.7f * scale, centerY - glyphHeight * 0.5f),
            PointF(centerX - glyphWidth * 0.5f + 0.7f * scale, centerY + glyphHeight * 0.5f),
            PointF(centerX + glyphWidth * 0.5f + 0.7f * scale, centerY)
        };
        graphics.FillPolygon(&brush, triangle, 3);
    }
}

void DrawSkipGlyph(Graphics& graphics, const RectF& box, bool forward, Color color, float scale)
{
    SolidBrush brush(color);
    const float centerX = box.X + box.Width * 0.5f;
    const float centerY = box.Y + box.Height * 0.5f;
    const float glyphHeight = 7.0f * scale;
    const float glyphWidth = 4.5f * scale;
    const float barWidth = 1.6f * scale;
    const float barGap = 1.0f * scale;

    const float groupWidth = glyphWidth + barGap + barWidth;
    const float left = centerX - groupWidth * 0.5f;
    const float triangleLeft = forward ? left : left + barWidth + barGap;
    const float triangleRight = triangleLeft + glyphWidth;
    const float barX = forward ? left + glyphWidth + barGap : left;

    const PointF triangle[3] = {
        PointF(forward ? triangleLeft : triangleRight, centerY - glyphHeight * 0.5f),
        PointF(forward ? triangleLeft : triangleRight, centerY + glyphHeight * 0.5f),
        PointF(forward ? triangleRight : triangleLeft, centerY)
    };
    graphics.FillPolygon(&brush, triangle, 3);
    graphics.FillRectangle(&brush, RectF(barX, centerY - glyphHeight * 0.5f, barWidth,
                                         glyphHeight));
}

std::wstring FormatTime(long long ms)
{
    if (ms < 0)
    {
        ms = 0;
    }

    const long long totalSeconds = ms / 1000;
    const long long hours = totalSeconds / 3600;
    const long long minutes = (totalSeconds / 60) % 60;
    const long long seconds = totalSeconds % 60;

    wchar_t buffer[32]{};
    if (hours > 0)
    {
        swprintf_s(buffer, L"%lld:%02lld:%02lld", hours, minutes, seconds);
    }
    else
    {
        swprintf_s(buffer, L"%lld:%02lld", minutes, seconds);
    }
    return buffer;
}

const wchar_t* PlaybackTypeText(int type)
{
    switch (type)
    {
    case 1:  return L"Music";
    case 2:  return L"Video";
    case 3:  return L"Image";
    default: return L"";
    }
}

RECT ToRect(const RectF& rect)
{
    return RECT{ static_cast<LONG>(std::lround(rect.X)),
                 static_cast<LONG>(std::lround(rect.Y)),
                 static_cast<LONG>(std::lround(rect.X + rect.Width)),
                 static_cast<LONG>(std::lround(rect.Y + rect.Height)) };
}

void DrawVolumeGlyph(Graphics& graphics, const RectF& box, Color color, float volume,
                     bool muted, float scale)
{
    SolidBrush brush(color);
    const float centerX = box.X + box.Width * 0.30f;
    const float centerY = box.Y + box.Height * 0.5f;
    const float halfHeight = box.Height * 0.24f;
    const float bodyWidth = box.Width * 0.14f;

    graphics.FillRectangle(&brush,
        RectF(centerX - bodyWidth * 1.4f, centerY - halfHeight, bodyWidth,
              halfHeight * 2.0f));

    const PointF cone[3] = {
        PointF(centerX - bodyWidth * 0.4f, centerY - halfHeight),
        PointF(centerX - bodyWidth * 0.4f, centerY + halfHeight),
        PointF(centerX + bodyWidth * 0.9f, centerY)
    };
    graphics.FillPolygon(&brush, cone, 3);

    const bool silent = muted || volume <= 0.01f;
    if (silent)
    {
        Pen pen(color, 1.5f * scale);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        graphics.DrawLine(&pen, centerX + bodyWidth * 1.2f, centerY - halfHeight,
            centerX + bodyWidth * 2.4f, centerY + halfHeight);
        graphics.DrawLine(&pen, centerX + bodyWidth * 2.4f, centerY - halfHeight,
            centerX + bodyWidth * 1.2f, centerY + halfHeight);
        return;
    }

    Pen arcPen(color, 1.3f * scale);
    arcPen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    const float baseX = centerX + bodyWidth * 0.8f;
    const float radius1 = box.Width * 0.12f;
    graphics.DrawArc(&arcPen, baseX, centerY - radius1, radius1 * 2.0f, radius1 * 2.0f,
        -55.0f, 110.0f);
    if (volume > 0.5f)
    {
        const float radius2 = box.Width * 0.22f;
        graphics.DrawArc(&arcPen, baseX, centerY - radius2, radius2 * 2.0f, radius2 * 2.0f,
            -55.0f, 110.0f);
    }
}

Color DrawButtonSurface(Graphics& graphics, const RectF& box, const Palette& palette,
                        Color accent, bool hovered, bool primary, bool lightSurface,
                        float scale)
{
    switch (palette.button)
    {
    case 1: // Win9x 3D
        DrawBevel(graphics, box, scale, hovered);
        return Color(255, 0, 0, 0);

    case 2: // glass
    {
        SolidBrush fill(Color(static_cast<BYTE>(hovered ? 90 : 48), 255, 255, 255));
        graphics.FillEllipse(&fill, box);
        Pen border(Color(180, 255, 255, 255), 1.0f * scale);
        graphics.DrawEllipse(&border, box);
        if (primary)
        {
            SolidBrush accentFill(Color(220, accent.GetR(), accent.GetG(), accent.GetB()));
            const RectF inner(box.X + 2.0f * scale, box.Y + 2.0f * scale,
                box.Width - 4.0f * scale, box.Height - 4.0f * scale);
            graphics.FillEllipse(&accentFill, inner);
            return Color(255, 255, 255, 255);
        }
        return lightSurface ? Color(255, 36, 46, 64) : Color(255, 255, 255, 255);
    }

    case 4: // neon outline
    {
        SolidBrush fill(Color(static_cast<BYTE>(hovered ? 60 : 26), accent.GetR(),
                              accent.GetG(), accent.GetB()));
        graphics.FillEllipse(&fill, box);
        Pen border(WithAlpha(accent, static_cast<BYTE>(hovered ? 255 : 150)),
            1.0f * scale);
        graphics.DrawEllipse(&border, box);
        return hovered ? Color(255, 255, 255, 255) : accent;
    }

    case 3: // flat / UWP
    case 0: // midnight
    default:
    {
        if (primary)
        {
            SolidBrush fill(hovered ? Mix(accent, Color(255, 255, 255, 255), 0.16f)
                                    : accent);
            graphics.FillEllipse(&fill, box);
            Pen ring(Color(static_cast<BYTE>(hovered ? 110 : 60), 255, 255, 255),
                1.0f * scale);
            graphics.DrawEllipse(&ring, box);
            return Color(255, 255, 255, 255);
        }

        if (hovered)
        {
            SolidBrush fill(lightSurface ? Color(30, 0, 0, 0) : Color(38, 255, 255, 255));
            graphics.FillEllipse(&fill, box);
        }
        if (lightSurface)
        {
            return hovered ? Color(255, 30, 36, 48) : Color(255, 58, 66, 82);
        }
        return hovered ? Color(255, 250, 250, 252) : Color(215, 205, 210, 222);
    }
    }
}

struct ResolvedFont
{
    const wchar_t* family;
    float          size;
    bool           bold;
    bool           italic;
    Color          color;
};

ResolvedFont ResolveFont(const FontSettings& settings, const wchar_t* defaultFamily,
                         bool defaultBold, float autoSize, Color defaultColor, float scale)
{
    ResolvedFont font{};
    font.family = settings.family.empty() ? defaultFamily : settings.family.c_str();
    font.size = settings.sizePx > 0 ? static_cast<float>(settings.sizePx) * scale : autoSize;
    font.bold = settings.family.empty() ? defaultBold : settings.bold;
    font.italic = settings.italic;
    font.color = settings.color == CLR_INVALID ? defaultColor : ToColor(settings.color);
    return font;
}
} // namespace

bool ThemeHasTransparentBackground(ThemeId theme)
{
    const Palette palette = PaletteFor(theme);
    if (palette.useTaskbarBackground)
    {
        return true;
    }
    
    return !palette.bevel && palette.radius > 0.0f;
}

COLORREF ExtractAccent(const Bitmap& art)
{
    Bitmap thumb(24, 24, PixelFormat32bppARGB);
    {
        Graphics graphics(&thumb);
        graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        graphics.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        graphics.DrawImage(const_cast<Bitmap*>(&art), Rect(0, 0, 24, 24));
    }

    BitmapData data{};
    const Rect rect(0, 0, 24, 24);
    if (thumb.LockBits(&rect, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok)
    {
        return kDefaultAccent;
    }

    double weightedR = 0.0, weightedG = 0.0, weightedB = 0.0, weight = 0.0;
    double plainR = 0.0, plainG = 0.0, plainB = 0.0, plainCount = 0.0;

    for (int y = 0; y < rect.Height; ++y)
    {
        const BYTE* row = static_cast<const BYTE*>(data.Scan0) + y * data.Stride;
        for (int x = 0; x < rect.Width; ++x)
        {
            const BYTE b = row[x * 4 + 0];
            const BYTE g = row[x * 4 + 1];
            const BYTE r = row[x * 4 + 2];
            const BYTE a = row[x * 4 + 3];
            if (a < 128)
            {
                continue;
            }

            const double rf = r / 255.0;
            const double gf = g / 255.0;
            const double bf = b / 255.0;
            const double maximum = std::max({ rf, gf, bf });
            const double minimum = std::min({ rf, gf, bf });
            const double saturation = (maximum > 0.0) ? (maximum - minimum) / maximum : 0.0;

            double pixelWeight = saturation * saturation + 0.02;
            if (maximum < 0.08 || minimum > 0.95)
            {
                pixelWeight *= 0.1;
            }

            weightedR += rf * pixelWeight;
            weightedG += gf * pixelWeight;
            weightedB += bf * pixelWeight;
            weight += pixelWeight;

            plainR += rf;
            plainG += gf;
            plainB += bf;
            plainCount += 1.0;
        }
    }

    thumb.UnlockBits(&data);

    double r = 0.0, g = 0.0, b = 0.0;
    if (weight > 0.5)
    {
        r = weightedR / weight;
        g = weightedG / weight;
        b = weightedB / weight;
    }
    else if (plainCount > 0.0)
    {
        r = plainR / plainCount;
        g = plainG / plainCount;
        b = plainB / plainCount;
    }
    else
    {
        return kDefaultAccent;
    }

    double h = 0.0, s = 0.0, l = 0.0;
    RgbToHsl(r, g, b, h, s, l);
    if (s < 0.12)
    {
        return kDefaultAccent;
    }

    s = std::max(s, 0.55);
    l = std::clamp(l, 0.44, 0.60);
    HslToRgb(h, s, l, r, g, b);

    return RGB(static_cast<BYTE>(std::lround(r * 255.0)),
               static_cast<BYTE>(std::lround(g * 255.0)),
               static_cast<BYTE>(std::lround(b * 255.0)));
}

BandLayout DrawTrackView(HDC hdc, const RECT& rc, UINT dpi, const TrackView& view)
{
    BandLayout layout;
    const float scale = (dpi == 0) ? 1.0f : static_cast<float>(dpi) / 96.0f;
    const float width = static_cast<float>(rc.right - rc.left);
    const float height = static_cast<float>(rc.bottom - rc.top);
    if (width < 8.0f || height < 8.0f)
    {
        return layout;
    }

    constexpr int kSuperSample = 3;
    const int offW = static_cast<int>(std::ceil(width * kSuperSample));
    const int offH = static_cast<int>(std::ceil(height * kSuperSample));
    Bitmap offscreen(offW, offH, PixelFormat32bppPARGB);
    if (offscreen.GetLastStatus() != Ok)
    {
        return layout;
    }

    const BandSettings fallbackSettings;
    const BandSettings& settings = view.settings ? *view.settings : fallbackSettings;
    const Palette palette = PaletteFor(settings.theme);
    const Color accent = ResolveAccent(settings.theme, view.accent);

    const bool onTaskbar = palette.useTaskbarBackground && view.hasBackground;
    const float bgLum = onTaskbar ? Luminance(ToColor(view.background)) : -1.0f;

    Graphics graphics(&offscreen);
    graphics.ScaleTransform(static_cast<REAL>(kSuperSample),
                            static_cast<REAL>(kSuperSample));
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.SetTextRenderingHint(palette.bevel ? TextRenderingHintSystemDefault
                                                : TextRenderingHintAntiAliasGridFit);
    graphics.SetCompositingMode(CompositingModeSourceOver);

    const Color accentLight = Mix(accent, Color(255, 255, 255, 255), 0.24f);
    const Color accentDark = Mix(accent, Color(0, 0, 0), 0.42f);
    
    Color titleDefault = palette.title;
    Color subtitleDefault = palette.subtitle;
    if (onTaskbar)
    {
        titleDefault    = bgLum > 0.55f ? Color(255, 22, 24, 30)
                                        : Color(255, 246, 247, 250);
        subtitleDefault = bgLum > 0.55f ? Color(255, 88, 94, 106)
                                        : Color(255, 168, 173, 186);
    }

    const auto shadowFor = [&](Color textColor)
    {
        struct Shadow { bool on; Color color; };
        if (!onTaskbar)
        {
            return Shadow{ palette.textShadow, Color(110, 0, 0, 0) };
        }
        const bool on = std::fabs(Luminance(textColor) - bgLum) < 0.35f;
        return Shadow{ on, bgLum > 0.5f ? Color(100, 0, 0, 0)
                                        : Color(100, 255, 255, 255) };
    };

    const auto marqueeOffset = [&](float overflow) -> float
    {
        if (view.scrollMode == ScrollMode::Off || overflow <= 0.5f)
        {
            return 0.0f;
        }

        constexpr ULONGLONG kLeadPauseMs = 1200;
        constexpr ULONGLONG kEndPauseMs = 1200;
        const float speed = 36.0f * scale; // px per sec
        if (view.scrollElapsedMs <= kLeadPauseMs)
        {
            return 0.0f;
        }
        const double scrollMs = static_cast<double>(overflow) / speed * 1000.0;
        const double cycleMs = scrollMs + static_cast<double>(kEndPauseMs);
        const ULONGLONG active = view.scrollElapsedMs - kLeadPauseMs;
        const double t = static_cast<double>(active % static_cast<ULONGLONG>(cycleMs));
        const float progress = static_cast<float>(std::min(t / scrollMs, 1.0));
        return overflow * progress;
    };

    const auto infiniteOffset = [&](float cycle) -> float
    {
        constexpr ULONGLONG kLeadPauseMs = 900;
        if (view.scrollElapsedMs <= kLeadPauseMs)
        {
            return 0.0f;
        }
        const float speed = 36.0f * scale;
        const double activeMs = static_cast<double>(view.scrollElapsedMs - kLeadPauseMs);
        const double travelled = activeMs / 1000.0 * static_cast<double>(speed);
        return static_cast<float>(std::fmod(travelled, static_cast<double>(cycle)));
    };

    if (!palette.useTaskbarBackground)
    {
        const float inset = 1.0f * scale;
        const RectF card(inset * 0.5f, inset * 0.5f, width - inset, height - inset);
        const float radius = palette.radius * scale;

        if (palette.bevel)
        {
            DrawBevel(graphics, card, scale, false);
        }
        else
        {
            GraphicsPath cardPath;
            AddRoundedRect(cardPath, card, radius);

            LinearGradientBrush background(card, palette.cardTop, palette.cardBottom,
                                        LinearGradientModeVertical);
            graphics.FillPath(&background, &cardPath);

            if (palette.glossy)
            {
                graphics.SetClip(&cardPath);
                const RectF glossRect(card.X, card.Y, card.Width, card.Height * 0.55f);
                LinearGradientBrush gloss(glossRect, Color(110, 255, 255, 255),
                                        Color(0, 255, 255, 255), LinearGradientModeVertical);
                graphics.FillRectangle(&gloss, glossRect);
                graphics.ResetClip();
            }

            if (palette.glow)
            {
                for (int i = 3; i >= 1; --i)
                {
                    const BYTE alpha = static_cast<BYTE>(35 + (3 - i) * 55);
                    Pen glow(WithAlpha(accent, alpha), static_cast<float>(i) * 1.8f * scale);
                    graphics.DrawPath(&glow, &cardPath);
                }
            }
            else if (palette.border.GetA() > 0)
            {
                Pen border(palette.border, 1.0f * scale);
                graphics.DrawPath(&border, &cardPath);
            }
        }

    }

    const float padX = std::round(6.0f * scale);
    const float padY = std::round(2.0f * scale);

    const float artSize = height - padY * 2.0f - 1.0f * scale;
    const RectF artRect(padX, (height - artSize) * 0.5f, artSize, artSize);
    const float artRadius = artSize * palette.artRounding;

    const float buttonSize = std::round(16.0f * scale);
    const float buttonGap = std::round(3.0f * scale);
    float textRight = width - padX;
    if (view.hasSession)
    {
        const float buttonY = (height - buttonSize) * 0.5f;
        const auto makeRect = [&](float x)
        {
            return RECT{ static_cast<LONG>(std::lround(x)),
                         static_cast<LONG>(std::lround(buttonY)),
                         static_cast<LONG>(std::lround(x + buttonSize)),
                         static_cast<LONG>(std::lround(buttonY + buttonSize)) };
        };

        const float nextX = textRight - buttonSize;
        layout.next = makeRect(nextX);
        layout.hasNext = true;

        const float badgeX = nextX - buttonGap - buttonSize;
        layout.badge = makeRect(badgeX);
        layout.hasBadge = true;

        const float previousX = badgeX - buttonGap - buttonSize;
        layout.previous = makeRect(previousX);
        layout.hasPrevious = true;

        textRight = previousX - std::round(6.0f * scale);
    }

    float textLeft = artRect.X + artRect.Width + std::round(8.0f * scale);

    const float contentTop = padY;
    const float contentBottom = height - padY - (settings.showProgress ? 3.0f * scale : 0.0f);
    const float availableHeight = contentBottom - contentTop;

    const bool twoLines = !view.subtitle.empty();
    ResolvedFont titleFontSpec = ResolveFont(
        settings.titleFont, palette.titleFamily, palette.titleBold,
        std::clamp(std::round(height * 0.40f), 11.0f * scale, 15.0f * scale),
        titleDefault, scale);
    ResolvedFont subtitleFontSpec = ResolveFont(
        settings.artistFont, palette.subtitleFamily, false,
        std::clamp(std::round(height * 0.31f), 9.0f * scale, 12.0f * scale),
        subtitleDefault, scale);

    float blockHeight = titleFontSpec.size + (twoLines ? subtitleFontSpec.size : 0.0f);
    if (blockHeight > availableHeight && blockHeight > 0.0f)
    {
        const float fit = availableHeight / blockHeight;
        titleFontSpec.size *= fit;
        subtitleFontSpec.size *= fit;
        blockHeight = availableHeight;
    }

    const float textTop = contentTop + (availableHeight - blockHeight) * 0.5f;

    {
        // view.hasSession 
        // view.isPreview 
        // settings.showEmptyArt
        // settings.showArt

        bool bDrawArt = settings.showArt;
        bool bEmptySession = !view.hasSession;
        bool bSettingsPreview = view.isPreview;
        bool bDrawEmptyArt = settings.showEmptyArt;
        GraphicsPath artPath;

        /*
        std::cout << std::boolalpha;
        std::cout << "bDrawArt: " << bDrawArt << std::endl;
        std::cout << "bEmptySession: " << bEmptySession << std::endl;
        std::cout << "bSettingsPreview: " << bSettingsPreview << std::endl;
        std::cout << "bDrawEmptyArt: " << bDrawEmptyArt << std::endl;
        */

        if ( bDrawArt )
        {
            // empty track art
            if ( bEmptySession || bSettingsPreview )
            {
                if ( bDrawEmptyArt || bSettingsPreview )
                {
                    AddRoundedRect(artPath, artRect, artRadius);

                    LinearGradientBrush placeholder(artRect, accentLight, accentDark, 60.0f);
                    graphics.FillPath(&placeholder, &artPath);
        
                    FontFamily symbolFamily(L"Segoe UI Symbol");
                    FontFamily uiFamily(L"Segoe UI");
                    const FontFamily* family = symbolFamily.IsAvailable() ? &symbolFamily : &uiFamily;
                    Font noteFont(family, artSize * 0.50f, FontStyleRegular, UnitPixel);
        
                    StringFormat centered;
                    centered.SetAlignment(StringAlignmentCenter);
                    centered.SetLineAlignment(StringAlignmentCenter);
        
                    SolidBrush noteBrush(Color(225, 255, 255, 255));
                    graphics.DrawString(L"\u266A", -1, &noteFont, artRect, &centered, &noteBrush);
                }
                else 
                    textLeft = std::round(8.0f * scale);
            }
            else // normal track art
            {   
                AddRoundedRect(artPath, artRect, artRadius);

                if (view.art && view.art->GetLastStatus() == Ok)
                {
                    graphics.SetClip(&artPath);
                    graphics.DrawImage(view.art, artRect);
                    graphics.ResetClip();
                }

                if (palette.bevel)
                {
                    Pen black(Color(255, 0, 0, 0), 1.0f * scale);
                    graphics.DrawPath(&black, &artPath);
                    Pen light(Color(255, 255, 255, 255), 1.0f * scale);
                    graphics.DrawLine(&light, artRect.X + 1.0f * scale, artRect.Y + 1.0f * scale,
                                    artRect.X + artRect.Width - 2.0f * scale,
                                    artRect.Y + 1.0f * scale);
                    graphics.DrawLine(&light, artRect.X + 1.0f * scale, artRect.Y + 1.0f * scale,
                                    artRect.X + 1.0f * scale,
                                    artRect.Y + artRect.Height - 2.0f * scale);
                    Pen dark(Color(255, 128, 128, 128), 1.0f * scale);
                    graphics.DrawLine(&dark, artRect.X + 1.0f * scale,
                                    artRect.Y + artRect.Height - 2.0f * scale,
                                    artRect.X + artRect.Width - 2.0f * scale,
                                    artRect.Y + artRect.Height - 2.0f * scale);
                    graphics.DrawLine(&dark, artRect.X + artRect.Width - 2.0f * scale,
                                    artRect.Y + 1.0f * scale,
                                    artRect.X + artRect.Width - 2.0f * scale,
                                    artRect.Y + artRect.Height - 2.0f * scale);
                }
                else
                {
                    Pen artBorder(Color(44, 255, 255, 255), 1.0f * scale);
                    graphics.DrawPath(&artBorder, &artPath);
                }
            }
        }
        else 
            textLeft = std::round(8.0f * scale);
    }

    {
        FontFamily titleFamily(titleFontSpec.family);
        FontFamily subtitleFamily(subtitleFontSpec.family);
        FontFamily uiFamily(L"Segoe UI");

        const FontFamily* titleFamilyPtr = titleFamily.IsAvailable() ? &titleFamily : &uiFamily;
        const FontFamily* subtitleFamilyPtr =
            subtitleFamily.IsAvailable() ? &subtitleFamily : &uiFamily;

        INT titleStyle = FontStyleRegular;
        if (titleFontSpec.bold) titleStyle |= FontStyleBold;
        if (titleFontSpec.italic) titleStyle |= FontStyleItalic;

        INT subtitleStyle = FontStyleRegular;
        if (subtitleFontSpec.bold) subtitleStyle |= FontStyleBold;
        if (subtitleFontSpec.italic) subtitleStyle |= FontStyleItalic;

        Font titleFont(titleFamilyPtr, titleFontSpec.size, titleStyle, UnitPixel);
        Font subtitleFont(subtitleFamilyPtr, subtitleFontSpec.size, subtitleStyle, UnitPixel);

        StringFormat textFormat;
        textFormat.SetTrimming(StringTrimmingEllipsisCharacter);
        textFormat.SetFormatFlags(StringFormatFlagsNoWrap);
        textFormat.SetLineAlignment(StringAlignmentCenter);
        textFormat.SetAlignment(StringAlignmentNear);

        const std::wstring title = view.hasSession ? view.title : view.emptyText;
        const Color titleColor = view.hasSession ? titleFontSpec.color : subtitleDefault;
        const RectF titleRect(textLeft, textTop, textRight - textLeft,
            titleFontSpec.size + 1.0f * scale);

        StringFormat measureFormat;
        measureFormat.SetFormatFlags(StringFormatFlagsNoWrap);
        measureFormat.SetTrimming(StringTrimmingNone);
        measureFormat.SetAlignment(StringAlignmentNear);
        measureFormat.SetLineAlignment(StringAlignmentCenter);

        RectF titleBounds(0.0f, 0.0f, 0.0f, 0.0f);
        graphics.MeasureString(title.c_str(), -1, &titleFont, PointF(0.0f, 0.0f),
            &measureFormat, &titleBounds);
        const float titleOverflow = std::max(0.0f, titleBounds.Width - titleRect.Width);

        const float scrollGap = 48.0f * scale;
        const bool infinite = view.scrollMode == ScrollMode::Infinite;

        float titleOffset = 0.0f;
        float titleCycle = 0.0f;
        if (view.scrollMode == ScrollMode::Marquee)
        {
            titleOffset = marqueeOffset(titleOverflow);
        }
        else if (infinite && titleOverflow > 0.5f)
        {
            titleCycle = titleBounds.Width + scrollGap;
            titleOffset = infiniteOffset(titleCycle);
        }
        const bool titleWrap = infinite && titleOffset > 0.0f;
        const float titleDrawWidth = titleOffset > 0.0f
            ? titleBounds.Width + 2.0f * scale
            : titleRect.Width;
        if (titleOffset > 0.0f)
        {
            graphics.SetClip(titleRect);
        }

        const auto titleShadow = shadowFor(titleColor);
        const auto drawTitleAt = [&](float x)
        {
            if (titleShadow.on)
            {
                SolidBrush shadow(titleShadow.color);
                const RectF shadowRect(x + 1.0f * scale, titleRect.Y + 1.0f * scale,
                    titleDrawWidth, titleRect.Height);
                graphics.DrawString(title.c_str(), -1, &titleFont, shadowRect, &textFormat,
                    &shadow);
            }
            SolidBrush titleBrush(titleColor);
            const RectF drawRect(x, titleRect.Y, titleDrawWidth, titleRect.Height);
            graphics.DrawString(title.c_str(), -1, &titleFont, drawRect, &textFormat,
                &titleBrush);
        };
        drawTitleAt(titleRect.X - titleOffset);
        if (titleWrap)
        {
            drawTitleAt(titleRect.X - titleOffset + titleCycle);
        }
        if (titleOffset > 0.0f)
        {
            graphics.ResetClip();
        }

        if (twoLines)
        {
            const RectF subtitleRect(textLeft, textTop + titleFontSpec.size,
                textRight - textLeft, subtitleFontSpec.size + 1.0f * scale);

            RectF subtitleBounds(0.0f, 0.0f, 0.0f, 0.0f);
            graphics.MeasureString(view.subtitle.c_str(), -1, &subtitleFont,
                PointF(0.0f, 0.0f), &measureFormat, &subtitleBounds);
            const float subtitleOverflow =
                std::max(0.0f, subtitleBounds.Width - subtitleRect.Width);

            float subtitleOffset = 0.0f;
            float subtitleCycle = 0.0f;
            if (view.scrollMode == ScrollMode::Marquee)
            {
                subtitleOffset = marqueeOffset(subtitleOverflow);
            }
            else if (infinite && subtitleOverflow > 0.5f)
            {
                subtitleCycle = subtitleBounds.Width + scrollGap;
                subtitleOffset = infiniteOffset(subtitleCycle);
            }
            const bool subtitleWrap = infinite && subtitleOffset > 0.0f;
            const float subtitleDrawWidth = subtitleOffset > 0.0f
                ? subtitleBounds.Width + 2.0f * scale
                : subtitleRect.Width;
            if (subtitleOffset > 0.0f)
            {
                graphics.SetClip(subtitleRect);
            }

            const auto subShadow = shadowFor(subtitleFontSpec.color);
            const auto drawSubtitleAt = [&](float x)
            {
                if (subShadow.on)
                {
                    SolidBrush shadow(subShadow.color);
                    const RectF shadowRect(x + 1.0f * scale, subtitleRect.Y + 1.0f * scale,
                        subtitleDrawWidth, subtitleRect.Height);
                    graphics.DrawString(view.subtitle.c_str(), -1, &subtitleFont, shadowRect,
                        &textFormat, &shadow);
                }
                SolidBrush subtitleBrush(subtitleFontSpec.color);
                const RectF drawRect(x, subtitleRect.Y, subtitleDrawWidth,
                    subtitleRect.Height);
                graphics.DrawString(view.subtitle.c_str(), -1, &subtitleFont, drawRect,
                    &textFormat, &subtitleBrush);
            };
            drawSubtitleAt(subtitleRect.X - subtitleOffset);
            if (subtitleWrap)
            {
                drawSubtitleAt(subtitleRect.X - subtitleOffset + subtitleCycle);
            }
            if (subtitleOffset > 0.0f)
            {
                graphics.ResetClip();
            }

            layout.scrollActive = view.scrollMode != ScrollMode::Off &&
            (titleOverflow > 0.5f || subtitleOverflow > 0.5f);
        }
        else
        {
            layout.scrollActive = view.scrollMode != ScrollMode::Off &&
                titleOverflow > 0.5f;
        }
    }

    const bool hasProgress = view.hasSession && view.durationMs > 0 && settings.showProgress &&
                             textRight > textLeft + 2.0f * scale;
    if (hasProgress)
    {
        const float fraction = std::clamp(
            view.seeking ? view.seekFraction
                         : static_cast<float>(static_cast<double>(view.positionMs) /
                                              static_cast<double>(view.durationMs)),
            0.0f, 1.0f);
        const float y = height - 3.0f * scale;
        const float trackWidth = textRight - textLeft;

        layout.progress = RECT{ static_cast<LONG>(std::lround(textLeft)),
                                static_cast<LONG>(std::lround(y - 4.0f * scale)),
                                static_cast<LONG>(std::lround(textRight)),
                                static_cast<LONG>(std::lround(y + 4.0f * scale)) };
        layout.hasProgress = true;

        if (palette.progress == 1)
        {
            const RectF box(textLeft, y - 2.5f * scale, trackWidth, 5.0f * scale);
            SolidBrush face(Color(255, 160, 160, 160));
            graphics.FillRectangle(&face, box);
            Pen black(Color(255, 0, 0, 0), 1.0f * scale);
            graphics.DrawRectangle(&black, box);
            Pen dark(Color(255, 96, 96, 96), 1.0f * scale);
            graphics.DrawLine(&dark, box.X + 1.0f * scale, box.Y + 1.0f * scale,
                              box.X + box.Width - 2.0f * scale, box.Y + 1.0f * scale);
            Pen light(Color(255, 255, 255, 255), 1.0f * scale);
            graphics.DrawLine(&light, box.X + 1.0f * scale,
                              box.Y + box.Height - 2.0f * scale,
                              box.X + box.Width - 2.0f * scale,
                              box.Y + box.Height - 2.0f * scale);

            if (fraction > 0.0f)
            {
                SolidBrush fill(Color(255, 0, 0, 128));
                graphics.FillRectangle(&fill, RectF(box.X + 1.0f * scale, box.Y + 1.0f * scale,
                                                    (box.Width - 2.0f * scale) * fraction,
                                                    box.Height - 2.0f * scale));
            }
        }
        else
        {
            Color trackColor(36, 255, 255, 255);
            if (palette.progress == 2) trackColor = Color(80, 255, 255, 255);
            if (palette.progress == 3) trackColor = Color(60, 255, 255, 255);
            if (palette.progress == 4) trackColor = Color(60, accent.GetR(), accent.GetG(),
                                                          accent.GetB());

            Pen track(trackColor, 2.0f * scale);
            if (palette.progress == 0 || palette.progress == 2 || palette.progress == 4)
            {
                track.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
            }
            graphics.DrawLine(&track, textLeft, y, textRight, y);

            if (fraction > 0.0f)
            {
                const float progressX = textLeft + trackWidth * fraction;
                if (palette.progress == 4)
                {
                    Pen glow(WithAlpha(accent, 60), 5.0f * scale);
                    glow.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
                    graphics.DrawLine(&glow, textLeft, y, progressX, y);
                }

                Pen progress(accent, 2.0f * scale);
                if (palette.progress != 3)
                {
                    progress.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
                }
                graphics.DrawLine(&progress, textLeft, y, progressX, y);
            }

            if ((view.hover == BandControl::Progress || view.seeking) && palette.progress != 3)
            {
                const float thumbX = textLeft + trackWidth * fraction;
                SolidBrush thumb(accent);
                graphics.FillEllipse(&thumb, thumbX - 3.0f * scale, y - 3.0f * scale,
                                     6.0f * scale, 6.0f * scale);
                Pen thumbRing(Color(220, 255, 255, 255), 1.0f * scale);
                graphics.DrawEllipse(&thumbRing, thumbX - 3.0f * scale, y - 3.0f * scale,
                                     6.0f * scale, 6.0f * scale);
            }
        }
    }

    const auto drawButton = [&](const RECT& rect, BandControl control, bool play)
    {
        const bool hovered = view.hover == control;
        const float size = static_cast<float>(rect.right - rect.left);
        const RectF box(static_cast<float>(rect.left), static_cast<float>(rect.top), size, size);
        Color glyphColor(255, 255, 255, 255);

        switch (palette.button)
        {
        case 1: // Win9x 3D
        {
            DrawBevel(graphics, box, scale, hovered);
            glyphColor = Color(255, 0, 0, 0);
            break;
        }
        case 2: // glass
        {
            SolidBrush fill(Color(static_cast<BYTE>(hovered ? 84 : 46), 255, 255, 255));
            graphics.FillEllipse(&fill, box);
            Pen border(Color(170, 255, 255, 255), 1.0f * scale);
            graphics.DrawEllipse(&border, box);
            if (play)
            {
                SolidBrush accentFill(Color(210, accent.GetR(), accent.GetG(), accent.GetB()));
                const RectF inner(box.X + 2.0f * scale, box.Y + 2.0f * scale,
                                  box.Width - 4.0f * scale, box.Height - 4.0f * scale);
                graphics.FillEllipse(&accentFill, inner);
            }
            glyphColor = Color(255, 255, 255, 255);
            break;
        }
        case 3: // flat / UWP
        {
            if (play)
            {
                SolidBrush fill(hovered ? Mix(accent, Color(255, 255, 255, 255), 0.16f) : accent);
                graphics.FillEllipse(&fill, box);
                glyphColor = Color(255, 255, 255, 255);
            }
            else
            {
                if (hovered)
                {
                    SolidBrush fill(Color(34, 255, 255, 255));
                    graphics.FillEllipse(&fill, box);
                }
                glyphColor = hovered ? Color(255, 250, 250, 252)
                                     : Color(215, 205, 210, 222);
            }
            break;
        }
        case 4: // neon outline
        {
            SolidBrush fill(Color(static_cast<BYTE>(hovered ? 54 : 24), accent.GetR(),
                                  accent.GetG(), accent.GetB()));
            graphics.FillEllipse(&fill, box);
            Pen border(WithAlpha(accent, static_cast<BYTE>(hovered ? 255 : 150)),
                       1.0f * scale);
            graphics.DrawEllipse(&border, box);
            glyphColor = hovered ? Color(255, 255, 255, 255) : accent;
            break;
        }
        case 0:
        default: // midnight
        {
            if (play)
            {
                SolidBrush fill(hovered ? Mix(accent, Color(255, 255, 255, 255), 0.16f) : accent);
                graphics.FillEllipse(&fill, box);
                Pen ring(Color(static_cast<BYTE>(hovered ? 110 : 60), 255, 255, 255),
                         1.0f * scale);
                graphics.DrawEllipse(&ring, box);
            }
            else
            {
                if (hovered)
                {
                    SolidBrush fill(Color(34, 255, 255, 255));
                    graphics.FillEllipse(&fill, box);
                }
                glyphColor = hovered ? Color(255, 250, 250, 252)
                                     : Color(215, 205, 210, 222);
            }
            break;
        }
        }

        if (play)
        {
            DrawPlayPauseGlyph(graphics, box, view.isPlaying, glyphColor, scale);
        }
        else
        {
            DrawSkipGlyph(graphics, box, control == BandControl::Next, glyphColor, scale);
        }
    };

    if (layout.hasPrevious)
    {
        drawButton(layout.previous, BandControl::Previous, false);
    }
    if (layout.hasNext)
    {
        drawButton(layout.next, BandControl::Next, false);
    }
    if (layout.hasBadge)
    {
        drawButton(layout.badge, BandControl::PlayPause, true);
    }

    Graphics dest(hdc);
    dest.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    dest.SetPixelOffsetMode(PixelOffsetModeHalf);
    dest.SetSmoothingMode(SmoothingModeAntiAlias);
    dest.DrawImage(&offscreen,
                   RectF(0.0f, 0.0f, width, height),
                   0.0f, 0.0f,
                   static_cast<REAL>(offW),
                   static_cast<REAL>(offH),
                   UnitPixel);

    return layout;
}

FlyoutLayout DrawFlyoutView(Graphics& graphics, const RECT& rc, UINT dpi, const TrackView& view)
{
    FlyoutLayout layout;
    const float scale = (dpi == 0) ? 1.0f : static_cast<float>(dpi) / 96.0f;
    const float width = static_cast<float>(rc.right - rc.left);
    const float height = static_cast<float>(rc.bottom - rc.top);
    if (width < 40.0f || height < 40.0f)
    {
        return layout;
    }

    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    graphics.SetCompositingMode(CompositingModeSourceOver);
    graphics.Clear(Color(0, 0, 0, 0));

    const BandSettings fallbackSettings;
    const BandSettings& settings = view.settings ? *view.settings : fallbackSettings;
    Palette palette = PaletteFor(settings.theme);
    if (palette.useTaskbarBackground)
    {
        palette = PaletteFor(ThemeId::Midnight);
    }
    const Color accent = ResolveAccent(settings.theme, view.accent);
    const Color accentLight = Mix(accent, Color(255, 255, 255, 255), 0.24f);
    const Color accentDark = Mix(accent, Color(0, 0, 0), 0.42f);

    const float margin = 10.0f * scale;
    const RectF card(margin, margin, width - margin * 2.0f, height - margin * 2.0f);
    if (card.Width < 20.0f || card.Height < 20.0f)
    {
        return layout;
    }

    const auto marqueeOffset = [&](float overflow) -> float
    {
        if (view.scrollMode == ScrollMode::Off || overflow <= 0.5f)
        {
            return 0.0f;
        }

        constexpr ULONGLONG kLeadPauseMs = 1200;
        constexpr ULONGLONG kEndPauseMs = 1200;
        const float speed = 36.0f * scale; // px per sec
        if (view.scrollElapsedMs <= kLeadPauseMs)
        {
            return 0.0f;
        }
        const double scrollMs = static_cast<double>(overflow) / speed * 1000.0;
        const double cycleMs = scrollMs + static_cast<double>(kEndPauseMs);
        const ULONGLONG active = view.scrollElapsedMs - kLeadPauseMs;
        const double t = static_cast<double>(active % static_cast<ULONGLONG>(cycleMs));
        const float progress = static_cast<float>(std::min(t / scrollMs, 1.0));
        return overflow * progress;
    };

    const auto infiniteOffset = [&](float cycle) -> float
    {
        constexpr ULONGLONG kLeadPauseMs = 900;
        if (view.scrollElapsedMs <= kLeadPauseMs)
        {
            return 0.0f;
        }
        const float speed = 36.0f * scale;
        const double activeMs = static_cast<double>(view.scrollElapsedMs - kLeadPauseMs);
        const double travelled = activeMs / 1000.0 * static_cast<double>(speed);
        return static_cast<float>(std::fmod(travelled, static_cast<double>(cycle)));
    };

    const float radius = std::max(10.0f * scale, palette.radius * scale * 1.5f);
    GraphicsPath cardPath;
    AddRoundedRect(cardPath, card, radius);

    for (int i = 3; i >= 1; --i)
    {
        Pen shadow(Color(static_cast<BYTE>(24 + (3 - i) * 24), 0, 0, 0),
            static_cast<float>(i) * 2.2f * scale);
        graphics.DrawPath(&shadow, &cardPath);
    }

    if (palette.bevel)
    {
        DrawBevel(graphics, card, scale, false);
    }
    else
    {
        LinearGradientBrush background(card, palette.cardTop, palette.cardBottom,
            LinearGradientModeVertical);
        graphics.FillPath(&background, &cardPath);

        if (palette.glossy)
        {
            graphics.SetClip(&cardPath);
            const RectF glossRect(card.X, card.Y, card.Width, card.Height * 0.48f);
            LinearGradientBrush gloss(glossRect, Color(120, 255, 255, 255),
                Color(0, 255, 255, 255), LinearGradientModeVertical);
            graphics.FillRectangle(&gloss, glossRect);
            graphics.ResetClip();
        }

        if (palette.glow)
        {
            for (int i = 3; i >= 1; --i)
            {
                const BYTE alpha = static_cast<BYTE>(30 + (3 - i) * 50);
                Pen glow(WithAlpha(accent, alpha), static_cast<float>(i) * 2.0f * scale);
                graphics.DrawPath(&glow, &cardPath);
            }
        }
        else if (palette.border.GetA() > 0)
        {
            Pen border(palette.border, 1.0f * scale);
            graphics.DrawPath(&border, &cardPath);
        }
    }

    Color titleColor = palette.title;
    Color subtitleColor = palette.subtitle;
    const bool lightCard = !palette.bevel && Luminance(palette.cardTop) > 0.58f;
    if (lightCard)
    {
        titleColor = Color(255, 24, 30, 42);
        subtitleColor = Color(255, 66, 78, 96);
    }
    const Color sourceColor = WithAlpha(subtitleColor, 220);
    const Color activeAccent = lightCard ? Mix(accent, Color(0, 0, 0), 0.35f) : accent;

    const float padX = 18.0f * scale;
    const float contentLeft = card.X + padX;
    const float contentRight = card.X + card.Width - padX;
    const float contentWidth = contentRight - contentLeft;
    const float centerX = card.X + card.Width * 0.5f;

    ResolvedFont titleSpec = ResolveFont(settings.titleFont, palette.titleFamily,
        palette.titleBold, 20.0f * scale, titleColor, scale);
    ResolvedFont subtitleSpec = ResolveFont(settings.artistFont, palette.subtitleFamily,
        false, 14.0f * scale, subtitleColor, scale);

    const float maxTextHeight = 54.0f * scale;
    float textHeight = titleSpec.size +
        (view.subtitle.empty() ? 0.0f : subtitleSpec.size);
    if (textHeight > maxTextHeight && textHeight > 0.0f)
    {
        const float fit = maxTextHeight / textHeight;
        titleSpec.size *= fit;
        subtitleSpec.size *= fit;
    }

    FontFamily titleFamily(titleSpec.family);
    FontFamily subtitleFamily(subtitleSpec.family);
    FontFamily uiFamily(L"Segoe UI");
    const FontFamily* titleFamilyPtr = titleFamily.IsAvailable() ? &titleFamily : &uiFamily;
    const FontFamily* subtitleFamilyPtr =
        subtitleFamily.IsAvailable() ? &subtitleFamily : &uiFamily;

    INT titleStyle = FontStyleRegular;
    if (titleSpec.bold)
    {
        titleStyle |= FontStyleBold;
    }
    if (titleSpec.italic)
    {
        titleStyle |= FontStyleItalic;
    }

    INT subtitleStyle = FontStyleRegular;
    if (subtitleSpec.bold)
    {
        subtitleStyle |= FontStyleBold;
    }
    if (subtitleSpec.italic)
    {
        subtitleStyle |= FontStyleItalic;
    }

    Font titleFont(titleFamilyPtr, titleSpec.size, titleStyle, UnitPixel);
    Font subtitleFont(subtitleFamilyPtr, subtitleSpec.size, subtitleStyle, UnitPixel);
    Font sourceFont(subtitleFamilyPtr, 11.0f * scale, FontStyleRegular, UnitPixel);
    Font timeFont(subtitleFamilyPtr, 10.5f * scale, FontStyleRegular, UnitPixel);

    StringFormat centeredFormat;
    centeredFormat.SetAlignment(StringAlignmentCenter);
    centeredFormat.SetLineAlignment(StringAlignmentCenter);
    centeredFormat.SetTrimming(StringTrimmingEllipsisCharacter);
    centeredFormat.SetFormatFlags(StringFormatFlagsNoWrap);

    StringFormat leftFormat;
    leftFormat.SetAlignment(StringAlignmentNear);
    leftFormat.SetLineAlignment(StringAlignmentCenter);
    leftFormat.SetTrimming(StringTrimmingEllipsisCharacter);
    leftFormat.SetFormatFlags(StringFormatFlagsNoWrap);

    StringFormat rightFormat;
    rightFormat.SetAlignment(StringAlignmentFar);
    rightFormat.SetLineAlignment(StringAlignmentCenter);
    rightFormat.SetTrimming(StringTrimmingEllipsisCharacter);
    rightFormat.SetFormatFlags(StringFormatFlagsNoWrap);

    float y = card.Y + 12.0f * scale;

    std::wstring source = view.hasSession ? view.sourceName : L"";
    const wchar_t* typeText = PlaybackTypeText(view.playbackType);
    if (typeText && *typeText != L'\0')
    {
        if (!source.empty())
        {
            source += L"  \u00B7  ";
        }
        source += typeText;
    }
    if (!source.empty())
    {
        const RectF sourceRect(contentLeft, y, contentWidth, 16.0f * scale);
        SolidBrush sourceBrush(sourceColor);
        graphics.DrawString(source.c_str(), -1, &sourceFont, sourceRect, &centeredFormat,
            &sourceBrush);
    }
    y += 20.0f * scale;

    const float artSize = std::min(208.0f * scale,
        std::max(40.0f, contentWidth - 24.0f * scale));
    const RectF artRect(centerX - artSize * 0.5f, y, artSize, artSize);
    GraphicsPath artPath;
    AddRoundedRect(artPath, artRect, artSize * 0.07f);

    if (view.art && view.art->GetLastStatus() == Ok)
    {
        graphics.SetClip(&artPath);
        graphics.DrawImage(view.art, artRect);
        graphics.ResetClip();
    }
    else
    {
        LinearGradientBrush placeholder(artRect, accentLight, accentDark, 60.0f);
        graphics.FillPath(&placeholder, &artPath);
        FontFamily symbolFamily(L"Segoe UI Symbol");
        const FontFamily* family = symbolFamily.IsAvailable() ? &symbolFamily : &uiFamily;
        Font noteFont(family, artSize * 0.42f, FontStyleRegular, UnitPixel);
        SolidBrush noteBrush(Color(225, 255, 255, 255));
        graphics.DrawString(L"\u266A", -1, &noteFont, artRect, &centeredFormat, &noteBrush);
    }

    if (palette.bevel)
    {
        Pen black(Color(255, 0, 0, 0), 1.0f * scale);
        graphics.DrawPath(&black, &artPath);
    }
    else
    {
        Pen artBorder(Color(44, 255, 255, 255), 1.0f * scale);
        graphics.DrawPath(&artBorder, &artPath);
    }
    
    y += artSize + 12.0f * scale;
    
    const RectF titleRect(contentLeft, y, contentWidth, titleSpec.size + 2.0f * scale);
    const float scrollGap = 48.0f * scale;
    float titleOffset = 0.0f;
    float titleCycle = 0.0f;

    const std::wstring title = view.hasSession ? view.title : view.emptyText;
    RectF titleBounds(0.0f, 0.0f, 0.0f, 0.0f);
    graphics.MeasureString(title.c_str(), -1, &titleFont, PointF(0.0f, 0.0f),
            &centeredFormat, &titleBounds);
    const float titleOverflow = std::max(0.0f, titleBounds.Width - titleRect.Width);
    if (view.scrollMode != ScrollMode::Off && titleOverflow > 0.5f)
    {
        layout.scrollActive = true;
    }

    if (view.scrollMode == ScrollMode::Marquee)
    {
        titleOffset = marqueeOffset(titleOverflow);
    }
    else if (view.scrollMode == ScrollMode::Infinite && titleOverflow > 0.5f)
    {
        titleCycle = titleBounds.Width + scrollGap;
        titleOffset = infiniteOffset(titleCycle);
    }
    const bool titleWrap = view.scrollMode == ScrollMode::Infinite && titleOffset > 0.0f;
    const bool titleClip = titleOverflow > 0.5f;
    const float titleDrawWidth = titleOffset > 0.0f
        ? titleBounds.Width + 2.0f * scale
        : titleRect.Width;
    if (titleClip)
    {
        graphics.SetClip(titleRect);
    }

    {
        SolidBrush titleBrush(view.hasSession ? titleSpec.color : subtitleSpec.color);
        const RectF drawRext(titleRect.X - titleOffset, y, titleDrawWidth, titleSpec.size + 2.0f * scale);
        graphics.DrawString(title.c_str(), -1, &titleFont, drawRext, &centeredFormat,
            &titleBrush);
    }

    if (titleWrap)
    {
        SolidBrush titleBrush(view.hasSession ? titleSpec.color : subtitleSpec.color);
        const RectF drawRext(titleRect.X - titleOffset + titleCycle, y, titleDrawWidth, titleSpec.size + 2.0f * scale);
        graphics.DrawString(title.c_str(), -1, &titleFont, drawRext, &centeredFormat,
            &titleBrush);
    }

    if (titleClip)
    {
        graphics.ResetClip();
    }

    y += titleSpec.size + 4.0f * scale;

    if (!view.subtitle.empty())
    {
        const RectF subtitleRect(contentLeft, y, contentWidth,
            subtitleSpec.size + 2.0f * scale);

        RectF subtitleBounds(0.0f, 0.0f, 0.0f, 0.0f);
        graphics.MeasureString(view.subtitle.c_str(), -1, &subtitleFont,
            PointF(0.0f, 0.0f), &centeredFormat, &subtitleBounds);
        const float subtitleOverflow =
            std::max(0.0f, subtitleBounds.Width - subtitleRect.Width);
        if (view.scrollMode != ScrollMode::Off && subtitleOverflow > 0.5f)
        {
            layout.scrollActive = true;
        }

        float subtitleOffset = 0.0f;
        float subtitleCycle = 0.0f;
        if (view.scrollMode == ScrollMode::Marquee)
        {
            subtitleOffset = marqueeOffset(subtitleOverflow);
        }
        else if (view.scrollMode == ScrollMode::Infinite && subtitleOverflow > 0.5f)
        {
            subtitleCycle = subtitleBounds.Width + scrollGap;
            subtitleOffset = infiniteOffset(subtitleCycle);
        }

        const bool subtitleWrap =
            view.scrollMode == ScrollMode::Infinite && subtitleOffset > 0.0f;
        const bool subtitleClip = subtitleOverflow > 0.5f;
        const float subtitleDrawWidth = subtitleOffset > 0.0f
            ? subtitleBounds.Width + 2.0f * scale
            : subtitleRect.Width;

        if (subtitleClip)
        {
            graphics.SetClip(subtitleRect);
        }

        SolidBrush subtitleBrush(subtitleSpec.color);
        const RectF drawRect(subtitleRect.X - subtitleOffset, y, subtitleDrawWidth,
            subtitleSpec.size + 2.0f * scale);
        graphics.DrawString(view.subtitle.c_str(), -1, &subtitleFont, drawRect,
            &centeredFormat, &subtitleBrush);
        if (subtitleWrap)
        {
            const RectF wrapRect(subtitleRect.X - subtitleOffset + subtitleCycle, y,
                subtitleDrawWidth, subtitleSpec.size + 2.0f * scale);
            graphics.DrawString(view.subtitle.c_str(), -1, &subtitleFont, wrapRect,
                &centeredFormat, &subtitleBrush);
        }

        if (subtitleClip)
        {
            graphics.ResetClip();
        }

        y += subtitleSpec.size + 4.0f * scale;
    }

    const bool hasProgress = view.hasSession && view.durationMs > 0;
    if (hasProgress)
    {
        const float fraction = std::clamp(
            view.seeking ? view.seekFraction
                         : static_cast<float>(static_cast<double>(view.positionMs) /
                                              static_cast<double>(view.durationMs)),
            0.0f, 1.0f);

        const float progressY = y + 12.0f * scale;
        const float trackLeft = contentLeft + 2.0f * scale;
        const float trackRight = contentRight - 2.0f * scale;
        const float thickness = 4.0f * scale;

        layout.progress = RECT{ static_cast<LONG>(std::lround(trackLeft)),
            static_cast<LONG>(std::lround(progressY - 8.0f * scale)),
            static_cast<LONG>(std::lround(trackRight)),
            static_cast<LONG>(std::lround(progressY + 8.0f * scale)) };
        layout.hasProgress = true;

        const RectF trackRect(trackLeft, progressY - thickness * 0.5f,
            trackRight - trackLeft, thickness);
        GraphicsPath trackPath;
        AddRoundedRect(trackPath, trackRect, thickness * 0.5f);
        SolidBrush trackBrush(Color(palette.progress == 2 ? 90 : 52, 255, 255, 255));
        graphics.FillPath(&trackBrush, &trackPath);

        if (fraction > 0.0f)
        {
            const float fillWidth = std::max(thickness, trackRect.Width * fraction);
            const RectF fillRect(trackRect.X, trackRect.Y, fillWidth, trackRect.Height);
            GraphicsPath fillPath;
            AddRoundedRect(fillPath, fillRect, thickness * 0.5f);
            SolidBrush fillBrush(accent);
            graphics.FillPath(&fillBrush, &fillPath);
        }

        if (view.hover == BandControl::Progress || view.seeking)
        {
            const float thumbX = trackLeft + (trackRight - trackLeft) * fraction;
            const float thumbSize = 10.0f * scale;
            SolidBrush thumb(accent);
            graphics.FillEllipse(&thumb, thumbX - thumbSize * 0.5f,
                progressY - thumbSize * 0.5f, thumbSize, thumbSize);
            Pen ring(Color(230, 255, 255, 255), 1.0f * scale);
            graphics.DrawEllipse(&ring, thumbX - thumbSize * 0.5f,
                progressY - thumbSize * 0.5f, thumbSize, thumbSize);
        }

        const float timeY = progressY + 8.0f * scale;
        const RectF timeRect(contentLeft + 2.0f * scale, timeY,
            contentWidth - 4.0f * scale, 14.0f * scale);
        SolidBrush timeBrush(WithAlpha(subtitleColor, 235));
        const long long shownPosition = view.seeking
            ? static_cast<long long>(static_cast<double>(view.durationMs) * fraction)
            : view.positionMs;
        const std::wstring elapsed = FormatTime(shownPosition);
        const std::wstring total = FormatTime(view.durationMs);
        graphics.DrawString(elapsed.c_str(), -1, &timeFont, timeRect, &leftFormat,
            &timeBrush);
        graphics.DrawString(total.c_str(), -1, &timeFont, timeRect, &rightFormat,
            &timeBrush);
        y = timeY + 20.0f * scale;
    }
    else
    {
        y += 8.0f * scale;
    }

    const float smallSize = 34.0f * scale;
    const float playSize = 56.0f * scale;
    const float gap = 14.0f * scale;
    const float controlsWidth = smallSize * 4.0f + playSize + gap * 4.0f;
    float x = centerX - controlsWidth * 0.5f;
    const float controlsCenterY = std::min(y + 28.0f * scale,
        card.Y + card.Height - 58.0f * scale);

    x += smallSize + gap;
    const RectF previousRect(x, controlsCenterY - smallSize * 0.5f, smallSize, smallSize);
    x += smallSize + gap;
    const RectF playRect(x, controlsCenterY - playSize * 0.5f, playSize, playSize);
    x += playSize + gap;
    const RectF nextRect(x, controlsCenterY - smallSize * 0.5f, smallSize, smallSize);
    x += smallSize + gap;

    layout.previous = ToRect(previousRect);
    layout.hasPrevious = true;
    layout.playPause = ToRect(playRect);
    layout.hasPlayPause = true;
    layout.next = ToRect(nextRect);
    layout.hasNext = true;

    Color previousGlyph = DrawButtonSurface(graphics, previousRect, palette, accent,
        view.hover == BandControl::Previous, false, lightCard, scale);
    DrawSkipGlyph(graphics, previousRect, false, previousGlyph, scale);

    Color playGlyph = DrawButtonSurface(graphics, playRect, palette, accent,
        view.hover == BandControl::PlayPause, true, lightCard, scale);
    DrawPlayPauseGlyph(graphics, playRect, view.isPlaying, playGlyph, scale);

    Color nextGlyph = DrawButtonSurface(graphics, nextRect, palette, accent,
        view.hover == BandControl::Next, false, lightCard, scale);
    DrawSkipGlyph(graphics, nextRect, true, nextGlyph, scale);

    if (view.hasVolume)
    {
        const float volumeY = card.Y + card.Height - 24.0f * scale;
        const float iconSize = 22.0f * scale;
        const RectF iconRect(contentLeft, volumeY - iconSize * 0.5f, iconSize, iconSize);
        layout.mute = ToRect(iconRect);
        layout.hasMute = true;

        const Color iconColor = view.hover == BandControl::Mute ? accent : subtitleColor;
        DrawVolumeGlyph(graphics, iconRect, iconColor, view.volume, view.muted, scale);

        const float trackLeft = contentLeft + 30.0f * scale;
        const float trackRight = contentRight;
        const float thickness = 4.0f * scale;
        layout.volume = RECT{ static_cast<LONG>(std::lround(trackLeft)),
            static_cast<LONG>(std::lround(volumeY - 9.0f * scale)),
            static_cast<LONG>(std::lround(trackRight)),
            static_cast<LONG>(std::lround(volumeY + 9.0f * scale)) };
        layout.hasVolume = true;

        const RectF trackRect(trackLeft, volumeY - thickness * 0.5f,
            trackRight - trackLeft, thickness);
        GraphicsPath trackPath;
        AddRoundedRect(trackPath, trackRect, thickness * 0.5f);
        SolidBrush trackBrush(Color(52, 255, 255, 255));
        graphics.FillPath(&trackBrush, &trackPath);

        const float volume = std::clamp(view.volume, 0.0f, 1.0f);
        if (volume > 0.0f)
        {
            const float fillWidth = std::max(thickness, trackRect.Width * volume);
            const RectF fillRect(trackRect.X, trackRect.Y, fillWidth, trackRect.Height);
            GraphicsPath fillPath;
            AddRoundedRect(fillPath, fillRect, thickness * 0.5f);
            SolidBrush fillBrush(accent);
            graphics.FillPath(&fillBrush, &fillPath);
        }

        if (view.hover == BandControl::Volume)
        {
            const float thumbX = trackLeft + (trackRight - trackLeft) * volume;
            const float thumbSize = 9.0f * scale;
            SolidBrush thumb(accent);
            graphics.FillEllipse(&thumb, thumbX - thumbSize * 0.5f,
                volumeY - thumbSize * 0.5f, thumbSize, thumbSize);
        }
    }

    return layout;
}
