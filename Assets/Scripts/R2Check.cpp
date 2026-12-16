// R2 (las pantallas), y sobre todo el camino del CLIC, que es lo que R2 trajo
// de nuevo.
//
// POR QUE UNA CAPTURA NO ALCANZA AQUI
//
// Que una pantalla se vea bien se comprueba mirandola, y se miro. Lo que una
// captura NO puede decir es si el pixel que se toca es el pixel que se ve: eso
// es una cadena de tres tramos -el rayo da una UV de malla, la atadura da el
// mapa a la pantalla, el mapa da el texel- y los tres pueden estar mal de una
// forma que se ve perfecta. Un boton pintado en su sitio que responde dos
// centimetros mas alla es exactamente eso, y el sintoma es "a veces no me hace
// caso", que nadie reporta como un error de coordenadas.
//
// Asi que se mide: se tira un rayo al CENTRO del panel del CRT y se comprueba
// que cae en el centro de la terminal. Sin raton, sin nadie mirando, y con la
// misma cuenta que usa el clic de verdad.
//
// LA OTRA MITAD, QUE COSTO ENCONTRAR Y POR ESO SE COMPRUEBA
//
// Una pantalla necesita DOS cosas de la escena, y si falta cualquiera de las
// dos el sintoma es identico: se ve un trozo minusculo de la interfaz estirado.
//
//   - Que se cuelgue de una submalla concreta, porque `MeasureUvMap` no mide
//     con -1 y deja la UV cruda.
//   - Que el objeto lleve un material cuyo shader APLIQUE ese mapa
//     (`StraceScreenUv`). El shader integrado del motor no lo llama, asi que un
//     objeto sin material tira la medida a la basura.
//
// Medir bien y no aplicarlo se ve igual que no medir. Las dos se comprueban
// aqui para que la proxima pantalla que alguien cuelgue diga cual de las dos le
// falta en vez de "no se ve".

#include "Services/MeshPoints.h"
#include "Services/Monitors.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/SceneRenderer.h" // SubmeshMaterialPath
#include "Engine/Scene/Raycast.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Text.h"
#include "Engine/UI/Screens.h"

#include <cmath>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[r2] OK   " : L"[r2] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(int v) { return std::to_wstring(v); }

constexpr const char* kCrtPath = "StaticBody3D/monitor crt panel";

// La maqueta de la terminal, la misma que `CrtTerminal.cpp`. Repetida a
// proposito: si alguien cambia una y no la otra, esta comprobacion lo dice, que
// es justo lo que una constante compartida ocultaria.
constexpr int kCrtWidth = 180;
constexpr int kCrtHeight = 136;

// Los tres monitores de la sala. Cada uno cuelga de la submalla de su cristal,
// que es el caso dificil (una sola malla con la carcasa dentro).
constexpr const char* kMonitors[] = {
    "MapAnomalyPlayerRoom/MonitorIzq",
    "MapAnomalyPlayerRoom/MonitorCentral",
    "MapAnomalyPlayerRoom/MonitorDer",
};

bool IsIdentityMap(const ScreenBinding& b) {
    return std::fabs(b.uvMatrix.x - 1.0f) < 1e-6f && std::fabs(b.uvMatrix.y) < 1e-6f &&
           std::fabs(b.uvMatrix.z) < 1e-6f && std::fabs(b.uvMatrix.w - 1.0f) < 1e-6f &&
           std::fabs(b.uvOffset.x) < 1e-6f && std::fabs(b.uvOffset.y) < 1e-6f;
}

} // namespace

class R2Check : public IScript {
public:
    void OnUpdate(float) override {
        ++m_frames;

        // El CRT, en el frame 8: la escena esta cargada, las mallas resueltas y
        // el host ya corrio RenderAll, asi que la atadura tiene su textura. La
        // terminal arranca sola, sin esperar a nadie.
        if (m_frames == 8) MedirCrt();

        // LOS MONITORES DE LA SALA, EN CAMBIO, SE MIDEN CUANDO ESTAN
        // ENCENDIDOS, Y NO ES UN CAPRICHO.
        //
        // Hasta que la fase 1 los enciende, uno de los tres no tiene pantalla
        // atada: `M4Check` toma prestado un monitor para su carta de ajuste
        // porque hoy no queda ninguno libre con cristal, y lo suelta al
        // terminar. Es el monitor quien la reclama, al encenderse.
        //
        // La primera version de esto media en el frame 8 y daba "2 de 3". Era
        // un rojo correcto sobre una pregunta mal hecha: en el frame 8 todavia
        // no es verdad que los tres monitores esten en marcha, y no tiene por
        // que serlo.
        //
        // El `>= 8` no es decoracion: sin el, esta condicion se cumple en el
        // frame 1 -antes de que M4Check cuelgue nada- y entonces mediria justo
        // el instante en que todavia no hay prestamo. Pasaria siempre, y por
        // casualidad: bastaria con reordenar los scripts del nodo para que
        // empezara a fallar.
        if (!m_midioMonitores && m_frames >= 8 && Monitors::Count() >= 3 && TodosAtados()) {
            m_midioMonitores = true;
            MedirMonitores();
        }
    }

    void OnDestroy() override {
        Check(L"se llego a comprobar el CRT", m_corrio,
              m_corrio ? L"si" : L"NO - no se llego al frame 8");
        Check(L"los tres monitores de la sala llegaron a encenderse", m_midioMonitores,
              m_midioMonitores ? L"si"
                               : L"NO - alguno se quedo sin pantalla atada en los " +
                                     Num(m_frames) + L" frames de la corrida");
    }

private:
    // Los tres con su pantalla puesta. Es la condicion de "ya se puede medir",
    // no una comprobacion: lo que se comprueba es que llegue a cumplirse, y eso
    // se dice al final de la corrida.
    bool TodosAtados() const {
        if (!SceneService::HasScene()) return false;
        for (const char* path : kMonitors) {
            const GameObject* node = FindByPath(SceneService::Roots(), path);
            if (!node) return false;
            if (Screens::Bindings().For(*node).texture == TextureHandle::None) return false;
        }
        return true;
    }

    void MedirMonitores() {
        int conMapa = 0, conMaterial = 0, conSubmalla = 0, carcasaLimpia = 0;
        for (const char* path : kMonitors) {
            GameObject* node = FindByPath(SceneService::MutableRoots(), path);
            if (!node) continue;
            const ScreenBinding b = Screens::Bindings().For(*node);
            if (b.texture == TextureHandle::None) continue;
            if (b.submesh >= 0) ++conSubmalla;
            if (!IsIdentityMap(b)) ++conMapa;

            // EL MATERIAL TIENE QUE LLEGAR AL CRISTAL Y NO A LA CARCASA.
            //
            // Antes esto preguntaba por `node->materialPath`, y era la pregunta
            // correcta cuando un objeto solo podia tener un material. Con
            // materiales por submalla ya no lo es: un monitor que lleve el
            // material de pantalla EN EL OBJETO pasaria esa comprobacion y
            // pintaria la carcasa de blanco, que es el bug que esto viene a
            // impedir que vuelva.
            //
            // Lo que se mide ahora son las dos mitades: que la submalla del
            // cristal tenga material -sin el, el shader integrado ignora el mapa
            // de la UV y la interfaz sale estirada- y que las OTRAS no lo
            // tengan.
            MeshCache* meshes = SceneService::Meshes();
            if (!meshes || node->meshPath.empty()) continue;
            const MeshCache::Resolved mesh = meshes->Resolve(SceneService::ProjectRoot(), node->meshPath);
            if (!mesh.Valid()) continue;

            bool cristalConMaterial = false;
            bool algunaOtraConMaterial = false;
            int i = -1;
            for (const SubMesh& sub : mesh.mesh->submeshes) {
                ++i;
                const bool tiene = !SubmeshMaterialPath(*node, sub).empty();
                if (i == b.submesh) {
                    cristalConMaterial = tiene;
                } else if (tiene) {
                    algunaOtraConMaterial = true;
                }
            }
            if (cristalConMaterial) ++conMaterial;
            if (!algunaOtraConMaterial) ++carcasaLimpia;
        }
        Check(L"los tres monitores de la sala tienen su pantalla atada al cristal", conSubmalla == 3,
              Num(conSubmalla) + L" de 3 con submalla propia");
        Check(L"y el motor les midio el mapa de la UV", conMapa == 3,
              Num(conMapa) + L" de 3 con un mapa distinto de la identidad (la identidad seria no "
                             L"haber medido)");
        Check(L"y el cristal lleva material, sin el cual el shader no aplicaria ese mapa",
              conMaterial == 3, Num(conMaterial) + L" de 3 con material en SU submalla");
        Check(L"y la carcasa NO lo lleva, que es lo que la dejaba blanca", carcasaLimpia == 3,
              Num(carcasaLimpia) + L" de 3 con el resto de submallas en su color de origen");
    }

    void MedirCrt() {
        m_corrio = true;
        if (!SceneService::HasScene()) return;

        GameObject* crt = FindByPath(SceneService::MutableRoots(), kCrtPath);
        Check(L"el panel del CRT esta en la escena", crt != nullptr, Utf8ToWide(kCrtPath));
        if (!crt) return;

        // EL CRT OCULTO A PROPOSITO. Desde el 29 de septiembre `StaticBody3D`
        // (el CRT entero) esta desactivado en la escena, y asi se queda hasta
        // que se trabaje con el (R7): es enorme y tapa casi cualquier plano de la
        // sala. Con el padre inactivo `CrtTerminal` no arranca, asi que las siete
        // comprobaciones de abajo fallarian siempre - y una suite que falla
        // siempre lo mismo ensena a no leer sus fallos.
        //
        // Se SALTAN y se dice, con el numero: no cuentan como OK. Cuando el CRT
        // vuelva a estar activo, vuelven solas.
        for (const GameObject* n = crt; n; n = n->parent) {
            if (!n->active) {
                Log::Warn(L"[r2] SALTADAS 7 comprobaciones del CRT: " + Utf8ToWide(n->name) +
                          L" esta oculto en la escena (a proposito, hasta trabajar con el CRT)");
                return;
            }
        }

        const ScreenId screen = Screens::Find("Crt");
        Check(L"la terminal creo su pantalla, con la maqueta del original",
              screen != kNoScreen && Screens::Width(screen) == kCrtWidth &&
                  Screens::Height(screen) == kCrtHeight,
              Num(Screens::Width(screen)) + L"x" + Num(Screens::Height(screen)) + L", esperaba " +
                  Num(kCrtWidth) + L"x" + Num(kCrtHeight));

        const ScreenBinding binding = Screens::Bindings().For(*crt);
        Check(L"el CRT se colgo por submalla y no con -1", binding.submesh >= 0,
              L"submalla " + Num(binding.submesh) +
                  L" (-1 dejaria la UV cruda: el motor no mide con -1)");
        Check(L"y su panel lleva el material que aplica el mapa", !crt->materialPath.empty(),
              crt->materialPath.empty() ? L"NO - sin material, el shader integrado ignora "
                                          L"StraceScreenUv y la medida no sirve de nada"
                                        : crt->materialPath);

        // --- El camino del clic, entero -----------------------------------
        //
        // Un rayo derecho al panel desde delante. El origen no sale de una
        // camara del juego a proposito: durante la cinematica la camara esta
        // donde la secuencia la dejo, y una comprobacion que depende de eso
        // mide la cinematica en vez del picking.
        DirectX::XMFLOAT3 center{};
        const bool hayCentro = SubtreeCenterWorld(*crt, center);
        Check(L"se le encuentra el centro al panel del CRT", hayCentro,
              hayCentro ? L"(" + Num(static_cast<int>(center.x * 100)) + L", " +
                              Num(static_cast<int>(center.y * 100)) + L", " +
                              Num(static_cast<int>(center.z * 100)) + L") cm"
                        : L"NO - sin malla resuelta");
        if (!hayCentro) return;

        // Desde un metro delante, hacia el panel. El panel mira hacia -Z (la
        // camara del juego esta en Z negativo), asi que "delante" es restarle.
        Ray ray;
        ray.origin = DirectX::XMFLOAT3{center.x, center.y, center.z - 1.0f};
        ray.direction = DirectX::XMFLOAT3{0.0f, 0.0f, 1.0f};

        RaycastOptions options;
        options.trianglePrecision = true;
        std::vector<RaycastHit> hits;
        SceneService::RaycastAll(ray, hits, options);

        const RaycastHit* crtHit = nullptr;
        for (const RaycastHit& hit : hits) {
            if (hit.object == crt) {
                crtHit = &hit;
                break;
            }
        }
        Check(L"un rayo derecho al panel acierta en el panel", crtHit != nullptr,
              crtHit ? L"a " + Num(static_cast<int>(crtHit->distance * 100)) + L" cm"
                     : L"NO - el rayo no encontro el panel entre " + Num(static_cast<int>(hits.size())) +
                           L" aciertos");
        if (!crtHit) return;

        int px = 0, py = 0;
        const bool hayTexel = ScreenTexelAt(*crt, crtHit->uv, kCrtWidth, kCrtHeight, px, py);
        Check(L"y ese acierto se convierte en un pixel de la terminal", hayTexel,
              hayTexel ? L"texel (" + Num(px) + L", " + Num(py) + L")"
                       : L"NO - la UV cayo fuera del parche de la pantalla");
        if (!hayTexel) return;

        // El centro de la malla tiene que caer en el centro de la interfaz. La
        // tolerancia es generosa (un 12% del lado) porque el centro geometrico
        // de un panel CURVO no es exactamente el centro de su parche de UV, y
        // afinarla mas seria medir el modelado. Lo que esto descarta es lo que
        // de verdad pasa cuando la cadena esta mal: un texel en una esquina, o
        // espejado.
        const int dx = std::abs(px - kCrtWidth / 2);
        const int dy = std::abs(py - kCrtHeight / 2);
        Check(L"y ese pixel es el centro de la terminal, no una esquina",
              dx <= kCrtWidth / 8 && dy <= kCrtHeight / 8,
              L"(" + Num(px) + L", " + Num(py) + L"), centro (" + Num(kCrtWidth / 2) + L", " +
                  Num(kCrtHeight / 2) + L"), desvio (" + Num(dx) + L", " + Num(dy) + L")");
    }

    int m_frames = 0;
    bool m_corrio = false;
    bool m_midioMonitores = false;
};

AN0NALY_REGISTER_CHECK(R2Check)
