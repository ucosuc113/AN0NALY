// Un emisor de laser: sale de la pared, se traba y se enciende. Port de
// `Proyectos godot/AN0MALY/scripts/laser_emitter.gd`.
//
// QUE SE PORTA Y QUE NO, Y POR QUE
//
// El original son 809 lineas y la mayor parte es el PLASMA: el nucleo, la bola
// de la recamara con su halo, las tiras, el cristal y el haz, cada uno con sus
// parametros animados y distintos en cada emisor. Hasta el 29 de septiembre no
// se podia portar: el motor no tenia material por submalla (el nucleo es UNA
// parte del cuerpo) ni por instancia (los siete comparten material y en la fase
// 1 se encienden escalonados, cada uno a su nivel).
//
// Con los dos paquetes, el plasma entra asi:
//
//   - La ESCENA dice que material lleva cada parte del cuerpo, por nombre
//     (`submeshMaterials`): `Material.001` el nucleo, `Material.008` las
//     tiras, `Material.012` el cristal. Es dato, se ve en el Inspector.
//   - Este script pide la COPIA de cada uno para este emisor
//     (`SceneService::UniqueMaterial`) y le escribe sus colores - azul los
//     laterales, morado los diagonales - y su estado cada frame.
//   - La bola y el halo son dos esferas que se crean dentro de la recamara al
//     arrancar, como en el original.
//
// Lo que sigue sin portar: las chispas y el vapor (particulas, M7).
//
// LOS SONIDOS, desde el sintetizador (Services/Sfx), en los mismos puntos que
// el original. El zumbido del plasma alla es un `AudioStreamPlayer3D`: suena
// fuerte cerca de cada emisor y se apaga con la distancia. El motor no tiene
// audio posicional, asi que aqui son siete bucles iguales en estereo, y por
// eso mucho mas bajos (-22 dB en vez de -8): siete a -8 sin distancia que los
// atenue son un zumbido de +8 dB tapando la musica.

// LA LUZ ESTABA AHI Y NADIE LA TOCABA (R5)
//
// Este archivo decia que "el emisor no trae luz propia en la escena
// convertida", y era falso: cada uno tiene `Inferior/OmniLight3D`, alcance 17
// cm, que es el resplandor del cabezal. Lo que pasaba es que se buscaba solo
// entre los hijos DIRECTOS del emisor y la luz es una nieta, asi que el gancho
// `SetLight` era un no-op y las siete luces se quedaban encendidas a 1,0 desde
// que cargaba la escena - incluso con el emisor escondido dentro de la pared,
// gastando seis baldosas de atlas de sombra cada una.
//
// Se noto al portar la fase 2, porque esa cinematica le pide a los emisores
// justo lo que una luz puede hacer: subir en cada bombo (`pulse`), quedarse
// alto en el climax (`set_beam`) y bajar cuando la direccion de luces quiere
// que resalte el escudo (`set_light_scale`). Ahora esos cuatro verbos son esta
// luz, y de ahi que valga la pena decir que no es un sustituto del plasma sino
// la otra mitad de lo que el plasma hacia: iluminar.
//
// LAS PIEZAS Y COMO SE MUEVEN
//
// Cada emisor tiene cuatro hijos con nombre: `Inferior` y `AnilloRotacion` son
// el CUERPO, `Guiadores` y `Lanzador` el CABEZAL. El cuerpo y el cabezal se
// desplazan por separado sobre el eje Y LOCAL del emisor - el mismo eje sobre
// el que esta construida la malla - y los anillos giran sobre el.
//
// Los desplazamientos van en unidades LOCALES, no en metros: el emisor esta
// escalado (0,13 a 0,17), asi que una medida en metros se divide por esa escala
// antes de escribirla. Sin eso, un emisor sale siete veces mas lejos de lo que
// deberia y el mas chico se pasa mas que el mas grande.

#include "../Services/Lasers.h"
#include "../Services/MeshPoints.h"
#include "../Services/Sfx.h"
#include "../Services/Sparks.h"
#include "Engine/Gameplay/GameTime.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Rendering/Material.h"
#include "Engine/Rendering/MeshCache.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

// Los numeros del original (sus @export).
constexpr float kHeadTravel = 0.12f;  // metros
constexpr float kRiseTime = 2.1f;     // segundos
constexpr float kSpinSpeed = 9.0f;    // rad/s
constexpr float kOvershoot = 0.025f;  // metros
constexpr float kAnticipation = 0.03f; // metros

// --- El plasma (sus @export) ------------------------------------------------

// Que parte del cuerpo es que, por el NOMBRE del material con el que el artista
// la pinto. Es lo que empareja el original (`core_material`, `glass_material`,
// `strip_material`) y lo que dicen los overrides de la escena.
constexpr const char* kCoreMaterial = "Material.001";
constexpr const char* kGlassMaterial = "Material.012";
constexpr const char* kStripMaterial = "Material.008";

// La bola y el halo, respecto del radio de la recamara.
constexpr float kBallSize = 0.55f;
constexpr float kHaloSize = 0.95f;

// El brillo de las tiras encendidas: emisivo = color * esto.
constexpr float kStripEnergy = 2.5f;

// La luz del cabezal, como la deja `_setup_light`: en el centro de la recamara,
// con el alcance en METROS del mundo (el motor no lo escala con el nodo).
constexpr float kLightRange = 1.6f;
constexpr float kLightAttenuation = 1.6f;

// Los colores. Los laterales usan los de serie del script y los diagonales los
// que les pone la escena del original, que son los mismos cuatro en los cuatro.
struct PlasmaColors {
    DirectX::XMFLOAT3 deep, mid, hot, light;
};
constexpr PlasmaColors kLateralColors{{0.04f, 0.16f, 0.62f}, {0.12f, 0.58f, 1.0f},
                                      {0.8f, 0.96f, 1.0f}, {0.32f, 0.62f, 1.0f}};
constexpr PlasmaColors kDiagonalColors{{0.25f, 0.04f, 0.55f}, {0.68f, 0.28f, 1.0f},
                                       {0.97f, 0.86f, 1.0f}, {0.72f, 0.38f, 1.0f}};

// El encendido de las tiras: tirones de tubo antes de quedar fijas. Cada par es
// (nivel, cuanto se queda). Arranca 0,9 s despues de que empieza a llenarse el
// nucleo, que es cuando el plasma ya va por la mitad.
constexpr float kStripDelay = 0.9f;
constexpr float kStripSteps[][2] = {{0.0f, 0.08f}, {0.6f, 0.05f}, {0.1f, 0.06f},
                                    {0.9f, 0.05f}, {0.3f, 0.1f},  {1.0f, 0.0f}};

// Lo que tarda el nucleo en llenarse.
constexpr float kFillTime = 1.5f;

// El haz: su radio en metros, y cuanto mas brilla con un golpe (`pulse`).
constexpr float kBeamRadius = 0.035f;
constexpr float kBeamPulseBoost = 1.5f;
constexpr float kBeamPulseSpeed = 6.0f;

DirectX::XMFLOAT3 Lerp3(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

DirectX::XMFLOAT4 WithW(const DirectX::XMFLOAT3& v, float w = 0.0f) { return {v.x, v.y, v.z, w}; }

constexpr const char* kBodyParts[] = {"Inferior", "AnilloRotacion"};
constexpr const char* kHeadParts[] = {"Guiadores", "Lanzador"};

// Cuanto decae un golpe de `Pulse`, por segundo. Es el mismo orden que el
// destello del escudo (2,2): los dos son el mismo golpe visto en dos sitios, y
// que decaigan a ritmos distintos se lee como que uno de los dos va tarde.
constexpr float kPulseDecay = 2.6f;

// Cuanto empuja un golpe a los anillos, en rad/s por unidad de golpe. Un `pulse`
// de 1,0 los acelera un tercio de su velocidad de regimen.
constexpr float kPulseSpin = 3.0f;

GameObject* ChildNamed(GameObject& node, const std::string& name) {
    for (const auto& child : node.children) {
        if (child && child->name == name) return child.get();
    }
    return nullptr;
}

// La primera luz del subarbol de un emisor. Se busca POR SER UNA LUZ y no por
// nombre ("OmniLight3D", que es como la dejo el convertidor de Godot): el
// nombre es un detalle de la herramienta que la trajo y renombrarla en el
// Editor es un cambio legitimo, mientras que "el emisor tiene una luz" es de la
// pieza. Buscarla por nombre entre los hijos directos es exactamente el error
// que la dejo sin usar durante R4 - es una NIETA, cuelga de `Inferior`.
GameObject* FirstLightIn(GameObject& node) {
    for (const auto& child : node.children) {
        if (!child) continue;
        if (child->light.has_value()) return child.get();
        if (GameObject* found = FirstLightIn(*child)) return found;
    }
    return nullptr;
}

} // namespace

class LaserEmitter : public IScript, public Laser {
public:
    void OnStart() override {
        for (const char* name : kBodyParts) {
            if (GameObject* part = ChildNamed(*gameObject, name)) m_body.push_back(part);
        }
        for (const char* name : kHeadParts) {
            if (GameObject* part = ChildNamed(*gameObject, name)) m_head.push_back(part);
        }
        if (m_body.empty() || m_head.empty()) {
            Log::Error(L"[r4] " + Utf8ToWide(gameObject->name) +
                       L": faltan piezas (Inferior/AnilloRotacion/Guiadores/Lanzador)");
            return;
        }

        // La escala del emisor convierte metros a unidades locales. Se toma la
        // del eje Y porque es el eje sobre el que todo esto se mueve.
        m_unit = gameObject->transform.scale[1];
        if (std::fabs(m_unit) < 1e-6f) m_unit = 1.0f;

        for (GameObject* part : m_body) m_bodyRest.push_back(part->transform.position[1]);
        for (GameObject* part : m_head) m_headRest.push_back(part->transform.position[1]);
        for (GameObject* part : m_body) m_restXZ[part] = {part->transform.position[0], part->transform.position[2]};
        for (GameObject* part : m_head) m_restXZ[part] = {part->transform.position[0], part->transform.position[2]};

        // Cuanto hay que meterlo en la pared para que no se vea: el largo del
        // cuerpo, medido de la malla. En Godot sale del agujero de la pared
        // (`_find_hole`), que ademas lo centra; aqui alcanza con esconderlo
        // entero, porque lo que se mira es que SALGA.
        m_retract = BodyLengthMeters() / m_unit;

        // La luz del cabezal, y su intensidad de la escena como techo: lo que
        // el juego mueve es un FACTOR sobre ella, para que ajustarla siga
        // haciendose en el Editor y no aqui.
        m_light = FirstLightIn(*gameObject);
        if (m_light && m_light->light) {
            m_lightBase = m_light->light->intensity;
            m_lightColorBase = m_light->light->color;
            // Una luz que la escena dejo en cero no se puede escalar a nada, y
            // el sintoma seria un emisor que enciende y no ilumina. Se toma 1,0,
            // que es lo que tienen los siete de AN0MALY.
            if (m_lightBase <= 0.0f) m_lightBase = 1.0f;
        } else {
            Log::Warn(L"[r5] " + Utf8ToWide(gameObject->name) + L": sin luz de cabezal");
        }

        SetupPlasma();

        HideRetracted();
        Lasers::Register(this, Kind());
        Log::Info(L"[r4] emisor " + Utf8ToWide(gameObject->name) + L" listo (retraccion " +
                  std::to_wstring(m_retract) + L" unidades locales)");
    }

    void OnDestroy() override {
        Lasers::Unregister(this);
        // Las piezas vuelven a su sitio: una corrutina que muere a mitad de la
        // subida dejaria el emisor medio salido en la escena guardada.
        for (size_t i = 0; i < m_body.size(); ++i) m_body[i]->transform.position[1] = m_bodyRest[i];
        for (size_t i = 0; i < m_head.size(); ++i) m_head[i]->transform.position[1] = m_headRest[i];
        for (auto& [part, xz] : m_restXZ) {
            part->transform.position[0] = xz.first;
            part->transform.position[2] = xz.second;
            part->active = true;
        }
        gameObject->active = true;
        for (GameObject* part : m_body) part->transform.rotation[1] = 0.0f;
        for (GameObject* part : m_head) part->transform.rotation[1] = 0.0f;
        // Y la luz a como estaba en la escena, por lo mismo: el Editor guarda
        // el arbol que quede, y un emisor apagado en el archivo es un emisor
        // que no se ve en la vista de edicion.
        if (m_light && m_light->light) {
            m_light->light->intensity = m_lightBase;
            m_light->light->color = m_sceneLight.color;
            m_light->light->range = m_sceneLight.range;
            m_light->light->attenuation = m_sceneLight.attenuation;
            m_light->light->castsShadows = m_sceneLight.castsShadows;
        }

        // Las dos esferas de la recamara las creo este script, y se van con el.
        // Si se quedaran, un segundo Play dentro del mismo Editor encontraria
        // la bola del primero y crearia otra encima.
        if (m_inferior) {
            auto& kids = m_inferior->children;
            kids.erase(std::remove_if(kids.begin(), kids.end(),
                                      [this](const std::unique_ptr<GameObject>& c) {
                                          return c.get() == m_ballNode || c.get() == m_haloNode;
                                      }),
                       kids.end());
        }
        if (m_beamNode) {
            auto& kids = gameObject->children;
            kids.erase(std::remove_if(kids.begin(), kids.end(),
                                      [this](const std::unique_ptr<GameObject>& c) { return c.get() == m_beamNode; }),
                       kids.end());
        }
        m_ballNode = m_haloNode = m_beamNode = nullptr;
        m_core = m_strip = m_ball = m_halo = m_beamMat = nullptr;
        StopHum();
    }

    void OnUpdate(float deltaTime) override {
        if (m_body.empty()) return;
        StepBeam(deltaTime);
        // Los giros se INTEGRAN, como el ventilador del monitor: derivarlos del
        // reloj daria un salto cada vez que la velocidad cambia, y aqui cambia
        // justo cuando el jugador esta mirando el emisor asentarse.
        // LA CARGA Y EL GOLPE SE VEN EN LOS ANILLOS, y solo con el emisor
        // encendido: un emisor escondido que acelera sus anillos porque sono un
        // bombo es un mecanismo girando dentro de una pared.
        //
        // `m_charge` vale 1 en regimen, asi que lo que empuja es lo que se pase
        // de 1 - de ahi el -1. El signo es negativo porque los anillos giran en
        // negativo desde `Ignite`, y un empuje con el signo al reves los FRENA,
        // que es justo lo contrario de lo que un golpe tiene que verse.
        const float boost = m_stage == LaserStage::Online
                                ? -(m_pulse * kPulseSpin + (m_charge - 1.0f) * kSpinSpeed * 0.35f)
                                : 0.0f;
        m_ringAngle += (m_ringSpeed + boost) * deltaTime;
        m_headAngle += (m_headSpeed - boost) * deltaTime;
        if (m_pulse > 0.0f) m_pulse = std::max(m_pulse - deltaTime * kPulseDecay, 0.0f);
        if (m_wantHum && m_hum == 0 && gameObject->active) m_hum = Sfx::Loop("plasma_hum", m_humDb);
        Apply();
    }

    // --- Laser ------------------------------------------------------------

    LaserStage Stage() const override { return m_stage; }

    LaserKind Kind() const override {
        return gameObject && gameObject->name.rfind("LaserDiagonal", 0) == 0 ? LaserKind::Diagonal
                                                                            : LaserKind::Lateral;
    }

    void HideRetracted() override {
        m_bodyOffset = -m_retract;
        m_headOffset = -m_retract - kHeadTravel / m_unit;
        m_ringSpeed = 0.0f;
        m_headSpeed = 0.0f;
        m_stage = LaserStage::Hidden;
        SetLight(false);
        m_fill = 0.0f;
        m_glow = 0.0f;
        m_beamVisible = false;
        m_beamStop = 0.0f;
        m_torn = 0;
        m_dead = false;
        m_partShake.clear();
        StopHum();
        Apply();
    }

    Co Rise() override {
        if (m_body.empty()) co_return;
        m_stage = LaserStage::Rising;
        const float headRest = -kHeadTravel / m_unit;

        // Anticipacion: se destraba y retrocede un poco. Son 0,28 s que no
        // hacen nada mecanico y sin los cuales el arranque se siente muerto.
        const float backBody = m_bodyOffset - kAnticipation / m_unit;
        const float backHead = m_headOffset - kAnticipation / m_unit;
        Sfx::Play("laser_lock", -10.0f, 0.7f);
        // Los tweens que van en paralelo se LANZAN y se espera al mas largo.
        // `WhenAll` querria un vector de corrutinas y aqui todos duran lo mismo
        // o menos que el que se espera, asi que seria maquinaria de mas.
        TweenTo(&m_headOffset, backHead, 0.28f).Trans(Transition::Sine).Ease(Easing::Out).Start(gameObject);
        co_await TweenTo(&m_bodyOffset, backBody, 0.28f).Trans(Transition::Sine).Ease(Easing::Out);

        // La salida. El recorrido es cubico y el cabezal va pegado al cuerpo.
        Sfx::Play("laser_rise");
        const float overshoot = kOvershoot / m_unit;
        TweenTo(&m_headOffset, headRest + overshoot, kRiseTime)
            .Trans(Transition::Cubic)
            .Ease(Easing::InOut)
            .Start(gameObject);
        TweenTo(&m_ringSpeed, -kSpinSpeed * 1.6f, kRiseTime * 0.5f).Trans(Transition::Sine).Start(gameObject);
        co_await TweenTo(&m_bodyOffset, overshoot, kRiseTime).Trans(Transition::Cubic).Ease(Easing::InOut);

        // Se asienta: el golpe. Es lo que sacude la camara en la cinematica.
        m_locked = true;
        Sfx::Play("laser_lock");
        TweenTo(&m_headOffset, headRest, 0.35f).Trans(Transition::Back).Ease(Easing::Out).Start(gameObject);
        co_await TweenTo(&m_bodyOffset, 0.0f, 0.35f).Trans(Transition::Back).Ease(Easing::Out);

        // El cabezal se extiende y el anillo frena hasta quedar alineado.
        Sfx::Play("laser_lock", -8.0f, 1.5f);
        TweenTo(&m_headOffset, 0.0f, 0.5f).Trans(Transition::Back).Ease(Easing::Out).Start(gameObject);
        co_await TweenTo(&m_ringSpeed, 0.0f, 0.9f).Trans(Transition::Quad).Ease(Easing::Out);
        m_stage = LaserStage::Ready;
    }

    Co Ignite() override {
        if (m_body.empty()) co_return;
        Sfx::Play("plasma_ignite");
        SetLight(true);
        // El nucleo se llena de la base a la punta mientras las piezas arrancan
        // a girar, y las tiras prenden con tirones de tubo a mitad de camino.
        // Las tres cosas en paralelo, como en el original, y se espera al giro,
        // que es la mas larga.
        TweenTo(&m_fill, 1.0f, kFillTime).Trans(Transition::Sine).Ease(Easing::In).Start(gameObject);
        StartCoroutine(StripFlicker(), gameObject);
        TweenTo(&m_headSpeed, kSpinSpeed, 1.6f).Trans(Transition::Quad).Ease(Easing::In).Start(gameObject);
        co_await TweenTo(&m_ringSpeed, -kSpinSpeed, 1.6f).Trans(Transition::Quad).Ease(Easing::In);
        m_fill = 1.0f;
        m_glow = 1.0f;
        m_stage = LaserStage::Online;
        StartHum();
    }

    void SetBeam(float power, float seconds) override {
        RampBeam(power, seconds);
    }

    void Fire(const DirectX::XMFLOAT3& target, float intensity, float grow) override {
        m_beamTarget = target;
        m_beamVisible = true;
        // Crece desde el cabezal...
        m_beamReach = 0.0f;
        TweenTo(&m_beamReach, 1.0f, grow).Trans(Transition::Quad).Ease(Easing::Out).Start(gameObject);
        // ...con un destello que baja a su intensidad en la mitad de ese tiempo.
        m_beam = intensity * 2.5f;
        RampBeam(intensity, grow * 0.5f);
        Pulse(1.0f);
        Sfx::Play("beam_fire", -6.0f, Sfx::Rand(0.95f, 1.05f));
    }

    void ChargeUp(float level, float seconds) override {
        if (seconds <= 0.0f) {
            m_charge = level;
            return;
        }
        TweenTo(&m_charge, level, seconds).Trans(Transition::Sine).Ease(Easing::InOut).Start(gameObject);
    }

    void Pulse(float amount) override {
        // Por el maximo y no sumando, igual que el destello del escudo: dos
        // golpes en el mismo frame son un golpe.
        m_pulse = std::max(m_pulse, amount);
    }

    void SetLightScale(float scale, float seconds) override {
        if (seconds <= 0.0f) {
            m_lightScale = scale;
            return;
        }
        TweenTo(&m_lightScale, scale, seconds).Trans(Transition::Sine).Ease(Easing::InOut).Start(gameObject);
    }

    void SetOverload(float value) override { m_overload = std::clamp(value, 0.0f, 1.0f); }
    float Overload() const override { return m_overload; }

    float Beam() const override { return m_beam; }

    float LightIntensity() const override {
        return m_light && m_light->light ? m_light->light->intensity : 0.0f;
    }

    void Recolor(const DirectX::XMFLOAT3& deep, const DirectX::XMFLOAT3& mid, const DirectX::XMFLOAT3& hot,
                 const DirectX::XMFLOAT3& light) override {
        m_colors = {deep, mid, hot, light};
        if (m_core) {
            m_core->userParams[3] = WithW(deep);
            m_core->userParams[4] = WithW(mid);
            m_core->userParams[5] = WithW(hot);
        }
        if (m_ball) {
            m_ball->userParams[2] = WithW({mid.x * 0.8f, mid.y * 0.8f, mid.z * 0.8f});
            m_ball->userParams[3] = WithW(hot);
        }
        if (m_halo) m_halo->userParams[1] = WithW(light);
        m_stripEmission = Lerp3(mid, hot, 0.35f);
        m_lightColorBase = light;
        if (m_beamMat) {
            m_beamMat->userParams[1] = WithW(light);
            m_beamMat->userParams[2] = WithW(hot);
        }
    }

    DirectX::XMFLOAT3 LightColor() const override { return m_colors.light; }

    void SetBeamStop(float meters) override { m_beamStop = std::max(meters, 0.0f); }

    void Spark(float strength) override {
        strength = std::clamp(strength, 0.0f, 1.0f);
        if (!m_inferior) return;
        // En un punto al azar del cuerpo, sobre su eje: lo que se ve es el
        // emisor soltando chispas, no un punto fijo.
        const DirectX::XMMATRIX world = ComputeWorldMatrix(*gameObject);
        const float along = (BodyLengthMeters() / m_unit) * Sfx::Rand(0.3f, 1.0f) + m_bodyOffset;
        DirectX::XMFLOAT3 local{0.0f, along, 0.0f};
        DirectX::XMFLOAT3 at{};
        DirectX::XMStoreFloat3(&at, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&local), world));
        Sparks::Burst(at, static_cast<int>(8.0f + 32.0f * strength), 1.2f, {1.0f, 0.8f, 0.5f});
        Pulse(0.4f + strength);
        if (strength > 0.5f) Sfx::Play("spark", -10.0f, Sfx::Rand(0.8f, 1.3f));
    }

    GameObject* Node() const override { return gameObject; }

    std::vector<GameObject*> LooseParts() const override {
        std::vector<GameObject*> out;
        for (const char* name : {"Lanzador", "Guiadores", "AnilloRotacion"}) {
            if (GameObject* part = ChildNamed(*gameObject, name)) out.push_back(part);
        }
        return out;
    }

    GameObject* BodyPart() const override { return m_inferior; }
    int Torn() const override { return m_torn; }
    bool Dead() const override { return m_dead; }
    bool Operational() const override { return m_torn == 0 && !m_dead; }

    void TearOff(GameObject* part) override {
        if (!part || !part->active) return;
        if (m_torn == 0) {
            m_beamBefore = m_beam;
            // El haz se CORTA, no se desvanece.
            SetBeam(0.0f, 0.12f);
            // El giro se traba a tirones.
            TweenTo(&m_ringSpeed, m_ringSpeed * 0.15f, 0.9f).Trans(Transition::Elastic).Ease(Easing::Out).Start(gameObject);
            TweenTo(&m_headSpeed, m_headSpeed * 0.1f, 1.3f).Trans(Transition::Elastic).Ease(Easing::Out).Start(gameObject);
            // El plasma pierde contencion: queda titilando bajo.
            StartCoroutine(GlowFlicker({0.2f, 0.9f, 0.05f, 0.6f, 0.15f, 0.35f}), gameObject);
            ChargeUp(0.45f, 0.8f);
            // El zumbido baja. El mezclador no deja cambiar el volumen de una
            // voz que ya suena, asi que se cambia la voz.
            RestartHum(kHumDb - 12.0f);
        }
        part->active = false;
        m_partShake.erase(part);
        ++m_torn;
        if (part == m_inferior) {
            m_dead = true;
            m_fill = 0.0f;
            m_glow = 0.0f;
            m_lit = false;
            StopHum();
        } else {
            // Sin esa pieza el resto queda descompensado: chispea peor.
            m_overload = std::max(m_overload, 0.6f + 0.12f * static_cast<float>(m_torn));
        }
        Spark(1.0f);
        Pulse(1.8f);
        Sfx::Play("breaker_off", -6.0f, Sfx::Rand(0.8f, 1.0f));
    }

    void ClampPart(GameObject* part) override {
        if (!part) return;
        Sfx::Play("laser_lock", -4.0f, Sfx::Rand(1.0f, 1.15f));
        Pulse(1.2f);
        // Los clamps muerden: la pieza vuelve a su sitio de un tiron.
        StartCoroutine(SnapBack(part), gameObject);
    }

    void RestorePart(GameObject* part) override {
        if (!part) return;
        part->active = true;
        m_torn = std::max(m_torn - 1, 0);
        if (part == m_inferior) {
            m_dead = false;
            m_lit = true;
            m_fill = 1.0f;
            m_glow = 1.0f;
        }
        Pulse(1.4f);
        if (m_torn == 0) {
            TweenTo(&m_ringSpeed, -kSpinSpeed, 1.4f).Trans(Transition::Sine).Start(gameObject);
            TweenTo(&m_headSpeed, kSpinSpeed, 1.4f).Trans(Transition::Sine).Start(gameObject);
            ChargeUp(1.0f, 1.2f);
            m_glow = 1.0f;
            SetBeam(m_beamBefore, 1.0f);
            RestartHum(kHumDb);
        }
    }

    void ShakePart(GameObject* part, const DirectX::XMFLOAT3& offset) override {
        if (!part) return;
        if (offset.x == 0.0f && offset.y == 0.0f && offset.z == 0.0f) {
            m_partShake.erase(part);
        } else {
            m_partShake[part] = offset;
        }
    }

    void ClearShakes() override { m_partShake.clear(); }
    float LocalUnit() const override { return std::max(std::fabs(m_unit), 0.001f); }

    void Swallowed() override {
        gameObject->active = false;
        StopHum();
    }

    void Restored(float beam) override {
        gameObject->active = true;
        if (m_lit) StartHum();
        SetBeam(beam, 1.0f);
        Pulse(1.5f);
    }

    bool TakeLocked() override {
        const bool was = m_locked;
        m_locked = false;
        return was;
    }

private:
    // El largo del cuerpo en metros, de las cajas de sus mallas.
    float BodyLengthMeters() const {
        MeshCache* meshes = SceneService::Meshes();
        if (!meshes) return 1.0f;
        float lo = 0.0f, hi = 0.0f;
        bool first = true;
        for (const GameObject* part : m_body) {
            if (part->meshPath.empty()) continue;
            const MeshData* mesh = meshes->Resolve(SceneService::ProjectRoot(), part->meshPath).mesh;
            if (!mesh) continue;
            if (first) {
                lo = mesh->boundsMin.y;
                hi = mesh->boundsMax.y;
                first = false;
                continue;
            }
            lo = std::min(lo, mesh->boundsMin.y);
            hi = std::max(hi, mesh->boundsMax.y);
        }
        // En unidades de MALLA, que ya son las locales del emisor: el hijo no
        // tiene escala propia. Se devuelve en metros multiplicando por la del
        // emisor, y quien llama vuelve a dividir - se escribe asi, y no
        // cancelado, para que el dia que una pieza tenga escala propia el sitio
        // donde corregirlo sea evidente.
        return first ? 1.0f : (hi - lo) * m_unit;
    }

    // El zumbido del plasma, en bucle mientras el emisor esta encendido. Si el
    // sintetizador todavia no lo tiene, se reintenta en OnUpdate: el original
    // tambien espera el stream (`await sfx.get_stream`).
    void StartHum() {
        m_wantHum = true;
        m_humDb = kHumDb;
        if (m_hum == 0) m_hum = Sfx::Loop("plasma_hum", m_humDb);
    }
    void StopHum() {
        m_wantHum = false;
        Sfx::Stop(m_hum);
        m_hum = 0;
    }

    // EL NIVEL DE HAZ TIENE UNA SOLA RAMPA, y la ultima orden reemplaza a la
    // anterior. Con TweenTo quedaban dos vivas sobre el mismo float: la subida
    // de 9 s de la fase 3 seguia escribiendo despues de que el congelamiento
    // apagara los haces en 2 s, y los volvia a encender. El motor no deja
    // cancelar un tween suelto, asi que la rampa se lleva aqui a mano.
    void RampBeam(float power, float seconds) {
        m_beamSpan = std::max(seconds, 0.0f);
        if (m_beamSpan <= 0.0f) {
            m_beam = power;
            return;
        }
        m_beamFrom = m_beam;
        m_beamGoal = power;
        m_beamClock = 0.0f;
    }

    void StepBeam(float deltaTime) {
        if (m_beamSpan <= 0.0f) return;
        m_beamClock += deltaTime;
        const float u = std::min(m_beamClock / m_beamSpan, 1.0f);
        const float eased = 0.5f - 0.5f * std::cos(3.14159265f * u); // Sine InOut
        m_beam = m_beamFrom + (m_beamGoal - m_beamFrom) * eased;
        if (u >= 1.0f) m_beamSpan = 0.0f;
    }

    void SetLight(bool on) {
        m_lit = on;
        // El nivel de haz arranca en 1 al encender: es el regimen normal, y
        // desde ahi la fase 2 lo sube y lo baja. Al apagar se deja en cero para
        // que un segundo encendido no herede el 1,8 del climax anterior.
        m_beam = on ? 1.0f : 0.0f;
        m_beamSpan = 0.0f;
        m_charge = on ? 1.0f : 0.0f;
        m_pulse = 0.0f;
    }

    void Apply() {
        for (size_t i = 0; i < m_body.size(); ++i) {
            m_body[i]->transform.position[1] = m_bodyRest[i] + m_bodyOffset;
        }
        for (size_t i = 0; i < m_head.size(); ++i) {
            m_head[i]->transform.position[1] = m_headRest[i] + m_headOffset;
        }
        // El temblor de las piezas de las que tira el agujero negro, sumado a
        // donde la pieza tiene que estar. X y Z parten del reposo de la escena:
        // el recorrido de salida solo mueve Y.
        for (GameObject* part : m_body) ApplyShake(part);
        for (GameObject* part : m_head) ApplyShake(part);
        // El anillo gira en un sentido y el lanzador en el otro, a la misma
        // velocidad: es lo que hace que el conjunto se lea como un mecanismo y
        // no como una pieza suelta girando.
        //
        // DEL CUERPO SOLO GIRA EL ANILLO. `Inferior` se desplaza con el pero no
        // rota - asi lo hace el original (`_ring.rotation`, nunca
        // `_inferior.rotation`). Antes de que existiera el plasma no se notaba,
        // porque el cuerpo es casi un cilindro liso; con las tiras encima, un
        // cuerpo girando las haria dar vueltas.
        constexpr float kToDegrees = 57.2957795f;
        for (GameObject* part : m_body) {
            part->transform.rotation[1] = part == m_inferior ? 0.0f : m_ringAngle * kToDegrees;
        }
        for (size_t i = 0; i < m_head.size(); ++i) {
            const float sign = m_head[i]->name == "Lanzador" ? -1.0f : 1.0f;
            m_head[i]->transform.rotation[1] = m_headAngle * kToDegrees * sign;
        }

        if (m_light && m_light->light) {
            // El golpe se suma al haz en vez de multiplicarlo: un `pulse` sobre
            // un emisor a media potencia tiene que verse igual de fuerte que
            // sobre uno a tope - es un golpe de bombo, no un porcentaje.
            //
            // Y la luz SIGUE AL ENCENDIDO: prende con las tiras, y antes de que
            // prendan da un tercio de lo que va cargado el nucleo. Es el
            // `max(_glow, _charge * 0.35)` del original, y lo que hace que el
            // emisor ilumine a la vez que se ve encenderse y no un segundo antes.
            const float ignition = std::max(m_glow, m_fill * 0.35f);
            const float level = m_lit ? std::max(m_beam + m_pulse, 0.0f) * ignition : 0.0f;
            m_light->light->intensity = m_lightBase * m_lightScale * level;

            // EL SOBRECALENTAMIENTO, hacia el rojo. Va sobre el color y no sobre
            // la intensidad a proposito: un emisor que se sobrecalienta no
            // ilumina MAS, ilumina distinto, y subir la intensidad se confundiria
            // con un golpe de bombo.
            //
            // El 0,8 es el del original: ni al maximo llega al rojo puro, porque
            // una luz de un solo canal deja la sala en monocromo y se lee como
            // que el render se rompio.
            const float k = m_overload * 0.8f;
            m_light->light->color = DirectX::XMFLOAT3{
                m_lightColorBase.x + (1.00f - m_lightColorBase.x) * k,
                m_lightColorBase.y + (0.15f - m_lightColorBase.y) * k,
                m_lightColorBase.z + (0.25f - m_lightColorBase.z) * k};
        }

        ApplyPlasma();
    }

    void ApplyShake(GameObject* part) {
        auto rest = m_restXZ.find(part);
        if (rest == m_restXZ.end()) return;
        DirectX::XMFLOAT3 off{0.0f, 0.0f, 0.0f};
        if (auto it = m_partShake.find(part); it != m_partShake.end()) off = it->second;
        part->transform.position[0] = rest->second.first + off.x;
        part->transform.position[1] += off.y;
        part->transform.position[2] = rest->second.second + off.z;
    }

    // --- El plasma --------------------------------------------------------

    // Mide la recamara y el nucleo, pide las copias de material de este emisor,
    // les pone sus colores, crea la bola y el halo, y deja la luz del cabezal
    // como la deja `_setup_light`.
    void SetupPlasma() {
        m_inferior = ChildNamed(*gameObject, "Inferior");
        if (!m_inferior) return;

        const PlasmaColors& colors = Kind() == LaserKind::Diagonal ? kDiagonalColors : kLateralColors;
        m_colors = colors;

        // EL NUCLEO: su eje es el mas largo de su caja, y el llenado va de un
        // extremo al otro de ESE eje. Medido de la malla, como `_surface_aabb`.
        DirectX::XMFLOAT3 lo{}, hi{};
        if (SubmeshBoundsLocal(*m_inferior, kCoreMaterial, lo, hi)) {
            m_core = SceneService::UniqueMaterial(*m_inferior, kCoreMaterial);
            if (m_core) {
                const float size[3] = {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
                const int axis = size[1] >= size[0] && size[1] >= size[2] ? 1 : (size[0] >= size[2] ? 0 : 2);
                const float los[3] = {lo.x, lo.y, lo.z};
                const float his[3] = {hi.x, hi.y, hi.z};
                m_core->userParams[0].w = static_cast<float>(axis);
                m_core->userParams[1] = {los[axis], his[axis], 0.0f, 0.0f};
                m_core->userParams[3] = WithW(colors.deep);
                m_core->userParams[4] = WithW(colors.mid);
                m_core->userParams[5] = WithW(colors.hot);
            }
        } else {
            Log::Warn(L"[r4] " + Utf8ToWide(gameObject->name) + L": el cuerpo no tiene nucleo (" +
                      Utf8ToWide(kCoreMaterial) + L")");
        }

        // LAS TIRAS: el mismo color con el que estan pintadas, y el emisivo que
        // se mueve. Emiten `mid` tirando a `hot`, como el original.
        m_strip = SceneService::UniqueMaterial(*m_inferior, kStripMaterial);
        m_stripEmission = Lerp3(colors.mid, colors.hot, 0.35f);

        // LA RECAMARA: centro y radio de su cristal. Ahi van la bola, el halo y
        // la luz.
        DirectX::XMFLOAT3 center{0.0f, 0.0f, 0.0f};
        float radius = 0.0f;
        if (SubmeshBoundsLocal(*m_inferior, kGlassMaterial, lo, hi)) {
            center = {(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
            radius = std::min(hi.x - lo.x, hi.z - lo.z) * 0.5f;
        }
        if (radius > 0.0f) {
            m_ballNode = MakeSphere("PlasmaBall", L"Assets/Materials/PlasmaBall.strmat", center, radius * kBallSize);
            m_haloNode = MakeSphere("PlasmaHalo", L"Assets/Materials/PlasmaHalo.strmat", center, radius * kHaloSize);
            m_ball = m_ballNode ? SceneService::UniqueMaterial(*m_ballNode) : nullptr;
            m_halo = m_haloNode ? SceneService::UniqueMaterial(*m_haloNode) : nullptr;
            if (m_ball) {
                // La bola usa `mid` un poco apagado de fondo: con el `deep` tal
                // cual, a esta escala se lee como un agujero.
                m_ball->userParams[2] = WithW({colors.mid.x * 0.8f, colors.mid.y * 0.8f, colors.mid.z * 0.8f});
                m_ball->userParams[3] = WithW(colors.hot);
            }
            if (m_halo) m_halo->userParams[1] = WithW(colors.light);
        }

        // EL HAZ: un cilindro hijo del EMISOR (no de una pieza: el cabezal gira
        // y el haz no), escondido hasta que alguien dispare. Sale de la punta y
        // se orienta hacia el objetivo cada frame (ver ApplyBeam).
        {
            auto node = std::make_unique<GameObject>();
            node->name = "Beam";
            node->primitive = PrimitiveType::Cylinder;
            node->materialPath = L"Assets/Materials/LaserBeam.strmat";
            // Las dos caras, como `cull_disabled` del original: un haz visto por
            // dentro no puede desaparecer.
            node->faceCulling = false;
            node->active = false;
            node->parent = gameObject;
            m_beamNode = node.get();
            gameObject->children.push_back(std::move(node));
            m_beamMat = SceneService::UniqueMaterial(*m_beamNode);
            if (m_beamMat) {
                m_beamMat->userParams[1] = WithW(colors.light);
                m_beamMat->userParams[2] = WithW(colors.hot);
            }
            // Donde termina el cabezal, para que el haz salga de la punta.
            for (GameObject* part : m_head) {
                if (part->name != "Lanzador" || part->meshPath.empty()) continue;
                if (MeshCache* meshes = SceneService::Meshes()) {
                    if (const MeshData* mesh = meshes->Resolve(SceneService::ProjectRoot(), part->meshPath).mesh) {
                        m_launcher = part;
                        m_launcherTip = mesh->boundsMax.y;
                    }
                }
            }
        }

        // LA LUZ, como `_setup_light`: en el centro de la recamara, de su color,
        // con alcance en metros del mundo. Lo de la escena se guarda para
        // devolverlo en OnDestroy.
        if (m_light && m_light->light) {
            m_sceneLight = *m_light->light;
            if (radius > 0.0f) {
                m_light->transform.position[0] = center.x;
                m_light->transform.position[1] = center.y;
                m_light->transform.position[2] = center.z;
            }
            m_lightColorBase = colors.light;
            m_light->light->range = kLightRange;
            m_light->light->attenuation = kLightAttenuation;
            // SIN SOMBRA, y es el unico punto donde este port se aparta del
            // original a sabiendas. Alla la luz proyecta sombra y la bola y el
            // halo no (`cast_shadow = OFF`); aqui ningun objeto puede decir "no
            // proyecto sombra", asi que la bola, que ENVUELVE a la luz, la
            // taparia entera en su mapa de sombras y el emisor no iluminaria
            // nada. Sin sombra, la luz sale por el cristal de la recamara - que
            // es de donde sale en el original. Libera ademas seis baldosas del
            // atlas por emisor.
            m_light->light->castsShadows = false;
        }
    }

    // Una esfera hija del cuerpo. El motor tiene esferas de radio 0,5, asi que
    // la escala es el DIAMETRO.
    GameObject* MakeSphere(const char* name, const wchar_t* material, const DirectX::XMFLOAT3& center,
                           float radius) {
        auto node = std::make_unique<GameObject>();
        node->name = name;
        node->primitive = PrimitiveType::Sphere;
        node->materialPath = material;
        node->transform.position[0] = center.x;
        node->transform.position[1] = center.y;
        node->transform.position[2] = center.z;
        node->transform.scale[0] = node->transform.scale[1] = node->transform.scale[2] = radius * 2.0f;
        node->parent = m_inferior;
        GameObject* raw = node.get();
        m_inferior->children.push_back(std::move(node));
        return raw;
    }

    // Tirones de las tiras (cada valor 0,06 s), como `_flicker` del original.
    Co GlowFlicker(std::vector<float> values) {
        for (float v : values) {
            m_glow = v;
            co_await WaitSeconds(0.06f);
        }
    }

    // La pieza salvada vuelve a su sitio de un tiron elastico.
    Co SnapBack(GameObject* part) {
        auto it = m_partShake.find(part);
        if (it == m_partShake.end()) co_return;
        const DirectX::XMFLOAT3 away = it->second;
        // A mano y no con un tween: lo que se anima no es un float suelto sino
        // una entrada del mapa de temblores, que ShakePart puede borrar.
        constexpr float kSeconds = 0.3f;
        for (float t = 0.0f; t < kSeconds; t += GameTime::Delta()) {
            const float k = 1.0f - EaseValue(Transition::Elastic, Easing::Out, t / kSeconds);
            ShakePart(part, {away.x * k, away.y * k, away.z * k});
            co_await NextFrame();
        }
        ShakePart(part, {0.0f, 0.0f, 0.0f});
    }

    void RestartHum(float db) {
        Sfx::Stop(m_hum);
        m_hum = 0;
        m_humDb = db;
        m_wantHum = true;
    }

    // Las tiras prenden con tirones de tubo antes de quedar fijas.
    Co StripFlicker() {
        co_await WaitSeconds(kStripDelay);
        for (const auto& step : kStripSteps) {
            m_glow = step[0];
            if (step[1] > 0.0f) co_await WaitSeconds(step[1]);
        }
    }

    // El haz, del cabezal al objetivo, en el espacio del EMISOR.
    //
    // ORIENTADO HACIA EL OBJETIVO, no a lo largo del eje del emisor. La primera
    // version iba por el eje, con el argumento de que los siete apuntan al
    // centro del escudo - medido en el lateral 1, que pasa a 1,2 cm. Los tres
    // laterales si; los cuatro DIAGONALES no: se desvian entre 10 y 14,5 grados,
    // y su haz pasaba a entre 52 y 75 cm del centro. Lo encontro la comprobacion
    // de R5Check que mide donde termina cada haz, y por eso esta ahi.
    void ApplyBeam() {
        if (!m_beamNode) return;
        m_beamNode->active = m_beamVisible && m_lit && m_launcher;
        if (!m_beamNode->active) return;

        // La punta: sobre el eje del emisor, donde esta el lanzador ahora (sube
        // con el cabezal) mas lo que mide su malla hacia adelante. Es el
        // `tip_position()` del original.
        const float tipY = m_launcher->transform.position[1] + m_launcherTip;

        // El objetivo en el espacio del EMISOR: la inversa de su matriz. El haz es
        // hijo del emisor, asi que todo lo de abajo va en ese espacio.
        const DirectX::XMMATRIX world = ComputeWorldMatrix(*gameObject);
        const DirectX::XMMATRIX toLocal = DirectX::XMMatrixInverse(nullptr, world);
        DirectX::XMFLOAT3 target{};
        DirectX::XMStoreFloat3(&target,
                               DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&m_beamTarget), toLocal));

        const DirectX::XMFLOAT3 d{target.x, target.y - tipY, target.z};
        const float full = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (full < 1e-5f) return;
        // `beam_stop` va en metros del mundo; el haz vive en el espacio del
        // emisor, que esta escalado.
        const float length = std::max(full - m_beamStop / m_unit, 0.01f);
        const DirectX::XMFLOAT3 dir{d.x / full, d.y / full, d.z / full};

        // La rotacion que lleva el +Y del cilindro a `dir`, con el convenio del
        // motor (roll en Z, despues pitch en X, despues yaw en Y): sin roll,
        // +Y queda en (sin p sin y, cos p, sin p cos y). Un haz no tiene "arriba",
        // asi que el roll sobra.
        constexpr float kToDegrees = 57.2957795f;
        const float pitch = std::acos(std::clamp(dir.y, -1.0f, 1.0f));
        const float yaw = std::atan2(dir.x, dir.z);

        const float diameter = kBeamRadius * 2.0f / m_unit;
        m_beamNode->transform.position[0] = dir.x * length * 0.5f;
        m_beamNode->transform.position[1] = tipY + dir.y * length * 0.5f;
        m_beamNode->transform.position[2] = dir.z * length * 0.5f;
        m_beamNode->transform.rotation[0] = pitch * kToDegrees;
        m_beamNode->transform.rotation[1] = yaw * kToDegrees;
        m_beamNode->transform.rotation[2] = 0.0f;
        m_beamNode->transform.scale[0] = diameter;
        m_beamNode->transform.scale[1] = length;
        m_beamNode->transform.scale[2] = diameter;

        if (m_beamMat) {
            m_beamMat->userParams[0] = {std::max(m_beam, 0.0f) * (1.0f + m_pulse * kBeamPulseBoost), m_beamReach,
                                        length * m_unit, kBeamPulseSpeed};
        }
    }

    // Todo lo del plasma, cada frame, a las copias de ESTE emisor.
    void ApplyPlasma() {
        ApplyBeam();
        // El refuerzo: lo que la fase 2 le pide (ChargeUp) mas el golpe.
        const float boost = m_lit ? m_charge + m_pulse : 0.0f;

        if (m_core) {
            m_core->userParams[0].x = m_fill;
            m_core->userParams[0].y = boost;
            // La sobrecarga de la crisis tine el plasma de rojo, como
            // `overload()`: el medio y el profundo, nunca el caliente, para que
            // los filamentos sigan leyendose.
            const DirectX::XMFLOAT3 red{1.0f, 0.15f, 0.25f};
            const DirectX::XMFLOAT3 darkRed{0.5f, 0.075f, 0.125f};
            m_core->userParams[3] = WithW(Lerp3(m_colors.deep, darkRed, m_overload * 0.8f));
            m_core->userParams[4] = WithW(Lerp3(m_colors.mid, red, m_overload * 0.8f));
        }

        // La recamara esta antes que el nucleo sobre el eje: prende primero.
        const float chamber = std::clamp(m_fill * 3.0f, 0.0f, 1.0f) * boost;
        if (m_ball) m_ball->userParams[0].x = chamber;
        if (m_halo) m_halo->userParams[0].x = chamber;

        if (m_strip) {
            const float e = kStripEnergy * m_glow * (0.4f + 0.6f * std::clamp(m_lightScale, 0.0f, 1.0f));
            m_strip->emissiveColor = {m_stripEmission.x * e, m_stripEmission.y * e, m_stripEmission.z * e};
        }
    }

    std::vector<GameObject*> m_body;
    std::vector<GameObject*> m_head;
    std::vector<float> m_bodyRest;
    std::vector<float> m_headRest;

    float m_unit = 1.0f;
    float m_retract = 0.0f;
    float m_bodyOffset = 0.0f;
    float m_headOffset = 0.0f;
    float m_ringSpeed = 0.0f;
    float m_headSpeed = 0.0f;
    float m_ringAngle = 0.0f;
    float m_headAngle = 0.0f;
    GameObject* m_light = nullptr;
    float m_lightBase = 1.0f;  // la intensidad que la escena le puso
    float m_lightScale = 1.0f; // lo que baja la direccion de luces
    // Y el COLOR que la escena le puso, que es el 0% del sobrecalentamiento. Se
    // guarda por lo mismo que la intensidad: el color del cabezal se ajusta en el
    // Editor, y hornear aqui un "blanco" dejaria de respetarlo.
    DirectX::XMFLOAT3 m_lightColorBase{1.0f, 1.0f, 1.0f};
    float m_overload = 0.0f;   // 0..1, la crisis

    // El plasma. Las copias son de ESTE emisor (SceneService::UniqueMaterial) y
    // las esferas las crea el, asi que viven lo que viva el.
    GameObject* m_inferior = nullptr;
    GameObject* m_ballNode = nullptr;
    GameObject* m_haloNode = nullptr;
    Material* m_core = nullptr;
    Material* m_strip = nullptr;
    Material* m_ball = nullptr;
    Material* m_halo = nullptr;
    PlasmaColors m_colors = kLateralColors;
    DirectX::XMFLOAT3 m_stripEmission{0.0f, 0.0f, 0.0f};
    float m_fill = 0.0f;  // el llenado del nucleo al encender (0..1): el `_charge` del original
    float m_glow = 0.0f;  // las tiras (0..1)
    // La luz como la dejo la escena, para devolverla.
    LightComponent m_sceneLight{};

    // El haz.
    GameObject* m_beamNode = nullptr;
    Material* m_beamMat = nullptr;
    GameObject* m_launcher = nullptr;
    float m_launcherTip = 0.0f;       // lo que mide la malla del lanzador hacia adelante
    DirectX::XMFLOAT3 m_beamTarget{0.0f, 0.0f, 0.0f};
    float m_beamReach = 0.0f;         // 0..1: cuanto crecio desde el cabezal
    bool m_beamVisible = false;
    float m_beamStop = 0.0f;   // metros antes del objetivo (beam_stop)
    float m_beamBefore = 1.0f; // el haz que tenia antes de perder la primera pieza
    float m_beamFrom = 0.0f, m_beamGoal = 0.0f, m_beamClock = 0.0f, m_beamSpan = 0.0f; // ver RampBeam
    // Las piezas de las que tira el agujero negro, y donde estaban en X/Z.
    std::unordered_map<GameObject*, DirectX::XMFLOAT3> m_partShake;
    std::unordered_map<GameObject*, std::pair<float, float>> m_restXZ;
    int m_torn = 0;
    bool m_dead = false;
    float m_humDb = -22.0f;
    float m_beam = 0.0f;       // el nivel de haz (0 apagado, 1 regimen)
    float m_charge = 0.0f;     // la carga del plasma: aqui, los anillos
    float m_pulse = 0.0f;      // el golpe, que decae solo
    bool m_lit = false;
    bool m_locked = false;
    // El zumbido (ver la cabecera del archivo).
    static constexpr float kHumDb = -22.0f;
    strace::VoiceId m_hum = 0;
    bool m_wantHum = false;
    LaserStage m_stage = LaserStage::Hidden;
};

STRACE_REGISTER_SCRIPT(LaserEmitter)
