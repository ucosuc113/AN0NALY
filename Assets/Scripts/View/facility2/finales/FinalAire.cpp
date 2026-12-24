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

#include "../Fase3.h"
#include "../Fase4.h"

#include "../../../Services/CinematicSkip.h"
#include "../../../Services/GameFlow.h"
#include "../../../Services/SafeArea.h"
#include "../../../Services/Sfx.h"
#include "../../../Services/SfxFile.h"
#include "../../../Services/ViewTravel.h"
#include "../../../Services/Views.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Audio/AudioSources.h"
#include "Engine/Input/InputService.h"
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

constexpr float kTurn = 6.2831853f;
constexpr float kBeatSeconds = 0.8f;

struct Pace
{
    float from;
    float halfBreath;
};

struct Breath
{
    float level;
    bool inhale;
    float halfSeconds;
};

constexpr std::array<Pace, 4> kPaces =
{{
    {0.0f, 3.2f},
    {38.4f, 2.4f},
    {76.8f, 1.6f},
    {96.0f, 1.2f}
}};

const XMFLOAT3 kHelium{0.46f, 0.74f, 1.0f};
const XMFLOAT3 kFire{1.0f, 0.45f, 0.14f};

}

struct Failure
{
    float at;
    float seconds;
};

constexpr std::array<Failure, 8> kFailures =
{{
    {15.0f, 19.0f},
    {19.0f, 15.5f},
    {17.6f, 9.0f},
    {12.8f, 8.0f},
    {14.4f, 9.0f},
    {12.9f, 10.0f},
    {18.4f, 9.6f},
    {16.8f, 10.0f}
}};

class FinalAire : public IScript
{
public:
    TextField music{this, "music", "Assets/Audio/Instalacion2/Finales/Breathe Normally.ogg"};
    TextField lastMusic{this, "lastMusic", "Assets/Audio/Instalacion2/Finales/Breathe Normally - Last Breath.ogg"};
    FloatField musicVolume{this, "musicVolume", -8.0f};
    FloatField lastVolume{this, "lastVolume", -5.0f};
    FloatField tolerance{this, "tolerance", 0.20f};
    FloatField airGain{this, "airGain", 0.045f};
    FloatField airLoss{this, "airLoss", 0.085f};
    FloatField startAir{this, "startAir", 0.80f};
    FloatField learnSeconds{this, "learnSeconds", 9.0f};
    FloatField ventsOpenAt{this, "ventsOpenAt", 102.4f};
    FloatField mistDepth{this, "mistDepth", 135.0f};
    FloatField fallAt{this, "fallAt", 2.4f};
    FloatField lastBeatAt{this, "lastBeatAt", 6.4f};
    FloatField blastAt{this, "blastAt", 12.8f};
    FloatField secondBlastAt{this, "secondBlastAt", 16.0f};
    FloatField roomAt{this, "roomAt", 19.2f};
    FloatField corridorAt{this, "corridorAt", 24.0f};
    FloatField corridorEvery{this, "corridorEvery", 0.28f};
    FloatField ruinsAt{this, "ruinsAt", 28.0f};
    FloatField silenceAt{this, "silenceAt", 33.6f};
    FloatField endAt{this, "endAt", 37.6f};

    void OnStart() override
    {
        InputActions& input = InputService::Actions();
        input.BindKey("breathe", Key::Space);
        input.BindMouseButton("breathe", MouseButton::Left);
        m_shots = escena::Child(gameObject, "Tomas");
        m_planes = escena::Child(gameObject, "Planos");
        m_hiss = escena::Child(gameObject, "Siseo");
        m_fire = escena::Child(gameObject, "Luz del fuego");
        escena::Show(m_shots, false);
        escena::Show(m_planes, false);
    }

    void OnDestroy() override
    {
        Muffle(0.0f, 0.1f);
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
            Wait();
            break;

        case Step::Breathing:
            Breathing(deltaSeconds);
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
        Breathing,
        Film,
        Over
    };

    void Wait()
    {
        if (view_travel::Busy() || !finales::TakeFlood())
        {
            return;
        }

        if (!finales::Begin(finales::Kind::ThinAir, music.Get(), musicVolume))
        {
            return;
        }

        m_air = startAir;
        m_lungs = 0.0f;
        m_match = 0.0f;
        m_best = 0.0f;
        m_beat = -1;
        m_breaths = 0;
        m_wasInhale = false;
        finales::LockViews(true);
        plano::Open();
        plano::Cut(escena::Child(m_planes, "Asiento"));
        plano::Travel(escena::Child(m_planes, "Asiento cerca"), ventsOpenAt, plano::Move::Steady);
        lente::Open();
        lente::Punch(1.4f, 0.8f);
        Sfx::Play("cryo_freeze", -3.0f);
        sfxfile::Play("valvula_abre", -2.0f);
        Views::Shake(0.014f, 1.1f);
        luces::TintAll(kHelium, 0.55f, 6.0f);

        if (m_hiss)
        {
            AudioSources::Play(*m_hiss);
        }

        m_step = Step::Breathing;
    }

    Breath GuideAt(float time) const
    {
        float start = 0.0f;
        float half = kPaces[0].halfBreath;

        for (const Pace& pace : kPaces)
        {
            if (time >= pace.from)
            {
                start = pace.from;
                half = pace.halfBreath;
            }
        }

        const float turn = (time - start) / (2.0f * half);
        const float along = turn - std::floor(turn);
        const bool inhale = along < 0.5f;
        return {inhale ? along * 2.0f : 2.0f - along * 2.0f, inhale, half};
    }

    void Breathing(float deltaSeconds)
    {
        const float time = finales::MusicTime();
        const Breath guide = GuideAt(time);
        const bool holding = InputService::Actions().Held("breathe");
        const float speed = 1.06f / guide.halfSeconds;
        m_lungs = std::clamp(m_lungs + (holding ? speed : -speed) * deltaSeconds, 0.0f, 1.0f);

        const float error = std::fabs(m_lungs - guide.level);
        const bool together = error <= tolerance;
        const float ease = 1.0f - std::exp(-5.0f * deltaSeconds);
        m_match += ((together ? 1.0f : 0.0f) - m_match) * ease;

        if (together)
        {
            m_air = std::min(1.0f, m_air + airGain * deltaSeconds);
            m_best += deltaSeconds;
        }
        else if (time > learnSeconds)
        {
            m_air -= airLoss * std::min(1.0f, 0.4f + error) * deltaSeconds;
        }

        if (guide.inhale && !m_wasInhale)
        {
            ++m_breaths;
        }

        m_wasInhale = guide.inhale;
        const float faint = 1.0f - std::clamp(m_air, 0.0f, 1.0f);
        Heart(time, faint);
        Shine(time, faint);
        LightLung(guide, faint);
        PaintBreath(guide, faint);

        if (m_air <= 0.0f)
        {
            Collapse();
            return;
        }

        if (time >= ventsOpenAt)
        {
            Survive();
        }
    }

    void Heart(float time, float faint)
    {
        const int beat = static_cast<int>(time / kBeatSeconds);

        if (beat == m_beat)
        {
            return;
        }

        m_beat = beat;
        lente::Punch(0.10f + 0.35f * faint, 0.0f);
        luces::Pulse(0.25f + 0.4f * faint);

        if (faint > 0.55f)
        {
            Views::Shake(0.004f * faint, 0.5f);
        }

        if (faint > 0.45f && beat % 4 == 0)
        {
            Sfx::Play("metal_groan", -16.0f + 8.0f * faint);
        }
    }

    void Shine(float time, float faint)
    {
        lente::Look look;
        look.exposure = -0.45f * faint;
        look.saturation = 1.0f - 0.65f * faint;
        look.contrast = 1.0f + 0.18f * faint;
        look.temperature = -0.06f - 0.12f * faint;
        look.bloom = 0.35f + 0.60f * faint;
        look.warp = 0.02f + 0.35f * faint * faint;
        lente::Go(look, 0.0f);
        plano::Breathe(0.01f + 0.05f * faint, 0.4f + 7.0f * faint * faint);

        fase4::Ride ride;
        ride.beats = time / kBeatSeconds;
        ride.drift = faint * 0.55f * std::sin(time * 0.9f) * std::sin(time * 0.37f + 0.6f);
        ride.wide = 1.0f + 0.75f * faint;
        ride.core = 1.0f + 0.9f * faint;
        fase4::Take(ride);
    }

    void LightLung(const Breath& guide, float faint)
    {
        pared::Lung lung;
        lung.own = m_lungs;
        lung.guide = guide.level;
        lung.match = m_match;
        lung.faint = faint;
        pared::Show(lung);
    }

    void LightLastBreath(float time)
    {
        const float open = std::clamp(time / lastBeatAt, 0.0f, 1.0f);
        const float flutter = 0.5f + 0.5f * std::sin(time * 3.9f);
        pared::Lung lung;
        lung.own = open + (1.0f - open) * 0.6f * flutter;
        lung.match = open;
        lung.guideLight = 0.0f;
        lung.death = std::clamp((time - blastAt) / 12.0f, 0.0f, 1.0f);
        pared::Show(lung);
    }

    void PaintBreath(const Breath& guide, float faint)
    {
        UiDrawList& ui = UiService::Frame();
        const SafeArea area = SafeArea::Get();
        const float middle = (area.left + area.right) * 0.5f;
        const float center = (area.top + area.bottom) * 0.5f + 6.0f;
        const float appear = std::min(1.0f, finales::MusicTime() / 2.0f);
        const float shiver = faint > 0.4f ? (faint - 0.4f) * 3.0f : 0.0f;
        const float x = middle + shiver * std::sin(m_time * 23.0f);
        const float y = center + shiver * std::sin(m_time * 19.0f);
        const UiColor calm = trazos::Mix(trazos::kEmber, trazos::kIce, m_match);
        const float guideRadius = 24.0f + 40.0f * guide.level;
        const float ownRadius = 24.0f + 40.0f * m_lungs;

        m_mist += ((0.22f + 0.78f * faint) - m_mist) * 0.012f;
        trazos::Mist(ui, mistDepth * m_mist, m_time, 1.0f);
        trazos::Vignette(ui, 0.15f + 0.45f * faint);
        trazos::Bars(ui, appear, 14.0f, 26.0f);

        for (int i = 0; i < 7; ++i)
        {
            const float inside = ownRadius - 2.0f - static_cast<float>(i) * 3.0f;

            if (inside > 3.0f)
            {
                trazos::Arc(ui, x, y, inside, 0.0f, kTurn, trazos::Fade(calm, appear * (0.26f - 0.034f * static_cast<float>(i))));
            }
        }

        trazos::Arc(ui, x, y, ownRadius, 0.0f, kTurn, trazos::Fade(calm, appear), 2.0f);
        const float roll = m_time * 0.15f;
        trazos::Arc(ui, x, y, guideRadius + 2.0f, 0.0f, kTurn, trazos::Fade(trazos::kGold, 0.9f * appear), 2.0f);

        for (int i = 0; i < 48; ++i)
        {
            const float angle = roll + kTurn * static_cast<float>(i) / 48.0f;
            const float inner = guideRadius + 5.0f;
            const float outer = inner + (i % 4 == 0 ? 5.0f : 2.0f);
            const float c = std::cos(angle);
            const float s = std::sin(angle);
            ui.AddLine(x + c * inner, y + s * inner, x + c * outer, y + s * outer, trazos::Fade(trazos::kBone, appear * 0.85f), 1.0f);
        }

        const float top = -1.5707963f;
        trazos::Arc(ui, x, y, 76.0f, top, top + kTurn, trazos::Fade(trazos::kAsh, 0.18f * appear));
        const UiColor airColor = trazos::Mix(trazos::kIce, trazos::kEmber, faint);
        trazos::Arc(ui, x, y, 76.0f, top, top + kTurn * std::max(0.0f, m_air), trazos::Fade(airColor, appear), 2.0f);

        const std::string word = guide.inhale ? "BREATHE IN" : "BREATHE OUT";
        const std::string text = trazos::Scrambled(word, 0.55f * faint * faint, m_time);
        trazos::TextCenter(ui, middle, area.bottom - 18.0f, text, trazos::Fade(guide.inhale ? trazos::kBone : trazos::kIce, appear));

        if (finales::MusicTime() < learnSeconds + 4.0f)
        {
            const std::string how = guide.inhale ? "HOLD THE MOUSE WHILE THE RING GROWS" : "LET GO WHILE IT SHRINKS";
            trazos::TextCenter(ui, middle, area.top + 3.0f, how, trazos::Fade(trazos::kGold, appear));
        }
    }

    void Survive()
    {
        StopHiss();
        finales::Cancel(5.0f);
        luces::Pulse(1.2f);
        Sfx::Play("lights_boom", -8.0f);
        sfxfile::Play("fase_lista", -4.0f);
        fase3::Notify("The vents opened. You kept breathing.", true);
        m_step = Step::Waiting;
    }

    void StopHiss()
    {
        if (m_hiss)
        {
            AudioSources::Stop(*m_hiss);
        }
    }

    void Muffle(float cutoff, float seconds)
    {
        AudioService::SetBusLowPass(AudioBus::Sfx, cutoff, seconds);
    }

    void Collapse()
    {
        finales::PlayMusic(lastMusic.Get(), lastVolume, false);
        finales::StartFilm(m_shots);
        ruina::Arm();
        Muffle(520.0f, 1.5f);
        lente::Look dizzy;
        dizzy.exposure = -0.25f;
        dizzy.saturation = 0.55f;
        dizzy.contrast = 1.12f;
        dizzy.temperature = -0.16f;
        dizzy.bloom = 0.9f;
        dizzy.warp = 0.35f;
        lente::Go(dizzy, 2.0f);
        lente::Punch(1.6f, 0.4f);
        m_cue = 0;
        m_lamp = 0;
        m_step = Step::Film;
    }

    void Film()
    {
        const float time = finales::MusicTime();

        if (time < lastBeatAt)
        {
            Faint(time);
        }

        trazos::Bars(UiService::Frame(), std::min(1.0f, time));

        DriveBeams(time);
        LightLastBreath(time);
        Cues(time);
        BurnCorridor(time);

        if (time >= endAt || CinematicSkip::Active())
        {
            Finish();
        }
    }

    void Faint(float time)
    {
        UiDrawList& ui = UiService::Frame();
        const float blink = std::pow(std::fabs(std::sin(time * 1.47f + 0.9f)), 0.4f);
        const float close = std::clamp((time - lastBeatAt + 1.1f) / 0.9f, 0.0f, 1.0f);
        trazos::Mist(ui, mistDepth * (1.0f + 0.5f * time / lastBeatAt), m_time, 1.0f);
        trazos::Vignette(ui, 0.15f + 0.7f * (1.0f - blink) + 1.2f * close);
        ui.AddRect(UiRect{0.0f, 0.0f, UiService::Width(), UiService::Height()}, UiColor{0.0f, 0.0f, 0.0f, close});

        if (time > fallAt && !m_fell)
        {
            m_fell = true;
            Views::Shake(0.05f, 0.7f);
            Sfx::Play("implosion", -6.0f);
        }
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
        const float swell = std::clamp((time - lastBeatAt) / (blastAt - lastBeatAt), 0.0f, 1.0f);
        const float since = time - blastAt;
        fase4::Ride ride;
        ride.beats = time / kBeatSeconds;
        Choke(ride, time);

        if (since < 0.0f)
        {
            ride.wide = 1.3f + 0.8f * swell;
            ride.core = 1.4f + 3.2f * swell * swell;
            ride.drift = 0.42f * swell * std::sin(time * 5.0f);
            ride.power = 1.0f + 0.4f * swell;
            fase4::Take(ride);
            return;
        }

        const float left = std::clamp(1.0f - since / 11.0f, 0.0f, 1.0f);
        ride.since = since * 0.55f;
        ride.power = 0.4f + 0.8f * left;
        ride.core = 0.4f + 3.8f * std::exp(-0.35f * since);
        ride.wide = 1.2f;
        ride.drift = std::min(1.15f, 0.22f * since);

        fase4::Take(ride);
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
        if (Reach(0, time, lastBeatAt))
        {
            StopHiss();
            lente::Look gas;
            gas.contrast = 1.10f;
            gas.saturation = 1.15f;
            gas.temperature = -0.14f;
            gas.bloom = 0.85f;
            gas.warp = 0.08f;
            lente::Go(gas, 0.1f);
        }

        if (Reach(1, time, blastAt))
        {
            Blast({0.0f, -4.5f, 26.0f}, 19.0f);
            ruina::Slow(0.42f);
            ruina::Blow("Extremo_Izq", {-30.0f, -4.5f, 22.0f}, 17.0f, 0.85f);
            ruina::Blow("Acelerador_Izq", {-30.0f, -4.5f, 22.0f}, 11.0f, 0.55f);
            ruina::Blow("Inyector_Cenital", {0.0f, 12.0f, 26.0f}, 12.0f, 0.5f);
        }

        if (Reach(2, time, secondBlastAt))
        {
            Blast({34.0f, -4.5f, 24.0f}, 16.0f);
            ruina::Blow("Extremo_Der", {30.0f, -4.5f, 22.0f}, 18.0f, 0.9f);
            ruina::Blow("Acelerador_Der", {30.0f, -4.5f, 22.0f}, 12.0f, 0.6f);
            ruina::Blow("Inyector_", {0.0f, -4.5f, 26.0f}, 13.0f, 0.55f);
        }

        if (Reach(3, time, roomAt))
        {
            energia::Indoors(true);
            lente::Punch(2.0f, 1.1f);
            Views::Shake(0.05f, 3.5f);
            Sfx::Play("explosion", -2.0f);
            ruina::Slow(0.5f);
            ruina::Debris({0.0f, 0.2f, -2.4f}, 24, 4.0f, 0.09f);
            luces::TintAll(kFire, 0.8f, 0.2f);
            luces::Flicker("Control", 0.9f);
            luces::Level("Control", 0.35f, 0.1f);
        }

        if (Reach(4, time, roomAt + 0.7f))
        {
            techos::Collapse("Control");
            energia::Cut();
            Views::Shake(0.04f, 2.0f);
        }

        if (Reach(5, time, corridorAt))
        {
            ruina::Slow(1.0f);
            techos::Hush();
            polvo::Clear();
            techos::Collapse("PasilloLargo");
            techos::Focus("PasilloLargo");
            Sfx::Play("shockwave", -3.0f);
            lente::Punch(0.8f, 0.3f);
        }

        if (Reach(7, time, silenceAt))
        {
            finales::KillMachineLights();
            techos::Hush();
            techos::Rest("Control");
            energia::Indoors(true);
            SettleDust();
            Sfx::Play("breaker_off", -3.0f);
        }

        if (Reach(6, time, ruinsAt))
        {
            energia::Indoors(false);
            techos::Hide();
            polvo::Clear();
            finales::SetMachineLight(0.0f);
            luces::LevelAll(0.0f, 0.1f);
            ruina::Slow(0.22f);
            ruina::Debris({-6.0f, 4.0f, 24.0f}, 60, 5.0f, 0.9f);
            ruina::Rain({-22.0f, 6.0f, 14.0f}, {22.0f, 16.0f, 34.0f}, 70, 0.8f);
            lente::Look ash;
            ash.saturation = 0.45f;
            ash.contrast = 1.18f;
            ash.temperature = -0.12f;
            ash.bloom = 0.5f;
            lente::Go(ash, 0.1f);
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

    void Blast(const XMFLOAT3& at, float force)
    {
        Sfx::Play("explosion", 0.0f);
        Sfx::Play("shockwave", -2.0f);
        Sfx::Play("metal_groan", -4.0f);
        Views::Shake(0.16f, 4.0f);
        lente::Punch(2.4f, 1.5f);
        ruina::Debris(at, 70, force, 0.9f);
    }

    void BurnCorridor(float time)
    {
        const int lamps = luces::Count("Pasillo_Largo");

        while (m_lamp < lamps && time >= corridorAt + 0.3f + corridorEvery * static_cast<float>(m_lamp))
        {
            const float x = 4.5f + 7.02f * static_cast<float>(m_lamp);
            luces::Lamp("Pasillo_Largo", m_lamp, 0.0f, 0.03f);
            Sfx::Play("breaker_off", -4.0f);
            Views::Shake(0.012f * static_cast<float>(m_lamp + 1), 0.6f);
            ++m_lamp;
        }

        if (!m_fire || !m_fire->light)
        {
            return;
        }

        const float along = (time - corridorAt - 0.3f) / (corridorEvery * 8.0f);

        if (along < 0.0f || along > 1.25f)
        {
            m_fire->light->intensity = 0.0f;
            return;
        }

        m_fire->transform.position[0] = -4.0f + 60.0f * along;
        m_fire->light->intensity = 1.2f + 1.8f * along * along;
    }

    void Finish()
    {
        Muffle(0.0f, 1.0f);
        techos::Hush();
        polvo::Clear();
        finales::SetReport({
            "OPERATOR ............. UNCONSCIOUS",
            "BREATHS COUNTED ...... " + std::to_string(m_breaths),
            "SECONDS IN RHYTHM .... " + std::to_string(static_cast<int>(m_best)),
            "FACILITY ............. LOST"
        });
        finales::Complete("thin_air");
        m_step = Step::Over;
    }

    GameObject* m_shots = nullptr;
    GameObject* m_planes = nullptr;
    GameObject* m_hiss = nullptr;
    GameObject* m_fire = nullptr;
    Step m_step = Step::Waiting;
    float m_time = 0.0f;
    float m_air = 1.0f;
    float m_lungs = 0.0f;
    float m_match = 0.0f;
    float m_best = 0.0f;
    float m_mist = 0.0f;
    int m_beat = -1;
    int m_breaths = 0;
    int m_cue = 0;
    int m_lamp = 0;
    bool m_wasInhale = false;
    bool m_fell = false;
};

STRACE_REGISTER_SCRIPT(FinalAire)
