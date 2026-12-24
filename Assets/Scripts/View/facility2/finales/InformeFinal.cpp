#include "Finales.h"
#include "Lente.h"
#include "LibroDeFinales.h"
#include "PiezasDeEscena.h"
#include "Trazos.h"

#include "../../../Services/GameFlow.h"
#include "../../../Services/SafeArea.h"
#include "../../../Services/Sfx.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Audio/AudioSources.h"
#include "Engine/Input/InputService.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptFields.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace
{

constexpr float kTurn = 6.2831853f;

}

class InformeFinal : public IScript
{
public:
    TextField company{this, "company", "SOLAXIS INCIDENT RECORD"};
    TextField backText{this, "backText", "BACK TO THE REACTOR"};
    TextField menuText{this, "menuText", "LEAVE"};
    FloatField fadeSeconds{this, "fadeSeconds", 2.2f};
    FloatField lettersPerSecond{this, "lettersPerSecond", 30.0f};
    FloatField lineSeconds{this, "lineSeconds", 1.15f};
    FloatField leaveSeconds{this, "leaveSeconds", 0.9f};

    void OnStart() override
    {
        InputService::Actions().BindMouseButton("report_click", MouseButton::Left);
        m_music = escena::Child(gameObject, "Musica de cierre");
    }

    void OnUpdate(float deltaSeconds) override
    {
        if (!finales::Reporting())
        {
            return;
        }

        m_time += deltaSeconds;
        m_step = deltaSeconds;

        if (m_leaving > 0.0f)
        {
            Leave(deltaSeconds);
            return;
        }

        const float fade = std::max(0.1f, fadeSeconds.Get());

        if (m_time < fade)
        {
            Cover(m_time / fade);
            return;
        }

        if (!m_open)
        {
            Open();
        }

        Cover(1.0f);
        Paint(m_time - fade);
    }

private:
    struct Button
    {
        float line = 0.0f;
        bool over = false;
    };

    void Cover(float amount)
    {
        UiDrawList& ui = UiService::Frame();
        ui.AddRect(UiRect{0.0f, 0.0f, UiService::Width(), UiService::Height()}, UiColor{0.0f, 0.0f, 0.0f, amount});
    }

    void Open()
    {
        m_open = true;
        AudioService::StopTrack();
        finales::SetMachineLight(0.0f);
        lente::Look flat;
        lente::Go(flat, 0.5f);

        if (m_music)
        {
            AudioSources::Play(*m_music);
        }
    }

    std::vector<std::string> Lines() const
    {
        std::vector<std::string> lines;
        lines.push_back(company.Get());

        for (const std::string& line : finales::Report())
        {
            lines.push_back(line);
        }

        return lines;
    }

    void Paint(float time)
    {
        UiDrawList& ui = UiService::Frame();
        const SafeArea area = SafeArea::Get();
        const FinalInfo* info = LibroDeFinales::Find(finales::ReportedEnding());
        const std::vector<std::string> lines = Lines();
        const float typed = lineSeconds * static_cast<float>(lines.size());
        const float reveal = std::clamp((time - typed) / 1.2f, 0.0f, 1.0f);
        const float left = area.left + 150.0f;
        float y = (area.top + area.bottom) * 0.5f - 48.0f;
        Orbit(ui, area.left + 78.0f, (area.top + area.bottom) * 0.5f - 6.0f, time, reveal);

        for (size_t i = 0; i < lines.size(); ++i)
        {
            const float since = time - lineSeconds * static_cast<float>(i);

            if (since < 0.0f)
            {
                break;
            }

            const std::string text = trazos::Typed(lines[i], since, lettersPerSecond);
            const UiColor color = i == 0 ? trazos::kIce : trazos::kBone;
            const float dim = reveal > 0.0f ? 1.0f - 0.45f * reveal : 1.0f;
            trazos::Text(ui, left, y, text, trazos::Fade(color, dim));

            if (text.size() < lines[i].size())
            {
                const float end = left + static_cast<float>(MeasureTextWidth(text)) + 2.0f;
                ui.AddRect(UiRect{end, y, 4.0f, 7.0f}, trazos::kIce);
                Tick(static_cast<int>(text.size()));
            }

            y += i == 0 ? 15.0f : 11.0f;
        }

        if (reveal <= 0.0f || !info)
        {
            return;
        }

        y += 8.0f;
        const float slide = (1.0f - reveal) * (1.0f - reveal) * 14.0f;
        const std::string title = trazos::Scrambled(info->title, 1.0f - reveal, time);
        trazos::Text(ui, left + slide, y, title, trazos::Fade(trazos::kBone, reveal), 3);
        trazos::Text(ui, left, y + 26.0f, info->music, trazos::Fade(trazos::kGold, reveal * 0.9f));
        PaintCount(ui, left, y + 40.0f, reveal);

        if (reveal >= 1.0f)
        {
            PaintChoices(ui, left, area.bottom - 42.0f, time - typed - 1.2f);
        }
    }

    void Tick(int letters)
    {
        if (letters == m_letters || letters % 2 != 0)
        {
            return;
        }

        m_letters = letters;
        Sfx::Play("crt_type", -18.0f, Sfx::Rand(1.15f, 1.35f));
    }

    void Orbit(UiDrawList& ui, float x, float y, float time, float reveal)
    {
        const float grow = std::min(1.0f, time * 0.8f);
        const float turn = time * 0.6f;
        trazos::Arc(ui, x, y, 42.0f, -1.5707963f, -1.5707963f + kTurn * grow, trazos::Fade(trazos::kIce, 0.55f));
        trazos::Dots(ui, x, y, 50.0f, 24, grow, trazos::Fade(trazos::kIce, 0.35f), trazos::Fade(trazos::kAsh, 0.15f));

        for (int side = 0; side < 2; ++side)
        {
            const float direction = side == 0 ? 1.0f : -1.0f;
            const float angle = direction * turn * 2.0f + 3.1415927f * static_cast<float>(side);
            const UiColor color = side == 0 ? trazos::kGold : trazos::kEmber;

            for (int i = 0; i < 10; ++i)
            {
                const float back = angle - direction * 0.07f * static_cast<float>(i);
                const float alpha = (1.0f - static_cast<float>(i) / 10.0f) * grow * (1.0f - 0.7f * reveal);
                const float px = std::floor(x + std::cos(back) * 42.0f);
                const float py = std::floor(y + std::sin(back) * 42.0f);
                ui.AddRect(UiRect{px, py, 2.0f, 2.0f}, trazos::Fade(color, alpha));
            }
        }

        if (reveal > 0.0f)
        {
            const float ring = 42.0f * (1.0f - reveal) + 3.0f;
            trazos::Arc(ui, x, y, ring, 0.0f, kTurn, trazos::Fade(trazos::kBone, reveal));
            const float glow = 0.6f + 0.4f * std::sin(time * 3.0f);
            ui.AddRect(UiRect{std::floor(x) - 1.0f, std::floor(y) - 1.0f, 3.0f, 3.0f}, trazos::Fade(trazos::kGold, reveal * glow));
        }
    }

    void PaintCount(UiDrawList& ui, float x, float y, float reveal)
    {
        const auto& all = LibroDeFinales::All();

        for (int i = 0; i < LibroDeFinales::kCount; ++i)
        {
            const bool seen = LibroDeFinales::Get().IsUnlocked(all[i].id);
            const bool now = finales::ReportedEnding() == all[i].id;
            const UiColor color = now ? trazos::kGold : (seen ? trazos::kIce : trazos::Fade(trazos::kAsh, 0.4f));
            const float height = now ? 8.0f : (seen ? 6.0f : 3.0f);
            ui.AddRect(UiRect{x + 7.0f * static_cast<float>(i), y + 8.0f - height, 3.0f, height}, trazos::Fade(color, reveal));
        }
    }

    void PaintChoices(UiDrawList& ui, float x, float y, float since)
    {
        if (Choice(ui, x, y, backText.Get(), since, m_back))
        {
            m_toReactor = true;
            m_leaving = leaveSeconds;
        }

        if (Choice(ui, x, y + 15.0f, menuText.Get(), since - 0.15f, m_menu))
        {
            m_toReactor = false;
            m_leaving = leaveSeconds;
        }
    }

    bool Choice(UiDrawList& ui, float x, float y, const std::string& text, float since, Button& button)
    {
        const float alpha = std::clamp(since / 0.35f, 0.0f, 1.0f);

        if (alpha <= 0.0f)
        {
            return false;
        }

        const InputActions& input = InputService::Actions();
        const float width = static_cast<float>(MeasureTextWidth(text));
        const UiRect zone{x - 14.0f, y - 3.0f, width + 28.0f, 15.0f};
        const bool over = alpha >= 1.0f && zone.Contains(input.CursorX(), input.CursorY());

        if (over && !button.over)
        {
            Sfx::Play("menu_hover");
        }

        button.over = over;
        button.line = std::clamp(button.line + (over ? m_step : -m_step) * 5.0f, 0.0f, 1.0f);
        const UiColor idle{0.6f, 0.66f, 0.74f, alpha};
        const UiColor white{0.96f, 0.97f, 1.0f, alpha};
        const UiColor ice{0.35f, 0.75f, 1.0f, alpha};
        ui.AddText(x, y, text, over ? white : idle);

        if (button.line > 0.0f)
        {
            const float end = x + std::floor(width * button.line);
            ui.AddRect(UiRect{x, y + 9.0f, end - x, 1.0f}, trazos::Fade(ice, button.line));
            ui.AddLine(end - 2.0f, y + 11.0f, end + 2.0f, y + 7.0f, trazos::Fade(white, button.line), 2.0f);
        }

        if (over && InputService::Actions().Pressed("report_click"))
        {
            Sfx::Play("menu_click");
            return true;
        }

        return false;
    }

    void Leave(float deltaSeconds)
    {
        Cover(1.0f);

        if (m_loaded)
        {
            return;
        }

        if (m_leaving == leaveSeconds)
        {
            if (m_music)
            {
                AudioSources::Stop(*m_music);
            }
        }

        m_leaving = std::max(0.001f, m_leaving - deltaSeconds);

        if (m_leaving > 0.001f)
        {
            return;
        }

        m_loaded = true;

        if (m_toReactor)
        {
            finales::ResumeNextTime();
            SceneService::LoadScene("Scenes/Instalacion 2.strscene");
            return;
        }

        GameFlow::SkipBootNextTime();
        SceneService::LoadScene("Scenes/Escena Principal.strscene");
    }

    GameObject* m_music = nullptr;
    Button m_back;
    Button m_menu;
    float m_step = 0.0f;
    float m_time = 0.0f;
    float m_leaving = 0.0f;
    int m_letters = -1;
    bool m_open = false;
    bool m_toReactor = false;
    bool m_loaded = false;
};

STRACE_REGISTER_SCRIPT(InformeFinal)
