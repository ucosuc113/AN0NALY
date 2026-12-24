#include "AnilloDeBobinas.h"
#include "Energia.h"
#include "Finales.h"
#include "Lente.h"
#include "LucesDeSala.h"
#include "PiezasDeEscena.h"
#include "Pared.h"
#include "Plano.h"
#include "Polvo.h"
#include "Ruina.h"
#include "Techos.h"
#include "Trazos.h"

#include "../Fase1.h"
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
#include <cstdio>
#include <string>

using namespace strace;
using namespace anomaly;
using DirectX::XMFLOAT3;

namespace
{

constexpr int kCoils = AnilloDeBobinas::kCoils;
constexpr int kSides = 2;
constexpr float kBarSeconds = 240.0f / 110.0f;
constexpr float kFirstBar = 16.0f;
constexpr float kTurn = 6.2831853f;
constexpr float kBeatSeconds = 60.0f / 110.0f;

struct Snap
{
    int side;
    float up;
    float along;
    int coil;
};

constexpr std::array<Snap, 4> kSnaps = {{{0, -0.9f, 0.4f, 0}, {1, -0.6f, 0.8f, 0}, {0, -0.7f, -0.7f, 0}, {1, -1.0f, -0.2f, 0}}};
constexpr std::array<float, 4> kSnapAt = {4.364f, 5.455f, 8.727f, 9.818f};

const XMFLOAT3 kAmber{1.0f, 0.52f, 0.16f};
const XMFLOAT3 kRed{1.0f, 0.10f, 0.05f};
const XMFLOAT3 kFrost{0.70f, 0.90f, 1.0f};
const XMFLOAT3 kFire{1.0f, 0.30f, 0.08f};

std::string CapsulePath(int side, int coil)
{
    const char* ring = side == 0 ? "Extremo_Izq" : "Extremo_Der";
    char text[96];
    std::snprintf(text, sizeof(text), "Maquina/%s/%s.Capsula.%02d_Eje", ring, ring, coil);
    return text;
}

std::string Two(int number)
{
    char text[8];
    std::snprintf(text, sizeof(text), "%02d", number);
    return text;
}

}

struct Failure
{
    float at;
    float seconds;
};

constexpr std::array<Failure, 8> kFailures =
{{
    {8.7f, 17.0f},
    {13.1f, 18.5f},
    {15.3f, 9.0f},
    {10.9f, 9.5f},
    {6.6f, 9.0f},
    {9.8f, 9.5f},
    {14.2f, 10.0f},
    {17.5f, 10.5f}
}};

class FinalDomino : public IScript
{
public:
    TextField music{this, "music", "Assets/Audio/Instalacion2/Finales/Please Fall in Order.ogg"};
    TextField collapseMusic{this, "collapseMusic", "Assets/Audio/Instalacion2/Finales/Please Fall in Order - Collapse.ogg"};
    FloatField musicVolume{this, "musicVolume", -5.0f};
    IntField firstCoil{this, "firstCoil", 6};
    IntField secondCoil{this, "secondCoil", 11};
    IntField secondFire{this, "secondFire", 4};
    IntField thirdFire{this, "thirdFire", 8};
    IntField minimumCold{this, "minimumCold", 14};
    IntField barrierLife{this, "barrierLife", 3};
    IntField maximumCharges{this, "maximumCharges", 4};
    FloatField chargeSeconds{this, "chargeSeconds", 4.0f};
    FloatField armingSeconds{this, "armingSeconds", 2.5f};
    FloatField clickRadius{this, "clickRadius", 13.0f};
    FloatField safeTemperature{this, "safeTemperature", 2.16f};
    FloatField glimpseAt{this, "glimpseAt", 17.45f};
    FloatField glimpseSeconds{this, "glimpseSeconds", 2.18f};
    FloatField snapDistance{this, "snapDistance", 6.9f};
    FloatField snapSide{this, "snapSide", 1.6f};
    FloatField filmStart{this, "filmStart", 4.364f};
    FloatField tearAt{this, "tearAt", 6.545f};
    FloatField burstStart{this, "burstStart", 10.909f};
    FloatField burstEvery{this, "burstEvery", 0.068f};
    FloatField secondBurstAt{this, "secondBurstAt", 15.273f};
    FloatField roomAt{this, "roomAt", 17.455f};
    FloatField corridorStart{this, "corridorStart", 20.75f};
    FloatField corridorEvery{this, "corridorEvery", 0.28f};
    FloatField corridorLead{this, "corridorLead", 0.55f};
    FloatField ruinsAt{this, "ruinsAt", 24.0f};
    FloatField beamDiesAt{this, "beamDiesAt", 31.6f};
    FloatField lastRoomAt{this, "lastRoomAt", 32.727f};
    FloatField lastScreenAt{this, "lastScreenAt", 37.09f};
    FloatField endAt{this, "endAt", 40.2f};

    void OnStart() override
    {
        InputActions& input = InputService::Actions();
        input.BindKey("ring_left", Key::A);
        input.BindKey("ring_left", Key::Left);
        input.BindKey("ring_right", Key::D);
        input.BindKey("ring_right", Key::Right);
        input.BindMouseButton("ring_click", MouseButton::Left);

        m_shots = escena::Child(gameObject, "Tomas");
        m_planes = escena::Child(gameObject, "Planos");
        m_fireLight[0] = escena::Child(gameObject, "Luz del fuego izquierda");
        m_fireLight[1] = escena::Child(gameObject, "Luz del fuego derecha");
        m_flare = escena::Child(gameObject, "Luz de las lamparas");
        escena::Show(m_shots, false);
        escena::Show(m_planes, false);
        BuildDeathTimes();
        FindCapsules();
    }

    void OnUpdate(float deltaSeconds) override
    {
        if (GameFlow::Paused())
        {
            return;
        }

        m_time += deltaSeconds;

        if (m_step != Step::Waiting && m_step != Step::Over)
        {
            FollowCapsules();
        }

        switch (m_step)
        {
        case Step::Waiting:
            Wait();
            break;

        case Step::Omen:
            Omen();
            break;

        case Step::Inside:
            Inside(deltaSeconds);
            break;

        case Step::Falling:
            Falling(deltaSeconds);
            break;

        case Step::Film:
            Film();
            break;

        case Step::Over:
            break;
        }
    }

private:
    enum class Step
    {
        Waiting,
        Omen,
        Inside,
        Falling,
        Film,
        Over
    };

    void BuildDeathTimes()
    {
        float bar = kFirstBar;
        m_deaths[0] = bar * kBarSeconds;

        for (int i = 1; i < kCoils; ++i)
        {
            const float along = static_cast<float>(i - 1) / 14.0f;
            bar += 5.0f - 4.0f * along;
            m_deaths[i] = bar * kBarSeconds;
        }
    }

    void FindCapsules()
    {
        for (int side = 0; side < kSides; ++side)
        {
            for (int coil = 0; coil < kCoils; ++coil)
            {
                m_capsules[side][coil] = FindByPath(SceneService::Roots(), CapsulePath(side, coil).c_str());
            }
        }
    }

    void FollowCapsules()
    {
        for (int side = 0; side < kSides; ++side)
        {
            for (int coil = 0; coil < kCoils; ++coil)
            {
                const GameObject* capsule = m_capsules[side][coil];
                XMFLOAT3 low{};
                XMFLOAT3 high{};

                if (capsule && SubtreeBoundsWorld(*capsule, low, high))
                {
                    m_place[side][coil] = {(low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f, (low.z + high.z) * 0.5f};
                }
            }
        }
    }

    void FrameCapsule(GameObject* shot, int side, int coil, float distance)
    {
        if (!shot)
        {
            return;
        }

        const XMFLOAT3& at = m_place[side][coil];
        const float inward = side == 0 ? 1.0f : -1.0f;
        const float up = at.y + 4.5f;
        const float along = at.z - 26.0f;
        const float radius = std::max(0.1f, std::hypot(up, along));
        const XMFLOAT3 eye{at.x + inward * distance, at.y - snapSide * along / radius, at.z + snapSide * up / radius};
        const XMFLOAT3 look{at.x - eye.x, at.y - eye.y, at.z - eye.z};
        shot->transform.position[0] = eye.x;
        shot->transform.position[1] = eye.y;
        shot->transform.position[2] = eye.z;
        shot->transform.rotation[0] = DirectX::XMConvertToDegrees(std::atan2(-look.y, std::hypot(look.x, look.z)));
        shot->transform.rotation[1] = DirectX::XMConvertToDegrees(std::atan2(look.x, look.z));
        shot->transform.rotation[2] = 0.0f;
    }

    void Wait()
    {
        if (!finales::TakeQuench())
        {
            return;
        }

        if (!finales::Begin(finales::Kind::Domino, music.Get(), musicVolume))
        {
            return;
        }

        RingRules rules;
        rules.barrierLife = barrierLife;
        rules.armingSeconds = armingSeconds;

        for (AnilloDeBobinas& ring : m_rings)
        {
            ring.Reset(rules);
        }

        for (GameObject* lamp : m_fireLight)
        {
            if (lamp && lamp->light)
            {
                lamp->light->color = kFire;
                lamp->light->intensity = 0.0f;
            }
        }

        m_beat = 0;
        m_bar = -1;
        m_dumps = 0;
        m_charge = 2.0f;
        m_glimpse = 0;
        m_warned = false;
        m_warm = false;
        m_wallBroke = false;
        lente::Open();
        lente::Look uneasy;
        uneasy.contrast = 1.06f;
        uneasy.temperature = 0.10f;
        uneasy.bloom = 0.35f;
        uneasy.warp = 0.06f;
        lente::Go(uneasy, 12.0f);
        lente::Punch(0.9f, 0.10f);
        luces::TintAll(kAmber, 0.55f, 10.0f);
        sfxfile::Play("crujido_termico_a", -3.0f);
        Views::Shake(0.012f, 0.7f);
        m_step = Step::Omen;
    }

    void Omen()
    {
        const float time = finales::MusicTime();
        const float left = m_deaths[0] - time;
        BeatLights(time);

        if (fase1::Temperature() > safeTemperature + 0.04f)
        {
            m_warm = true;
        }

        if (m_warm && time > 2.0f && fase1::Temperature() <= safeTemperature)
        {
            fase3::Notify("Magnets cold again: the coils hold", true);
            EndGlimpse();
            finales::Cancel(4.0f);
            m_step = Step::Waiting;
            return;
        }

        Glimpse(time);

        if (time > 26.0f && !m_warned)
        {
            m_warned = true;
            luces::TintAll(kRed, 0.85f, 8.0f);
            luces::Flicker("", 0.35f);
        }

        if (left <= 0.0f)
        {
            Dive();
            return;
        }

        PaintOmen(time, left);
    }

    void BeatLights(float time)
    {
        const int bar = static_cast<int>(time / kBarSeconds);

        if (bar == m_bar)
        {
            return;
        }

        m_bar = bar;
        luces::Pulse(0.55f);

        if (m_step == Step::Omen && bar % 2 == 1)
        {
            sfxfile::Play("beep_warn", -20.0f);
        }
    }

    void Glimpse(float time)
    {
        if (m_glimpse == 0 && time >= glimpseAt && !view_travel::Busy())
        {
            m_glimpse = 1;
            finales::LockViews(true);
            plano::Open();
            const int first = std::clamp(firstCoil.Get() - 1, 0, kCoils - 1);
            FrameCapsule(escena::Child(m_planes, "Vistazo"), 0, first, 8.2f);
            FrameCapsule(escena::Child(m_planes, "Vistazo cerca"), 0, first, snapDistance);
            plano::Cut(escena::Child(m_planes, "Vistazo"));
            plano::Travel(escena::Child(m_planes, "Vistazo cerca"), glimpseSeconds, plano::Move::Steady);
            lente::Punch(0.7f, 0.18f);
            sfxfile::Play("crujido_termico_c", -4.0f);
            finales::SetCoil(0, first, finales::CoilLook::Burned);
        }

        if (m_glimpse == 1 && time >= glimpseAt + glimpseSeconds)
        {
            EndGlimpse();
        }
    }

    void EndGlimpse()
    {
        if (m_glimpse != 1)
        {
            return;
        }

        m_glimpse = 2;
        plano::Close();
        finales::LockViews(false);
        lente::Punch(0.5f, 0.12f);
    }

    void Dive()
    {
        if (view_travel::Busy())
        {
            return;
        }

        EndGlimpse();
        finales::LockViews(true);
        finales::SetMachineLight(0.45f);
        plano::Open();
        plano::Cut(Eye(0));
        plano::Breathe(0.35f, 1.4f);
        luces::Flicker("", 0.0f);
        lente::Look inside;
        inside.contrast = 1.14f;
        inside.saturation = 1.10f;
        inside.bloom = 0.62f;
        inside.warp = 0.05f;
        lente::Go(inside, 1.2f);
        lente::Punch(1.6f, 0.95f);
        Sfx::Play("breaker_off", -3.0f);
        Sfx::Play("shockwave", -9.0f);
        m_side = 0;
        m_insideSince = m_time;

        for (int side = 0; side < kSides; ++side)
        {
            for (int coil = 0; coil < kCoils; ++coil)
            {
                finales::SetCoil(side, coil, finales::CoilLook::Alive);
            }
        }

        m_step = Step::Inside;
    }

    GameObject* Eye(int side)
    {
        return escena::Child(m_planes, side == 0 ? "Ojo izquierdo" : "Ojo derecho");
    }

    void Inside(float deltaSeconds)
    {
        BeatLights(finales::MusicTime());
        m_charge = std::min(static_cast<float>(maximumCharges.Get()), m_charge + deltaSeconds / std::max(0.5f, chargeSeconds.Get()));

        for (AnilloDeBobinas& ring : m_rings)
        {
            ring.Tick(deltaSeconds);
        }

        FollowMusic();
        BendBeams();
        ShowCoils();
        MoveFireLights(deltaSeconds);
        LookAround();
        ChooseSide();
        PickCoil();
        PaintInside();

        if (ColdCoils() < minimumCold)
        {
            LoseIt();
            return;
        }

        const bool everyFireLit = m_beat > thirdFire + 1;

        if (everyFireLit && m_rings[0].Contained() && m_rings[1].Contained())
        {
            Survive();
        }
    }

    int ColdCoils() const
    {
        return m_rings[0].Cold() + m_rings[1].Cold();
    }

    void BendBeams()
    {
        const int left = m_rings[0].Burned();
        const int right = m_rings[1].Burned();
        const float total = static_cast<float>(left + right) / 18.0f;
        const float pull = std::clamp(0.075f * static_cast<float>(right - left), -0.75f, 0.75f);
        m_pull += (pull - m_pull) * 0.03f;
        fase4::Ride ride;
        ride.beats = finales::MusicTime() / kBeatSeconds;
        ride.drift = m_pull + 0.16f * total * std::sin(m_time * 3.1f) * std::sin(m_time * 1.3f);
        ride.wide = 0.9f + 0.5f * total;
        ride.core = 0.9f + 1.1f * total;
        fase4::Take(ride);
        pared::Show(pared::Dominoes{});
    }

    void FollowMusic()
    {
        while (m_beat < kCoils && finales::MusicTime() >= m_deaths[m_beat])
        {
            Advance();
            ++m_beat;
        }
    }

    void Advance()
    {
        if (m_beat == 0)
        {
            Burn(0, std::clamp(firstCoil.Get() - 1, 0, kCoils - 1), true);
            return;
        }

        if (m_beat == secondFire)
        {
            Burn(1, std::clamp(secondCoil.Get() - 1, 0, kCoils - 1), true);

            SwingTo(1);
            m_calloutAt = m_time;
            m_callout = "THE OTHER RING";
            return;
        }

        if (m_beat == thirdFire)
        {
            const int side = m_rings[0].Cold() >= m_rings[1].Cold() ? 0 : 1;
            Burn(side, m_rings[side].FarthestCold(), true);
            m_calloutAt = m_time;
            m_callout = side == m_side ? "BEHIND YOU" : "THE OTHER RING";
            return;
        }

        Burn(0, m_rings[0].Spread(), false);

        if (m_beat > secondFire)
        {
            Burn(1, m_rings[1].Spread(), false);
        }
    }

    void Burn(int side, int coil, bool ignite)
    {
        if (coil < 0)
        {
            sfxfile::Play("crujido_termico_b", -12.0f);
            return;
        }

        if (ignite)
        {
            m_rings[side].Ignite(coil);
        }
        else if (m_dumped[side][coil])
        {
            m_wallBroke = true;
        }

        const bool watching = side == m_side;
        finales::SetCoil(side, coil, finales::CoilLook::Burned);
        Sparks::Burst(m_place[side][coil], 26, 6.0f, kFire);
        sfxfile::Play("crujido_termico_c", watching ? -2.0f : -10.0f);
        Sfx::Play("metal_groan", watching ? -8.0f : -14.0f);
        luces::Kill(2);
        pared::Push(side == 0 ? -40.0f : 40.0f);

        if (watching)
        {
            plano::Kick(5.0f);
            lente::Punch(0.55f, 0.22f);
            AimLens(side, coil);
        }
    }

    void AimLens(int side, int coil)
    {
        float x = 0.0f;
        float y = 0.0f;

        if (plano::Project(m_place[side][coil], x, y))
        {
            lente::Center(x / UiService::Width(), y / UiService::Height());
        }
    }

    void ShowCoils()
    {
        for (int side = 0; side < kSides; ++side)
        {
            for (int coil = 0; coil < kCoils; ++coil)
            {
                const CoilState state = m_rings[side].State(coil);

                if (state == CoilState::Dumped && !m_dumped[side][coil])
                {
                    m_dumped[side][coil] = true;
                    finales::SetCoil(side, coil, finales::CoilLook::Dumped);
                    Sparks::Burst(m_place[side][coil], 18, 4.0f, kFrost);
                    Sfx::Play("cryo_freeze", side == m_side ? -10.0f : -18.0f);
                }
            }
        }
    }

    void MoveFireLights(float deltaSeconds)
    {
        for (int side = 0; side < kSides; ++side)
        {
            GameObject* lamp = m_fireLight[side];

            if (!lamp || !lamp->light)
            {
                continue;
            }

            XMFLOAT3 center{};
            int burning = 0;

            for (int coil = 0; coil < kCoils; ++coil)
            {
                if (m_rings[side].State(coil) == CoilState::Burned)
                {
                    center.x += m_place[side][coil].x;
                    center.y += m_place[side][coil].y;
                    center.z += m_place[side][coil].z;
                    ++burning;
                }
            }

            if (burning == 0)
            {
                lamp->light->intensity = 0.0f;
                continue;
            }

            const float share = 1.0f / static_cast<float>(burning);
            const float ease = 1.0f - std::exp(-2.5f * deltaSeconds);
            const float inward = side == 0 ? 6.0f : -6.0f;
            const XMFLOAT3 goal{center.x * share + inward, center.y * share, center.z * share};
            float* at = lamp->transform.position;
            at[0] += (goal.x - at[0]) * ease;
            at[1] += (goal.y - at[1]) * ease;
            at[2] += (goal.z - at[2]) * ease;
            const float flame = 0.82f + 0.18f * std::sin(m_time * 17.0f) * std::sin(m_time * 6.3f);
            lamp->light->intensity = std::min(7.0f, 2.2f + 0.45f * static_cast<float>(burning)) * flame;
        }
    }

    bool CursorInside() const
    {
        const InputActions& input = InputService::Actions();
        const UiRect screen{0.0f, 0.0f, UiService::Width(), UiService::Height()};
        return screen.Contains(input.CursorX(), input.CursorY());
    }

    void LookAround()
    {
        const InputActions& input = InputService::Actions();

        if (!CursorInside())
        {
            plano::Follow(0.0f, 0.0f);
            return;
        }

        const float x = input.CursorX() / UiService::Width() - 0.5f;
        const float y = input.CursorY() / UiService::Height() - 0.5f;
        plano::Follow(0.10f * x, -0.07f * y);
    }

    void ChooseSide()
    {
        InputActions& input = InputService::Actions();

        if (input.Pressed("ring_left") && m_side != 0)
        {
            SwingTo(0);
        }

        if (input.Pressed("ring_right") && m_side != 1)
        {
            SwingTo(1);
        }
    }

    void SwingTo(int side)
    {
        if (m_side == side)
        {
            return;
        }

        m_side = side;
        plano::Travel(Eye(side), 0.6f, plano::Move::Settle);
        lente::Punch(0.45f, 0.0f);
        Sfx::Play("view_open", -4.0f);
    }

    void PickCoil()
    {
        m_hover = -1;

        if (plano::Moving())
        {
            return;
        }

        const InputActions& input = InputService::Actions();
        float best = clickRadius;

        for (int coil = 0; coil < kCoils; ++coil)
        {
            float x = 0.0f;
            float y = 0.0f;

            if (!plano::Project(m_place[m_side][coil], x, y))
            {
                continue;
            }

            const float distance = std::hypot(input.CursorX() - x, input.CursorY() - y);

            if (distance < best)
            {
                best = distance;
                m_hover = coil;
            }
        }

        if (m_hover < 0 || !InputService::Actions().Pressed("ring_click"))
        {
            return;
        }

        if (m_charge < 1.0f || !m_rings[m_side].Dump(m_hover))
        {
            sfxfile::Play("beep_warn", -18.0f);
            return;
        }

        m_charge -= 1.0f;
        ++m_dumps;
        sfxfile::Play("cuchilla_abre", -4.0f);
        plano::Kick(1.6f);
    }

    void PaintOmen(float time, float left)
    {
        if (Views::Cinematic())
        {
            trazos::Bars(UiService::Frame(), 1.0f);
            return;
        }

        UiDrawList& ui = UiService::Frame();
        const SafeArea area = SafeArea::Get();
        const float x = (area.left + area.right) * 0.5f;
        const float y = area.top + 44.0f;
        const float full = m_deaths[0];
        const float pulse = 0.5f + 0.5f * std::cos(time / kBarSeconds * kTurn);
        trazos::Shade(ui, x, y + 14.0f, 340.0f, 46.0f, 1.2f);
        const UiColor hot = trazos::Mix(trazos::kGold, trazos::kEmber, time / full);

        for (int i = 0; i < kCoils; ++i)
        {
            const float along = (static_cast<float>(i) - 7.5f) / 16.0f;
            const bool alive = static_cast<float>(i) < left / full * static_cast<float>(kCoils);
            const float size = alive ? 5.0f + 2.0f * pulse : 1.0f;
            ui.AddRect(UiRect{std::floor(x + along * 150.0f), y - size * 0.5f, 2.0f, size}, trazos::Fade(alive ? hot : trazos::kAsh, 0.9f));
        }

        char text[64];
        std::snprintf(text, sizeof(text), "%.2f K", fase1::Temperature());
        trazos::TextCenter(ui, x, y + 8.0f, text, hot, 2);
        const std::string line = trazos::Typed(m_warm ? "THE MAGNETS ARE WARMING. BRING THE COLD BACK." : "THE BEAM HIT THE MAGNETS. THEY WILL NOT HOLD.", time - 1.5f);
        trazos::TextCenter(ui, x, y + 26.0f, line, trazos::Fade(trazos::kBone, 0.85f));
    }

    void PaintInside()
    {
        UiDrawList& ui = UiService::Frame();
        const float since = m_time - m_insideSince;
        trazos::Bars(ui, std::min(1.0f, since * 2.0f), 16.0f, 34.0f);

        if (!plano::Moving())
        {
            for (int coil = 0; coil < kCoils; ++coil)
            {
                PaintCoil(ui, coil);
            }
        }

        if (CursorInside())
        {
            PaintCharges(ui);
        }

        PaintRings(ui);
        PaintWords(ui, since);
    }

    void PaintCoil(UiDrawList& ui, int coil)
    {
        float x = 0.0f;
        float y = 0.0f;

        if (!plano::Project(m_place[m_side][coil], x, y))
        {
            return;
        }

        const AnilloDeBobinas& ring = m_rings[m_side];
        const CoilState state = ring.State(coil);
        const bool hovered = coil == m_hover;
        const bool danger = ring.InDanger(coil);
        const float beat = 0.5f + 0.5f * std::cos(finales::MusicTime() / kBarSeconds * 4.0f * kTurn);

        switch (state)
        {
        case CoilState::Cold:
            trazos::Bracket(ui, x, y, hovered ? 9.0f : 7.0f, 3.0f, trazos::Fade(trazos::kIce, hovered ? 1.0f : 0.8f));

            if (danger)
            {
                trazos::Bracket(ui, x, y, 9.0f + 3.0f * beat, 4.0f, trazos::Fade(trazos::kEmber, 0.55f + 0.45f * beat));
            }

            break;

        case CoilState::Arming:
            trazos::Arc(ui, x, y, 8.0f, m_time * 5.0f, m_time * 5.0f + 4.2f, trazos::kGold);
            break;

        case CoilState::Dumped:
            PaintBarrier(ui, x, y, ring.Wear(coil));
            break;

        case CoilState::Burned:
            ui.AddLine(x - 4.0f, y - 4.0f, x + 4.0f, y + 4.0f, trazos::Fade(trazos::kEmber, 0.8f), 1.0f);
            ui.AddLine(x - 4.0f, y + 4.0f, x + 4.0f, y - 4.0f, trazos::Fade(trazos::kEmber, 0.8f), 1.0f);
            break;
        }

        if (hovered)
        {
            PaintTag(ui, x, y, coil, state);
        }
    }

    void PaintBarrier(UiDrawList& ui, float x, float y, float wear)
    {
        const UiColor color = trazos::Mix(trazos::kMint, trazos::kEmber, wear);
        const float shake = wear > 0.0f ? wear * 1.6f * std::sin(m_time * 40.0f) : 0.0f;
        trazos::Arc(ui, x + shake, y, 7.0f, -1.5707963f, -1.5707963f + kTurn * (1.0f - wear), color);
        ui.AddRect(UiRect{std::floor(x + shake) - 1.0f, std::floor(y) - 1.0f, 2.0f, 2.0f}, color);
    }

    void PaintTag(UiDrawList& ui, float x, float y, int coil, CoilState state)
    {
        const float center = UiService::Width() * 0.5f;
        const float outward = x < center ? -1.0f : 1.0f;
        const float endX = x + outward * 34.0f;
        const float endY = y - 14.0f;
        std::string line;
        UiColor color = trazos::kIce;

        switch (state)
        {
        case CoilState::Cold:
            line = m_charge >= 1.0f ? "DUMP" : "NO CHARGE";
            color = m_charge >= 1.0f ? trazos::kIce : trazos::kAsh;
            break;

        case CoilState::Arming:
            line = "OPENING";
            color = trazos::kGold;
            break;

        case CoilState::Dumped:
            line = m_rings[m_side].Wear(coil) > 0.0f ? "RENEW" : "EMPTY";
            color = trazos::kMint;
            break;

        case CoilState::Burned:
            line = "GONE";
            color = trazos::kEmber;
            break;
        }

        trazos::Leader(ui, x + outward * 9.0f, y - 6.0f, endX, endY, trazos::Fade(color, 0.8f));
        const std::string name = "COIL " + Two(coil + 1);

        if (outward < 0.0f)
        {
            trazos::TextRight(ui, endX - 3.0f, endY - 8.0f, name, trazos::kBone);
            trazos::TextRight(ui, endX - 3.0f, endY + 1.0f, line, color);
            return;
        }

        trazos::Text(ui, endX + 3.0f, endY - 8.0f, name, trazos::kBone);
        trazos::Text(ui, endX + 3.0f, endY + 1.0f, line, color);
    }

    void PaintCharges(UiDrawList& ui)
    {
        const InputActions& input = InputService::Actions();
        const float x = input.CursorX();
        const float y = input.CursorY();
        const int total = maximumCharges;

        for (int i = 0; i < total; ++i)
        {
            const float slot = kTurn / static_cast<float>(total);
            const float from = -1.5707963f + slot * static_cast<float>(i) + 0.16f;
            const float fill = std::clamp(m_charge - static_cast<float>(i), 0.0f, 1.0f);
            const float length = slot - 0.32f;
            trazos::Arc(ui, x, y, 15.0f, from, from + length, trazos::Fade(trazos::kAsh, 0.35f));

            if (fill > 0.02f)
            {
                trazos::Arc(ui, x, y, 15.0f, from, from + length * fill, fill >= 1.0f ? trazos::kGold : trazos::Fade(trazos::kGold, 0.5f));
            }
        }
    }

    void PaintRings(UiDrawList& ui)
    {
        const SafeArea area = SafeArea::Get();
        const float middle = (area.left + area.right) * 0.5f;
        const float y = area.bottom - 17.0f;

        for (int side = 0; side < kSides; ++side)
        {
            const float x = middle + (side == 0 ? -34.0f : 34.0f);
            const bool here = side == m_side;

            for (int coil = 0; coil < kCoils; ++coil)
            {
                float px = 0.0f;
                float py = 0.0f;
                RingPoint(side, coil, px, py);
                const float size = here ? 2.0f : 1.0f;
                ui.AddRect(UiRect{std::floor(x + px * 12.0f), std::floor(y + py * 12.0f), size, size}, ColorOf(m_rings[side].State(coil)));
            }

            if (here)
            {
                trazos::Bracket(ui, x, y, 15.0f, 4.0f, trazos::Fade(trazos::kBone, 0.7f));
            }
        }

        trazos::TextCenter(ui, middle - 66.0f, y - 3.0f, "A", trazos::Fade(trazos::kBone, m_side == 1 ? 1.0f : 0.25f));
        trazos::TextCenter(ui, middle + 66.0f, y - 3.0f, "D", trazos::Fade(trazos::kBone, m_side == 0 ? 1.0f : 0.25f));
        const int spare = std::max(0, ColdCoils() - minimumCold);
        const UiColor color = spare > 5 ? trazos::kIce : trazos::kEmber;
        trazos::TextCenter(ui, middle, y - 7.0f, std::to_string(spare), color, 2);
    }

    void RingPoint(int side, int coil, float& x, float& y) const
    {
        const XMFLOAT3& place = m_place[side][coil];
        const float across = (place.z - 26.0f) / 13.0f;
        x = side == 0 ? across : -across;
        y = -(place.y + 4.5f) / 13.0f;
    }

    UiColor ColorOf(CoilState state) const
    {
        switch (state)
        {
        case CoilState::Cold:
            return trazos::kIce;

        case CoilState::Arming:
            return trazos::kGold;

        case CoilState::Dumped:
            return trazos::kMint;

        default:
            return trazos::kEmber;
        }
    }

    void PaintWords(UiDrawList& ui, float since)
    {
        const SafeArea area = SafeArea::Get();
        const float x = (area.left + area.right) * 0.5f;
        const float called = m_time - m_calloutAt;

        if (!m_callout.empty() && called < 2.6f)
        {
            const float fade = std::min(1.0f, (2.6f - called) * 2.0f);
            const std::string text = trazos::Scrambled(m_callout, 1.0f - called * 2.5f, m_time);
            trazos::TextCenter(ui, x, area.top + 52.0f, text, trazos::Fade(trazos::kEmber, fade), 2);
            return;
        }

        std::string line = "EMPTY THE COILS AHEAD OF THE FIRE";

        if (m_wallBroke)
        {
            line = "ONE EMPTY COIL MELTS. TWO HOLD.";
        }

        trazos::TextCenter(ui, x, area.top + 5.0f, trazos::Typed(line, since - 1.0f), trazos::Fade(trazos::kBone, 0.8f));
    }

    void Survive()
    {
        for (GameObject* lamp : m_fireLight)
        {
            if (lamp && lamp->light)
            {
                lamp->light->intensity = 0.0f;
            }
        }

        finales::Cancel(6.0f);
        finales::AllowQuench(false);
        Views::GoTo("Room");
        fase1::KickTemperature(-0.35f);
        sfxfile::Play("fase_lista", -4.0f);
        fase3::Notify("The fire has nowhere to go: " + std::to_string(ColdCoils()) + " coils saved", true);
        Clean();
        m_step = Step::Waiting;
    }

    void Clean()
    {
        for (auto& ring : m_dumped)
        {
            ring.fill(false);
        }

        m_callout.clear();
        m_hover = -1;
    }

    void LoseIt()
    {
        m_held = finales::MusicTime() - m_deaths[0];
        m_lostAt = m_time;
        m_callout = "LET IT GO";
        m_calloutAt = m_time;
        finales::PlayMusic(collapseMusic.Get(), musicVolume, false);
        ruina::Arm();
        plano::Travel(escena::Child(m_planes, "Los dos ojos"), 1.6f, plano::Move::Settle);
        plano::Follow(0.0f, 0.0f);
        lente::Punch(1.6f, 0.8f);
        Sfx::Play("implosion", -4.0f);
        Sfx::Play("metal_groan", -3.0f);
        m_nextBurn = 0.3f;
        m_step = Step::Falling;
    }

    void Falling(float deltaSeconds)
    {
        const float time = finales::MusicTime();

        while (time >= m_nextBurn && time < filmStart)
        {
            const int side = m_beat % 2;
            Burn(side, m_rings[side].Spread(), false);
            Views::Shake(0.02f, 0.4f);
            ++m_beat;
            m_nextBurn += 0.27f;
        }

        DriveBeams(time);
        MoveFireLights(deltaSeconds);
        UiDrawList& ui = UiService::Frame();
        trazos::Bars(ui, 1.0f);
        PaintWords(ui, m_time - m_lostAt);

        if (time < filmStart)
        {
            return;
        }

        for (int side = 0; side < kSides; ++side)
        {
            for (int coil = 0; coil < kCoils; ++coil)
            {
                finales::SetCoil(side, coil, finales::CoilLook::Burned);
            }
        }

        for (Snap& snap : m_snaps)
        {
            snap.coil = CoilToward(snap);
            finales::SetCoil(snap.side, snap.coil, finales::CoilLook::Alive);
        }

        m_snap = 0;
        m_burst = 0;
        m_lamp = 0;
        m_cue = 0;
        luces::TintAll(kFrost, 0.35f, 0.1f);
        luces::LevelAll(0.55f, 0.1f);
        luces::Tint("Pasillo_Largo", kFrost, 0.0f, 0.1f);
        luces::Level("Pasillo_Largo", 1.0f, 0.1f);
        luces::Level("Control", 0.30f, 0.1f);
        finales::SetMachineLight(0.35f);
        finales::StartFilm(m_shots);
        lente::Look still;
        still.contrast = 1.18f;
        still.saturation = 0.90f;
        still.bloom = 0.50f;
        lente::Go(still, 0.1f);
        m_step = Step::Film;
    }

    void Choke(fase4::Ride& ride, float time) const
    {
        for (size_t line = 0; line < kFailures.size(); ++line)
        {
            const Failure& failure = kFailures[line];
            ride.fail[line] = std::clamp((time - failure.at) / failure.seconds, 0.0f, 1.0f);
        }
    }

    void DriveBeams(float time)
    {
        const float since = time - burstStart;
        pared::Dominoes tiles;
        tiles.fall = since;
        pared::Show(tiles);
        fase4::Ride ride;
        ride.beats = time / kBeatSeconds;
        Choke(ride, time);

        if (since < 0.0f)
        {
            const float tear = std::clamp((time - tearAt) / (burstStart - tearAt), 0.0f, 1.0f);
            const float shake = std::min(1.0f, time * 0.4f);
            ride.drift = shake * 0.30f * std::sin(time * 4.3f) - 0.85f * tear * tear;
            ride.wide = 1.4f + 0.5f * tear;
            ride.core = 1.8f + 2.4f * tear;
            ride.power = 1.0f + 0.35f * tear;
            fase4::Take(ride);
            return;
        }

        const float left = std::clamp(1.0f - since / (beamDiesAt - burstStart), 0.0f, 1.0f);
        ride.since = since;
        ride.drift = -0.95f + 0.75f * std::min(1.0f, since * 0.35f);
        ride.wide = 0.8f + 0.6f * left;
        ride.core = 0.8f + 3.1f * std::exp(-0.5f * since);

        fase4::Take(ride);
    }

    void Film()
    {
        const float time = finales::MusicTime();

        trazos::Bars(UiService::Frame(), 1.0f);
        ChaseCapsules();
        DriveBeams(time);

        while (m_snap < static_cast<int>(kSnaps.size()) && time >= kSnapAt[m_snap] + 0.27f)
        {
            SnapCoil(m_snaps[m_snap]);
            ++m_snap;
        }

        while (m_burst < kCoils * kSides && time >= burstStart + burstEvery * static_cast<float>(m_burst))
        {
            BurstCoil(m_burst);
            ++m_burst;
        }

        DimFire(time);
        Cues(time);
        DropCorridor(time);

        if (time >= endAt || CinematicSkip::Active())
        {
            Finish();
        }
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

    void Cues(float time)
    {
        if (Reach(0, time, tearAt))
        {
            Sfx::Play("metal_groan", 0.0f);
            Views::Shake(0.05f, 2.2f);
            ruina::Tilt("Acelerador_Izq", {0.0f, 3.0f, -5.0f}, 2.0f);
        }

        if (Reach(1, time, burstStart))
        {
            Blast({-34.0f, -4.5f, 24.0f});
            ruina::Blow("Extremo_Izq", {-30.0f, -4.5f, 20.0f}, 24.0f, 0.95f);
            ruina::Blow("Acelerador_Izq", {-32.0f, -4.5f, 22.0f}, 15.0f, 0.6f);
        }

        if (Reach(2, time, secondBurstAt))
        {
            Blast({34.0f, -4.5f, 24.0f});
            ruina::Blow("Extremo_Der", {30.0f, -4.5f, 20.0f}, 26.0f, 0.95f);
            ruina::Blow("Acelerador_Der", {32.0f, -4.5f, 22.0f}, 16.0f, 0.65f);
            ruina::Blow("Inyector_", {0.0f, -4.5f, 26.0f}, 16.0f, 0.5f);
        }

        if (Reach(3, time, roomAt))
        {
            energia::Indoors(true);
            lente::Punch(1.8f, 1.2f);
            Views::Shake(0.06f, 2.0f);
            Sfx::Play("shockwave", -2.0f);
            ruina::Debris({0.0f, 0.3f, -2.4f}, 24, 4.0f, 0.09f);
            techos::Collapse("Control", "domino");
            energia::Cut();
        }

        if (Reach(4, time, ruinsAt))
        {
            finales::SetMachineLight(0.0f);
            energia::Indoors(false);
            techos::Hide();
            polvo::Clear();
            ruina::Slow(0.30f);
            ruina::Rain({-24.0f, 4.0f, 12.0f}, {24.0f, 18.0f, 36.0f}, 110, 0.9f);
            lente::Look ash;
            ash.contrast = 1.20f;
            ash.saturation = 0.85f;
            ash.temperature = -0.08f;
            ash.bloom = 0.7f;
            lente::Go(ash, 0.1f);
        }

        if (Reach(5, time, beamDiesAt))
        {
            Sfx::Play("implosion", -6.0f);
            lente::Punch(0.6f, 0.2f);
        }

        if (Reach(6, time, lastRoomAt))
        {
            luces::LevelAll(0.0f, 0.05f);
            finales::KillMachineLights();
            techos::Hush();
            techos::Rest("Control");
            energia::Indoors(true);
            SettleDust();
            ruina::Slow(1.0f);
            Sfx::Play("breaker_off", -1.0f);
        }

        if (Reach(7, time, lastScreenAt))
        {
            finales::SetBlackout();
            sfxfile::Play("interruptor_off", -3.0f);
        }
    }

    void SettleDust()
    {
        polvo::Clear();

        for (int i = 0; i < 18; ++i)
        {
            const float along = static_cast<float>(i) / 17.0f;
            const float side = 1.7f * std::sin(static_cast<float>(i) * 2.4f);
            polvo::Puff({side, -0.45f + 0.5f * along, -5.2f - 6.6f * along}, 2.1f, 0.30f, 11.0f);
        }
    }

    void Blast(const XMFLOAT3& at)
    {
        Sfx::Play("explosion", 0.0f);
        Sfx::Play("shockwave", -2.0f);
        Views::Shake(0.18f, 3.5f);
        lente::Punch(2.6f, 1.6f);
        lente::Look shock;
        shock.contrast = 1.12f;
        shock.saturation = 1.10f;
        shock.bloom = 1.0f;
        lente::Go(shock, 0.2f);
        ruina::Debris(at, 80, 24.0f, 1.0f);
    }

    int CoilToward(const Snap& snap) const
    {
        int best = 0;
        float bestMatch = -1000.0f;

        for (int coil = 0; coil < kCoils; ++coil)
        {
            const XMFLOAT3& at = m_place[snap.side][coil];
            const float match = (at.y + 4.5f) * snap.up + (at.z - 26.0f) * snap.along;

            if (match > bestMatch)
            {
                bestMatch = match;
                best = coil;
            }
        }

        return best;
    }

    void ChaseCapsules()
    {
        if (finales::MusicTime() >= burstStart)
        {
            return;
        }

        for (size_t i = 0; i < kSnaps.size(); ++i)
        {
            const std::string name = "Muere una bobina " + std::to_string(i + 1);
            FrameCapsule(escena::Child(m_shots, name), m_snaps[i].side, m_snaps[i].coil, snapDistance);
        }
    }

    void SnapCoil(const Snap& snap)
    {
        finales::SetCoil(snap.side, snap.coil, finales::CoilLook::Burned);
        pared::Push(snap.side == 0 ? -40.0f : 40.0f);
        Sparks::Burst(m_place[snap.side][snap.coil], 34, 4.0f, kFire);
        sfxfile::Play("crujido_termico_c", -3.0f);
        lente::Punch(0.35f, 0.10f);
    }

    void BurstCoil(int order)
    {
        const int side = order / kCoils;
        const int step = order % kCoils;
        const int start = (side == 0 ? firstCoil.Get() : secondCoil.Get()) - 1;
        const int coil = (std::clamp(start, 0, kCoils - 1) + step) % kCoils;
        finales::SetCoil(side, coil, finales::CoilLook::Bursting);
        Sparks::Burst(m_place[side][coil], 60, 14.0f, side == 0 ? kFrost : kFire);

        if (order % 4 == 0)
        {
            Sfx::Play("cryo_freeze", -7.0f);
        }
    }

    void DimFire(float time)
    {
        const float since = time - burstStart;

        for (GameObject* lamp : m_fireLight)
        {
            if (!lamp || !lamp->light)
            {
                continue;
            }

            if (since < 0.0f)
            {
                lamp->light->intensity = 2.4f + 0.4f * std::sin(m_time * 11.0f);
                continue;
            }

            lamp->light->intensity = 0.8f * std::max(0.0f, 1.0f - since / 24.0f) + 22.0f * std::exp(-0.6f * since);
        }
    }

    void DropCorridor(float time)
    {
        if (time >= corridorStart - corridorLead && time < ruinsAt)
        {
            techos::Collapse("PasilloLargo", "domino");
        }

        const int lamps = luces::Count("Pasillo_Largo");

        while (m_lamp < lamps && time >= corridorStart + corridorEvery * static_cast<float>(m_lamp))
        {
            const float x = 4.5f + 7.02f * static_cast<float>(m_lamp);
            techos::Focus("PasilloLargo");
            luces::Lamp("Pasillo_Largo", m_lamp, 0.0f, 0.03f);
            Sparks::Burst({x, 0.75f, -10.5f}, 40, 3.5f, kFire);
            Sfx::Play("breaker_off", -7.0f + static_cast<float>(m_lamp));
            Views::Shake(0.006f * static_cast<float>(m_lamp + 1), 0.4f);
            lente::Punch(0.18f, 0.0f);
            ++m_lamp;

            if (m_flare)
            {
                m_flare->transform.position[0] = x;
                m_flareLevel = 9.0f;
            }
        }

        if (m_flare && m_flare->light)
        {
            m_flareLevel *= 0.93f;
            m_flare->light->intensity = m_flareLevel;
        }
    }

    void Finish()
    {
        techos::Hush();
        polvo::Clear();
        finales::SetReport({
            "COILS LOST ........... " + std::to_string(kCoils * kSides),
            "COILS YOU EMPTIED .... " + std::to_string(m_dumps),
            "BEAM ................. ESCAPED",
            "TIME YOU HELD IT ..... " + std::to_string(static_cast<int>(m_held)) + " S"
        });
        finales::Complete("domino");
        m_step = Step::Over;
    }

    std::array<AnilloDeBobinas, kSides> m_rings;
    std::array<float, kCoils> m_deaths{};
    std::array<std::array<XMFLOAT3, kCoils>, kSides> m_place{};
    std::array<std::array<const GameObject*, kCoils>, kSides> m_capsules{};
    std::array<std::array<bool, kCoils>, kSides> m_dumped{};
    std::array<GameObject*, kSides> m_fireLight{};
    GameObject* m_shots = nullptr;
    GameObject* m_planes = nullptr;
    std::string m_callout;
    Step m_step = Step::Waiting;
    float m_time = 0.0f;
    float m_charge = 0.0f;
    float m_insideSince = 0.0f;
    float m_calloutAt = -10.0f;
    float m_lostAt = 0.0f;
    int m_beat = 0;
    int m_bar = -1;
    int m_side = 0;
    int m_hover = -1;
    int m_dumps = 0;
    int m_burst = 0;
    int m_snap = 0;
    std::array<Snap, 4> m_snaps = kSnaps;
    int m_cue = 0;
    GameObject* m_flare = nullptr;
    float m_flareLevel = 0.0f;
    float m_pull = 0.0f;
    float m_held = 0.0f;
    float m_nextBurn = 0.0f;
    int m_lamp = 0;
    int m_glimpse = 0;
    bool m_warned = false;
    bool m_warm = false;
    bool m_wallBroke = false;
};

STRACE_REGISTER_SCRIPT(FinalDomino)
