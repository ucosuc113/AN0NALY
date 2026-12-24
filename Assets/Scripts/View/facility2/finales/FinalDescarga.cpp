#include "Finales.h"
#include "Lente.h"
#include "LucesDeSala.h"
#include "PiezasDeEscena.h"
#include "Pared.h"
#include "Plano.h"
#include "Ruina.h"
#include "Trazos.h"

#include "../Fase3.h"
#include "../Fase4.h"

#include "../../../Services/CinematicSkip.h"
#include "../../../Services/GameFlow.h"
#include "../../../Services/MeshPoints.h"
#include "../../../Services/SafeArea.h"
#include "../../../Services/Sfx.h"
#include "../../../Services/SfxFile.h"
#include "../../../Services/Sparks.h"
#include "../../../Services/ViewTravel.h"
#include "../../../Services/Views.h"

#include "Engine/Input/InputService.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptFields.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;
using DirectX::XMFLOAT3;

namespace
{

constexpr float kBeatSeconds = 0.6f;
constexpr float kTurn = 6.2831853f;
constexpr int kSideBeams = 4;
constexpr int kTrap = 4;
constexpr int kHandles = 5;

struct Handle
{
    int beam;
    float side;
    XMFLOAT3 at;
};

constexpr std::array<Handle, kHandles> kBeams =
{{
    {2, -1.0f, {-19.0f, 1.2f, 33.2f}},
    {3, -1.0f, {-13.0f, -0.6f, 21.0f}},
    {4, 1.0f, {19.0f, 1.2f, 33.2f}},
    {5, 1.0f, {13.0f, -0.6f, 21.0f}},
    {1, 0.0f, {0.0f, 1.6f, 26.0f}}
}};

constexpr std::array<const char*, kHandles> kRooms = {"Pasillo_Corto", "Nave", "ControlRefri", "Potencia", "Emergencia"};

const XMFLOAT3 kFire{1.0f, 0.45f, 0.14f};

}

class FinalDescarga : public IScript
{
public:
    TextField music{this, "music", "Assets/Audio/Instalacion2/Finales/Leave It as You Found It.ogg"};
    TextField waitingMusic{this, "waitingMusic", "Assets/Audio/Instalacion2/Finales/Leave It as You Found It - Waiting.ogg"};
    TextField homeMusic{this, "homeMusic", "Assets/Audio/Instalacion2/Finales/Leave It as You Found It - Home.ogg"};
    TextField keyPath{this, "keyPath", "Mandos/Disparo_Llave"};
    FloatField musicVolume{this, "musicVolume", -6.0f};
    FloatField waitFrom{this, "waitFrom", 144.0f};
    FloatField confirmSeconds{this, "confirmSeconds", 6.0f};
    FloatField clickRadius{this, "clickRadius", 20.0f};
    FloatField pushPerBeam{this, "pushPerBeam", 0.34f};
    FloatField runaway{this, "runaway", 0.09f};
    FloatField emitterAt{this, "emitterAt", 0.95f};
    FloatField squeezeSeconds{this, "squeezeSeconds", 6.5f};
    FloatField squeezeRadius{this, "squeezeRadius", 30.0f};
    FloatField homeSeconds{this, "homeSeconds", 16.6f};

    void OnStart() override
    {
        InputService::Actions().BindMouseButton("beam_click", MouseButton::Left);
        m_shots = escena::Child(gameObject, "Tomas");
        m_planes = escena::Child(gameObject, "Planos");
        m_key = FindByPath(SceneService::Roots(), keyPath.Get().c_str());
        escena::Show(m_shots, false);
        escena::Show(m_planes, false);
    }

    void OnUpdate(float deltaSeconds) override
    {
        if (GameFlow::Paused())
        {
            return;
        }

        m_time += deltaSeconds;

        switch (m_step)
        {
        case Step::Waiting:
            Wait(deltaSeconds);
            break;

        case Step::Cutting:
            Cutting(deltaSeconds);
            break;

        case Step::Squeezing:
            Squeezing(deltaSeconds);
            break;

        case Step::Home:
            Home();
            break;

        case Step::Over:
            break;
        }
    }

private:
    enum class Step
    {
        Waiting,
        Cutting,
        Squeezing,
        Home,
        Over
    };

    void Wait(float deltaSeconds)
    {
        m_confirm = std::max(0.0f, m_confirm - deltaSeconds);
        ShowKey();

        if (!finales::TakeShutdown())
        {
            return;
        }

        if (m_confirm <= 0.0f)
        {
            m_confirm = confirmSeconds;
            sfxfile::Play("interruptor_off", -4.0f);
            return;
        }

        if (!finales::Begin(finales::Kind::CleanDump, music.Get(), musicVolume))
        {
            return;
        }

        m_confirm = 0.0f;
        m_cut.fill(false);
        m_level.fill(1.0f);
        m_drift = 0.0f;
        m_run = 0.0f;
        m_power = 1.0f;
        m_warned = false;
        m_since = 0.0f;
        m_cutAt = -10.0f;
        finales::LockViews(true);
        plano::Open();
        plano::Cut(escena::Child(m_planes, "Frente"));
        plano::Breathe(0.10f, 0.4f);
        lente::Open();
        lente::Look calm;
        calm.bloom = 0.45f;
        calm.contrast = 1.06f;
        lente::Go(calm, 2.0f);
        lente::Punch(1.2f, 0.6f);
        sfxfile::Play("interruptor_off", -2.0f);
        Sfx::Play("breaker_off", -4.0f);
        m_step = Step::Cutting;
    }

    void ShowKey()
    {
        const bool offered = fase4::Holding() && !finales::Running() && !Views::Cinematic() && !view_travel::Busy() &&
                             Views::Current() == "Mesa_Encendido" && GameFlow::Current() == GameFlow::Stage::Playing;
        m_offer = std::clamp(m_offer + (offered ? 0.02f : -0.08f), 0.0f, 1.0f);
        XMFLOAT3 low{};
        XMFLOAT3 high{};
        float x = 0.0f;
        float y = 0.0f;

        if (m_offer <= 0.0f || !m_key || !SubtreeBoundsWorld(*m_key, low, high) ||
            !plano::Project({(low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f, (low.z + high.z) * 0.5f}, x, y))
        {
            return;
        }

        UiDrawList& ui = UiService::Frame();
        const bool sure = m_confirm > 0.0f;
        const float beat = 0.5f + 0.5f * std::sin(m_time * (sure ? 9.0f : 3.0f));
        const UiColor color = trazos::Fade(sure ? trazos::kEmber : trazos::kGold, m_offer);
        const std::string text = sure ? "TURN IT AGAIN: NO WAY BACK" : "TURN THE KEY TO SHUT IT DOWN";
        trazos::Bracket(ui, x, y, 12.0f + 2.0f * beat, 5.0f, color);
        trazos::Shade(ui, x, y - 26.0f, 220.0f, 18.0f, 1.4f * m_offer);
        trazos::TextCenter(ui, x, y - 30.0f, text, color);
    }

    int SidesCut() const
    {
        int total = 0;

        for (int i = 0; i < kSideBeams; ++i)
        {
            total += m_cut[i] ? 1 : 0;
        }

        return total;
    }

    float Balance() const
    {
        float push = 0.0f;

        for (int i = 0; i < kSideBeams; ++i)
        {
            if (m_cut[i])
            {
                push += kBeams[i].side;
            }
        }

        return push * pushPerBeam;
    }

    void Cutting(float deltaSeconds)
    {
        m_since += deltaSeconds;
        finales::WaitInLoop(waitingMusic.Get(), musicVolume, waitFrom);
        const float balance = Balance();

        if (std::fabs(balance) > 0.01f)
        {
            m_run += runaway * deltaSeconds * (std::fabs(balance) > 0.5f ? 3.0f : 1.0f);
        }
        else
        {
            m_run = std::max(0.0f, m_run - 0.8f * deltaSeconds);
        }

        const float goal = balance + (balance < 0.0f ? -m_run : (balance > 0.0f ? m_run : 0.0f));
        m_drift += (goal - m_drift) * (1.0f - std::exp(-1.1f * deltaSeconds));
        LookAround();
        PickBeam();
        Drive(deltaSeconds);
        PaintCutting();

        if (std::fabs(m_drift) >= emitterAt)
        {
            Fail();
            return;
        }

        if (std::fabs(m_drift) > 0.55f && !m_warned)
        {
            m_warned = true;
            sfxfile::Play("beep_warn_rapido", -8.0f);
        }

        if (std::fabs(m_drift) < 0.3f)
        {
            m_warned = false;
        }

        if (m_cut[kTrap] && m_time - m_cutAt > 1.4f)
        {
            m_since = 0.0f;
            plano::Travel(escena::Child(m_planes, "Frente cerca"), 6.0f, plano::Move::Steady);
            m_step = Step::Squeezing;
        }
    }

    void Drive(float deltaSeconds)
    {
        for (int i = 0; i < kHandles; ++i)
        {
            const float way = m_cut[i] ? -0.5f : 3.0f;
            m_level[i] = std::clamp(m_level[i] + way * deltaSeconds, 0.0f, 1.0f);
        }

        const float strain = std::fabs(m_drift);
        fase4::Ride ride;
        ride.beats = finales::MusicTime() / kBeatSeconds;
        ride.drift = m_drift + 0.03f * strain * std::sin(m_time * 17.0f);
        ride.power = 0.35f + 0.65f * m_power;
        ride.wide = (1.0f + 0.35f * strain) * (0.25f + 0.75f * m_power);
        ride.core = (0.9f + 1.3f * strain) * (0.35f + 0.65f * m_power) + 1.2f * m_kick;
        m_kick *= std::exp(-2.5f * deltaSeconds);

        for (int i = 0; i < kHandles; ++i)
        {
            const float fail = m_cut[i] ? 1.0f - m_level[i] : 0.0f;
            const int line = kBeams[i].beam;

            if (line == 1)
            {
                ride.fail[2] = fail;
                ride.fail[3] = fail;
                continue;
            }

            ride.fail[line + 2] = fail;
        }

        fase4::Take(ride);
        lente::Look look;
        look.bloom = 0.45f + 0.5f * strain;
        look.contrast = 1.06f;
        look.warp = 0.35f * strain * strain;
        lente::Go(look, 0.0f);
        LightBoard(deltaSeconds);
    }

    void LightBoard(float deltaSeconds)
    {
        const float balance = Balance();
        const float closing = m_step == Step::Squeezing ? 1.0f : 0.0f;
        m_closing += (closing - m_closing) * (1.0f - std::exp(-3.0f * deltaSeconds));
        pared::Board board;

        for (int i = 0; i < kSideBeams; ++i)
        {
            board.sides[i] = m_level[i];
        }

        if (balance < -0.01f)
        {
            board.wanted = 1.0f;
        }
        else if (balance > 0.01f)
        {
            board.wanted = -1.0f;
        }

        board.trap = m_level[kTrap];
        board.power = m_power;
        board.closing = m_closing;
        board.centerX = 2.7f * fase4::Crossing().x;
        pared::Show(board);
    }

    bool CursorInside() const
    {
        const InputActions& input = InputService::Actions();
        const UiRect screen{0.0f, 0.0f, UiService::Width(), UiService::Height()};
        return screen.Contains(input.CursorX(), input.CursorY());
    }

    void LookAround()
    {
        if (!CursorInside())
        {
            plano::Follow(0.0f, 0.0f);
            return;
        }

        const InputActions& input = InputService::Actions();
        plano::Follow(0.08f * (input.CursorX() / UiService::Width() - 0.5f), -0.05f * (input.CursorY() / UiService::Height() - 0.5f));
    }

    bool Allowed(int handle) const
    {
        return !m_cut[handle] && (handle != kTrap || SidesCut() == kSideBeams);
    }

    void PickBeam()
    {
        m_hover = -1;
        float best = clickRadius;
        const InputActions& input = InputService::Actions();

        for (int i = 0; i < kHandles; ++i)
        {
            float x = 0.0f;
            float y = 0.0f;

            if (!Allowed(i) || !plano::Project(kBeams[i].at, x, y))
            {
                continue;
            }

            const float distance = std::hypot(input.CursorX() - x, input.CursorY() - y);

            if (distance < best)
            {
                best = distance;
                m_hover = i;
            }
        }

        if (m_hover < 0 || !InputService::Actions().Pressed("beam_click"))
        {
            return;
        }

        m_cut[m_hover] = true;
        m_cutAt = m_time;
        m_run = 0.0f;
        m_kick = 1.0f;
        Sparks::Burst(kBeams[m_hover].at, 60, 9.0f, kFire);
        Sfx::Play("breaker_off", -1.0f);
        Sfx::Play("shockwave", -9.0f);
        Views::Shake(0.03f, 0.8f);
        plano::Kick(3.0f);
        lente::Punch(0.9f, 0.45f);
        luces::Level(kRooms[m_hover], 0.0f, 1.2f);
    }

    std::string Order() const
    {
        const int cut = SidesCut();
        const float balance = Balance();

        if (m_cut[kTrap])
        {
            return "";
        }

        if (cut == kSideBeams)
        {
            return "ONE LEFT. CUT THE BLUE ONE.";
        }

        if (balance < -0.01f)
        {
            return "IT IS SLIDING LEFT. CUT ONE ON THE RIGHT.";
        }

        if (balance > 0.01f)
        {
            return "IT IS SLIDING RIGHT. CUT ONE ON THE LEFT.";
        }

        return cut == 0 ? "CLICK A BEAM TO CUT IT" : "KEEP THE LIGHT IN THE MIDDLE. CUT ANOTHER.";
    }

    UiColor ColorOf(int handle) const
    {
        if (handle == kTrap)
        {
            return trazos::kIce;
        }

        return kBeams[handle].side < 0.0f ? UiColor{0.88f, 0.52f, 1.0f, 1.0f} : trazos::kGold;
    }

    void PaintCutting()
    {
        UiDrawList& ui = UiService::Frame();
        const SafeArea area = SafeArea::Get();
        const float middle = (area.left + area.right) * 0.5f;
        trazos::Bars(ui, std::min(1.0f, m_since * 2.0f), 18.0f, 22.0f);
        const float needed = Balance();

        for (int i = 0; i < kHandles; ++i)
        {
            float x = 0.0f;
            float y = 0.0f;

            if (!Allowed(i) || !plano::Project(kBeams[i].at, x, y))
            {
                continue;
            }

            const bool helps = needed * kBeams[i].side < -0.01f;
            const bool quiet = std::fabs(needed) > 0.01f && !helps;
            const float beat = 0.5f + 0.5f * std::sin(m_time * (helps ? 11.0f : 4.0f));
            const bool over = i == m_hover;
            const float size = (over ? 13.0f : 10.0f) + 2.5f * beat;
            const UiColor color = trazos::Fade(ColorOf(i), quiet ? 0.35f : 1.0f);
            trazos::Arc(ui, x, y, size, 0.0f, kTurn, trazos::Fade(UiColor{0.0f, 0.0f, 0.0f, 1.0f}, 0.6f), 4.0f);
            trazos::Arc(ui, x, y, size, 0.0f, kTurn, color, over ? 2.0f : 1.0f);
            ui.AddLine(x - 4.0f, y + 4.0f, x + 4.0f, y - 4.0f, color, 1.0f);
            ui.AddLine(x - 4.0f, y - 4.0f, x + 4.0f, y + 4.0f, color, 1.0f);
        }

        PaintDrift(ui, middle, area.bottom - 11.0f);
        const std::string text = trazos::Typed(Order(), std::max(m_since - 0.6f, 0.0f), 60.0f);
        const bool sliding = std::fabs(needed) > 0.01f;
        trazos::TextCenter(ui, middle, area.top + 6.0f, text, sliding ? trazos::kEmber : trazos::kBone);
    }

    void PaintDrift(UiDrawList& ui, float x, float y)
    {
        const float half = 90.0f;
        const float at = std::clamp(m_drift / std::max(0.1f, emitterAt.Get()), -1.0f, 1.0f);
        const UiColor color = trazos::Mix(trazos::kMint, trazos::kEmber, std::fabs(at) * 1.3f);
        ui.AddRect(UiRect{x - half, y, 2.0f * half, 1.0f}, trazos::Fade(trazos::kBone, 0.35f));
        ui.AddRect(UiRect{std::floor(x), y - 4.0f, 1.0f, 9.0f}, trazos::kMint);
        ui.AddRect(UiRect{x - half, y - 4.0f, 2.0f, 9.0f}, trazos::kEmber);
        ui.AddRect(UiRect{x + half - 2.0f, y - 4.0f, 2.0f, 9.0f}, trazos::kEmber);
        ui.AddRect(UiRect{std::floor(x + at * half) - 3.0f, y - 3.0f, 7.0f, 7.0f}, color);
    }

    void Squeezing(float deltaSeconds)
    {
        m_since += deltaSeconds;
        finales::WaitInLoop(waitingMusic.Get(), musicVolume, waitFrom);
        const float fight = 1.0f - m_power;
        m_drift = (0.10f + 0.24f * fight) * std::sin(m_time * 1.5f) * std::sin(m_time * 0.83f + 0.7f);
        float x = 0.0f;
        float y = 0.0f;
        const bool seen = plano::Project(fase4::Crossing(), x, y);
        const InputActions& input = InputService::Actions();
        const bool close = seen && std::hypot(input.CursorX() - x, input.CursorY() - y) <= squeezeRadius;
        const bool holding = close && input.Held("beam_click");
        const float speed = deltaSeconds / std::max(1.0f, squeezeSeconds.Get());
        m_power = std::clamp(m_power + (holding ? -speed : 0.45f * speed), 0.0f, 1.0f);

        if (holding)
        {
            Views::Shake(0.004f + 0.012f * fight, 0.2f);

            if (m_time - m_cutAt > 0.6f)
            {
                m_cutAt = m_time;
                Sfx::Play("metal_groan", -14.0f + 10.0f * fight);
                lente::Punch(0.15f + 0.5f * fight, 0.05f);
            }
        }

        Drive(deltaSeconds);
        finales::SetMachineLight(0.25f + 0.75f * m_power);
        PaintSqueeze(x, y, seen, holding);

        if (m_power <= 0.0f)
        {
            GoHome();
        }
    }

    void PaintSqueeze(float x, float y, bool seen, bool holding)
    {
        UiDrawList& ui = UiService::Frame();
        const SafeArea area = SafeArea::Get();
        const float middle = (area.left + area.right) * 0.5f;
        trazos::Bars(ui, 1.0f, 18.0f, 22.0f);
        trazos::TextCenter(ui, middle, area.top + 6.0f, trazos::Typed("HOLD THE LIGHT UNTIL IT DIES", m_since), trazos::kBone);

        if (!seen)
        {
            return;
        }

        const float top = -1.5707963f;
        const float beat = 0.5f + 0.5f * std::sin(m_time * 6.0f);
        const float radius = holding ? 26.0f : 28.0f + 3.0f * beat;
        const UiColor color = holding ? trazos::kGold : trazos::kBone;
        trazos::Arc(ui, x, y, radius, 0.0f, kTurn, trazos::Fade(UiColor{0.0f, 0.0f, 0.0f, 1.0f}, 0.6f), 5.0f);
        trazos::Arc(ui, x, y, radius, 0.0f, kTurn, trazos::Fade(color, 0.45f));
        trazos::Arc(ui, x, y, radius, top, top + kTurn * (1.0f - m_power), color, 3.0f);
    }

    void Fail()
    {
        const float side = m_drift < 0.0f ? -1.0f : 1.0f;
        lente::Punch(2.0f, 1.2f);
        Views::Shake(0.08f, 1.5f);
        Sfx::Play("explosion", -6.0f);
        finales::HandOver();
        luces::Restore(1.0f);
        fase3::Notify(side < 0.0f ? "The light touched the left magnets" : "The light touched the right magnets", false);
        finales::RequestQuench();
        m_step = Step::Waiting;
    }

    void GoHome()
    {
        ruina::Arm();
        finales::PlayMusic(homeMusic.Get(), musicVolume, false);
        finales::StartFilm(m_shots);
        Sfx::Play("implosion", -2.0f);
        Sfx::Play("explosion", -7.0f);
        Views::Shake(0.10f, 2.6f);
        lente::Punch(2.2f, 1.4f);
        ruina::Tilt("Acelerador_Izq", {0.0f, 0.0f, -11.0f}, 3.4f);
        ruina::Tilt("Acelerador_Der", {0.0f, 0.0f, 11.0f}, 3.8f);
        ruina::Tilt("Inyector_1", {26.0f, 0.0f, -14.0f}, 2.6f);
        ruina::Tilt("Inyector_4", {30.0f, 0.0f, 12.0f}, 3.0f);
        ruina::Blow("Inyector_Cenital", {0.0f, 8.0f, 26.0f}, 7.0f, 0.30f);
        ruina::Debris({0.0f, -4.5f, 26.0f}, 50, 11.0f, 0.7f);
        lente::Look night;
        night.saturation = 0.85f;
        night.contrast = 1.12f;
        night.bloom = 0.55f;
        lente::Go(night, 1.0f);
        m_cue = 0;
        m_lamp = 0;
        m_step = Step::Home;
    }

    bool Reach(int cue, float time, float at)
    {
        if (m_cue != cue || time < at)
        {
            return false;
        }

        ++m_cue;
        return true;
    }

    void Home()
    {
        const float time = finales::MusicTime();
        trazos::Bars(UiService::Frame(), 1.0f);
        fase4::Ride ride;
        ride.since = time;
        ride.power = 0.0f;
        ride.core = 1.6f * std::exp(-2.0f * time);
        std::fill(std::begin(ride.cut), std::end(ride.cut), 0.0f);
        fase4::Take(ride);
        finales::SetMachineLight(time < 4.8f ? 0.25f * std::max(0.0f, 1.0f - time / 2.4f) : 0.0f);
        pared::Board lastLight;
        lastLight.power = 0.0f;
        lastLight.closing = 1.0f;
        lastLight.level = time < 3.6f ? 1.0f : 0.0f;
        pared::Show(lastLight);

        if (time < 4.8f && static_cast<int>(time * 5.0f) != m_spark)
        {
            m_spark = static_cast<int>(time * 5.0f);
            const float side = m_spark % 2 == 0 ? -1.0f : 1.0f;
            Sparks::Burst({side * (13.0f + 2.0f * static_cast<float>(m_spark % 5)), -3.0f, 25.0f}, 26, 5.0f, kFire);
        }

        if (Reach(0, time, 4.8f))
        {
            finales::KillMachineLights();
        }

        if (Reach(1, time, 7.2f))
        {
            luces::Level("Control", 0.0f, 0.05f);
            Sfx::Play("breaker_off", -4.0f);
        }

        const int lamps = luces::Count("Pasillo_Largo");

        while (m_lamp < lamps && time >= 10.2f + 0.6f * static_cast<float>(m_lamp))
        {
            luces::Lamp("Pasillo_Largo", lamps - 1 - m_lamp, 0.0f, 0.08f);
            sfxfile::Play("interruptor_off", -12.0f + static_cast<float>(m_lamp));
            ++m_lamp;
        }

        if (time < homeSeconds && !CinematicSkip::Active())
        {
            return;
        }

        finales::SetReport({
            "BEAMS ................ OUT",
            "ACCELERATOR .......... DESTROYED",
            "FACILITY ............. STANDING",
            "CASUALTIES ........... NONE"
        });
        finales::Complete("clean_dump");
        m_step = Step::Over;
    }

    GameObject* m_shots = nullptr;
    GameObject* m_planes = nullptr;
    const GameObject* m_key = nullptr;
    Step m_step = Step::Waiting;
    std::array<bool, kHandles> m_cut{};
    std::array<float, kHandles> m_level{};
    float m_time = 0.0f;
    float m_since = 0.0f;
    float m_offer = 0.0f;
    float m_confirm = 0.0f;
    float m_drift = 0.0f;
    float m_run = 0.0f;
    float m_power = 1.0f;
    float m_kick = 0.0f;
    float m_closing = 0.0f;
    float m_cutAt = -10.0f;
    int m_hover = -1;
    int m_cue = 0;
    int m_lamp = 0;
    int m_spark = -1;
    bool m_warned = false;
};

STRACE_REGISTER_SCRIPT(FinalDescarga)
