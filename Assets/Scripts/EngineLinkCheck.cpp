// Comprueba, desde donde de verdad importa - un script de un proyecto,
// compilado por el Editor - que un script puede llamar al motor.
//
// Hasta que EngineCore paso a ser un DLL, este archivo no enlazaba: las dos
// llamadas de abajo daban LNK2019. Si vuelve a hacerlo, algo se rompio en el
// enlazado de los scripts, y se entera aqui en vez de dentro de un servicio
// a medio escribir.
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Platform/Input.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Text.h"

#include <string>

class EngineLinkCheck : public strace::IScript {
public:
    void OnStart() override {
        // Log: el caso que decide DLL compartido vs libreria estatica. Si el
        // motor fuese estatico, esta linea iria a una segunda copia del Log
        // y no aparecia en Editor.log.
        strace::Log::Info(L"[script] EngineLinkCheck vivo en '" +
                          strace::Utf8ToWide(gameObject->name) + L"'");

        // Una funcion del motor que devuelve un tipo del motor, para que la
        // comprobacion no se quede en lo mas simple que podria funcionar.
        const DirectX::XMFLOAT3 world = strace::ComputeWorldPosition(*gameObject);
        strace::Log::Info(L"[script] su posicion en el mundo es (" +
                          std::to_wstring(world.x) + L", " + std::to_wstring(world.y) +
                          L", " + std::to_wstring(world.z) + L")");
    }

    void OnUpdate(float deltaTime) override {
        m_elapsed += deltaTime;
        ++m_frames;
        if (deltaTime > m_worstDelta) {
            m_worstDelta = deltaTime;
            m_worstFrame = m_frames;
        }
        if (strace::Input::IsKeyDown(strace::Input::VirtualKeyFor(strace::Key::Space))) m_spacePresses++;
    }

    void OnDestroy() override {
        strace::Log::Info(L"[script] EngineLinkCheck corrio " +
                          std::to_wstring(m_elapsed) + L" s en " +
                          std::to_wstring(m_frames) + L" frames; el peor delta fue " +
                          std::to_wstring(m_worstDelta) + L" s en el frame " +
                          std::to_wstring(m_worstFrame));
    }

private:
    float m_elapsed = 0.0f;
    int m_frames = 0;
    float m_worstDelta = 0.0f;
    int m_worstFrame = 0;
    int m_spacePresses = 0;
};

AN0NALY_REGISTER_CHECK(EngineLinkCheck)
