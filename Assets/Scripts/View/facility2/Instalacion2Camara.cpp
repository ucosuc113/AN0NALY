#include "../../Services/GameFlow.h"
#include "Engine/Input/InputService.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"

#include <algorithm>

using namespace strace;
using namespace anomaly;

namespace {

struct Vista {
    float x, y, z;
    float pitch, yaw;
};

enum { kGeneral, kMesa, kIzquierda, kDerecha };

constexpr Vista kVistas[] = {
    {0.0f, 0.42f, -10.9f, 5.2f, 0.0f},
    {0.0f, 0.30f, -4.05f, 16.1f, 0.0f},
    {0.15f, 0.22f, -5.45f, 5.2f, -90.0f},
    {-0.15f, 0.22f, -5.45f, 5.2f, 90.0f},
};

}

class Instalacion2Camara : public IScript {
public:
    void OnStart() override {
        InputService::Actions().BindKey("i2_izq", Key::A);
        InputService::Actions().BindKey("i2_der", Key::D);
        InputService::Actions().BindKey("i2_mesa", Key::W);
        InputService::Actions().BindKey("i2_general", Key::S);
        InputService::Actions().BindKey("i2_salir", Key::Escape);
        m_vista = kGeneral;
    }

    void OnUpdate(float dt) override {
        if (InputService::Actions().Pressed("i2_salir")) {
            GameFlow::SelectFacility(2);
            GameFlow::SkipBootNextTime();
            SceneService::LoadScene("Escena Principal");
            return;
        }
        if (InputService::Actions().Pressed("i2_izq")) m_vista = m_vista == kDerecha ? kGeneral : kIzquierda;
        if (InputService::Actions().Pressed("i2_der")) m_vista = m_vista == kIzquierda ? kGeneral : kDerecha;
        if (InputService::Actions().Pressed("i2_mesa")) m_vista = kMesa;
        if (InputService::Actions().Pressed("i2_general")) m_vista = kGeneral;

        const Vista& v = kVistas[m_vista];
        const float t = std::min(dt * 6.0f, 1.0f);
        auto& tr = gameObject->transform;
        tr.position[0] += (v.x - tr.position[0]) * t;
        tr.position[1] += (v.y - tr.position[1]) * t;
        tr.position[2] += (v.z - tr.position[2]) * t;
        tr.rotation[0] += (v.pitch - tr.rotation[0]) * t;
        tr.rotation[1] += (v.yaw - tr.rotation[1]) * t;
    }

private:
    int m_vista = kGeneral;
};

STRACE_REGISTER_SCRIPT(Instalacion2Camara)