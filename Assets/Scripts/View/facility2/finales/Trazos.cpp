#include "Trazos.h"

#include "../../../Services/SafeArea.h"

#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>

using namespace strace;

namespace anomaly::trazos
{

UiColor Fade(const UiColor& color, float alpha)
{
    return UiColor{color.r, color.g, color.b, color.a * std::clamp(alpha, 0.0f, 1.0f)};
}

UiColor Mix(const UiColor& from, const UiColor& to, float amount)
{
    const float t = std::clamp(amount, 0.0f, 1.0f);
    UiColor color;
    color.r = from.r + (to.r - from.r) * t;
    color.g = from.g + (to.g - from.g) * t;
    color.b = from.b + (to.b - from.b) * t;
    color.a = from.a + (to.a - from.a) * t;
    return color;
}

void Arc(UiDrawList& ui, float x, float y, float radius, float from, float to, const UiColor& color, float thickness)
{
    const float sweep = to - from;
    const int steps = std::max(2, static_cast<int>(std::fabs(sweep) * radius * 0.35f));
    float lastX = x + std::cos(from) * radius;
    float lastY = y + std::sin(from) * radius;

    for (int i = 1; i <= steps; ++i)
    {
        const float angle = from + sweep * static_cast<float>(i) / static_cast<float>(steps);
        const float nextX = x + std::cos(angle) * radius;
        const float nextY = y + std::sin(angle) * radius;
        ui.AddLine(lastX, lastY, nextX, nextY, color, thickness);
        lastX = nextX;
        lastY = nextY;
    }
}

void Dots(UiDrawList& ui, float x, float y, float radius, int count, float lit, const UiColor& on, const UiColor& off)
{
    for (int i = 0; i < count; ++i)
    {
        const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(count) - 1.5707963f;
        const float px = std::floor(x + std::cos(angle) * radius);
        const float py = std::floor(y + std::sin(angle) * radius);
        ui.AddRect(UiRect{px, py, 1.0f, 1.0f}, static_cast<float>(i) < lit * static_cast<float>(count) ? on : off);
    }
}

void Bracket(UiDrawList& ui, float x, float y, float half, float arm, const UiColor& color)
{
    const float left = std::floor(x - half);
    const float top = std::floor(y - half);
    const float right = std::floor(x + half);
    const float bottom = std::floor(y + half);
    ui.AddRect(UiRect{left, top, arm, 1.0f}, color);
    ui.AddRect(UiRect{left, top, 1.0f, arm}, color);
    ui.AddRect(UiRect{right - arm + 1.0f, top, arm, 1.0f}, color);
    ui.AddRect(UiRect{right, top, 1.0f, arm}, color);
    ui.AddRect(UiRect{left, bottom, arm, 1.0f}, color);
    ui.AddRect(UiRect{left, bottom - arm + 1.0f, 1.0f, arm}, color);
    ui.AddRect(UiRect{right - arm + 1.0f, bottom, arm, 1.0f}, color);
    ui.AddRect(UiRect{right, bottom - arm + 1.0f, 1.0f, arm}, color);
}

void Leader(UiDrawList& ui, float x, float y, float toX, float toY, const UiColor& color)
{
    const float bendX = toX > x ? toX - 10.0f : toX + 10.0f;
    ui.AddLine(x, y, bendX, toY, color, 1.0f);
    ui.AddLine(bendX, toY, toX, toY, color, 1.0f);
}

void Text(UiDrawList& ui, float x, float y, const std::string& text, const UiColor& color, int scale)
{
    const UiColor shadow{0.0f, 0.0f, 0.0f, 0.75f * color.a};
    ui.AddText(std::floor(x) + 1.0f, std::floor(y) + 1.0f, text, shadow, scale);
    ui.AddText(std::floor(x), std::floor(y), text, color, scale);
}

void TextCenter(UiDrawList& ui, float x, float y, const std::string& text, const UiColor& color, int scale)
{
    Text(ui, x - static_cast<float>(MeasureTextWidth(text, scale)) * 0.5f, y, text, color, scale);
}

void TextRight(UiDrawList& ui, float right, float y, const std::string& text, const UiColor& color, int scale)
{
    Text(ui, right - static_cast<float>(MeasureTextWidth(text, scale)), y, text, color, scale);
}

std::string Typed(const std::string& text, float seconds, float lettersPerSecond)
{
    const int letters = std::clamp(static_cast<int>(seconds * lettersPerSecond), 0, static_cast<int>(text.size()));
    return text.substr(0, static_cast<size_t>(letters));
}

std::string Scrambled(const std::string& text, float amount, float time)
{
    static const std::string signs = "#%/-+=<>01";
    std::string result = text;

    for (size_t i = 0; i < result.size(); ++i)
    {
        if (result[i] == ' ')
        {
            continue;
        }

        const float noise = std::sin(static_cast<float>(i) * 12.9f + std::floor(time * 14.0f) * 4.7f) * 43758.5f;
        const float chance = noise - std::floor(noise);

        if (chance < amount)
        {
            result[i] = signs[static_cast<size_t>(chance * 997.0f) % signs.size()];
        }
    }

    return result;
}

void Wave(UiDrawList& ui, float x, float y, float width, float height, float phase, float turns, const UiColor& color)
{
    float lastY = y;

    for (int i = 0; i <= static_cast<int>(width); i += 2)
    {
        const float along = static_cast<float>(i) / width;
        const float edge = std::sin(along * 3.1415927f);
        const float nextY = y + std::sin(along * turns * 6.2831853f + phase) * height * edge;

        if (i > 0)
        {
            ui.AddLine(x + static_cast<float>(i) - 2.0f, lastY, x + static_cast<float>(i), nextY, color, 1.0f);
        }

        lastY = nextY;
    }
}

void Shade(UiDrawList& ui, float x, float y, float width, float height, float strength)
{
    constexpr int kSteps = 6;

    for (int i = 0; i < kSteps; ++i)
    {
        const float inset = static_cast<float>(i) / static_cast<float>(kSteps);
        const float wide = width * (1.0f - 0.45f * inset);
        const float tall = height * (1.0f - 0.45f * inset);
        const UiRect band{std::floor(x - wide * 0.5f), std::floor(y - tall * 0.5f), std::floor(wide), std::floor(tall)};
        ui.AddRect(band, UiColor{0.0f, 0.0f, 0.0f, strength / static_cast<float>(kSteps)});
    }
}

void Mist(UiDrawList& ui, float depth, float time, float strength)
{
    constexpr float kColumn = 3.0f;
    constexpr int kLayers = 5;
    const float width = UiService::Width();
    const float top = SafeArea::Get().top;

    for (float x = 0.0f; x < width; x += kColumn)
    {
        const float roll = 0.55f * std::sin(x * 0.021f + time * 0.42f) + 0.30f * std::sin(x * 0.057f - time * 0.71f) + 0.15f * std::sin(x * 0.131f + time * 1.3f);

        for (int layer = 0; layer < kLayers; ++layer)
        {
            const float part = 1.0f - 0.17f * static_cast<float>(layer);
            const float sway = 7.0f * std::sin(x * 0.034f + time * (0.3f + 0.12f * static_cast<float>(layer)) + static_cast<float>(layer) * 1.9f);
            const float tall = std::floor(depth * part + 0.16f * depth * roll + sway);

            if (tall > 0.0f)
            {
                ui.AddRect(UiRect{x, 0.0f, kColumn, top + tall}, UiColor{0.70f, 0.84f, 0.96f, strength * 0.15f});
            }
        }
    }
}

void Vignette(UiDrawList& ui, float strength)
{
    if (strength <= 0.01f)
    {
        return;
    }

    const float width = UiService::Width();
    const float height = UiService::Height();
    constexpr int kSteps = 16;

    for (int i = 0; i < kSteps; ++i)
    {
        const float along = static_cast<float>(i) / static_cast<float>(kSteps);
        const float alpha = std::clamp(strength * 1.3f - along, 0.0f, 1.0f);

        if (alpha <= 0.0f)
        {
            break;
        }

        const float stepX = width * 0.34f / static_cast<float>(kSteps);
        const float stepY = height * 0.38f / static_cast<float>(kSteps);
        const float left = stepX * static_cast<float>(i);
        const float top = stepY * static_cast<float>(i);
        const float right = width - left;
        const float bottom = height - top;
        const UiColor dark{0.0f, 0.0f, 0.0f, alpha};
        ui.AddRect(UiRect{left, top, stepX, bottom - top}, dark);
        ui.AddRect(UiRect{right - stepX, top, stepX, bottom - top}, dark);
        ui.AddRect(UiRect{left + stepX, top, right - left - 2.0f * stepX, stepY}, dark);
        ui.AddRect(UiRect{left + stepX, bottom - stepY, right - left - 2.0f * stepX, stepY}, dark);
    }
}

void Bars(UiDrawList& ui, float amount, float top, float bottom)
{
    const SafeArea area = SafeArea::Get();
    const float width = UiService::Width();
    const float height = UiService::Height();
    const float open = std::clamp(amount, 0.0f, 1.0f);

    if (open <= 0.0f)
    {
        return;
    }

    ui.AddRect(UiRect{0.0f, 0.0f, width, area.top + top * open}, UiColor{0.0f, 0.0f, 0.0f, 1.0f});
    ui.AddRect(UiRect{0.0f, area.bottom - bottom * open, width, height - area.bottom + bottom * open}, UiColor{0.0f, 0.0f, 0.0f, 1.0f});
}

}
