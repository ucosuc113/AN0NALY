// R4 (la secuencia de la fase 1), comprobada donde no se puede mirar.
//
// POR QUE ESTO NO SE VERIFICA CON UNA CAPTURA
//
// Los emisores estan AFUERA, y el exterior de AN0MALY esta a oscuras hasta que
// `outside_power.gd` lo enciende - que todavia no esta portado. O sea que hoy
// una captura de la cinematica muestra un ventanal negro, y un emisor que no
// sale de la pared se ve exactamente igual que uno que si.
//
// Asi que se mide: se guarda donde esta una pieza del emisor con el laser
// escondido y se compara despues de que la secuencia lo haya sacado. Es la
// misma comprobacion que R1Check le hace a la palanca, y por el mismo motivo -
// un movimiento que no ocurre no da error en ningun lado.
//
// Se apoya en que `R1Check` aprieta los botones de fase: esta corrida es una
// sola y las dos comprobaciones miran la misma partida.

#include "Services/Lasers.h"
#include "Services/Music.h"
#include "Services/OutsidePower.h"

#include "Engine/Audio/AudioService.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/Material.h"
#include "Engine/Rendering/SceneRenderer.h" // SubmeshMaterialPath, TransparentQueue
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Text.h"

#include <cmath>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[r4] OK   " : L"[r4] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(int v) { return std::to_wstring(v); }
std::wstring Num(float v) { return std::to_wstring(v); }

// La pieza del cuerpo de un emisor: es la que el movimiento saca de la pared.
constexpr const char* kProbePath = "Outside/Lasers/LaserLateral1/Inferior";

// La posicion de un nodo CON la escala de sus padres.
//
// `ComputeWorldPosition` no sirve aqui, y el motor lo dice: ignora a proposito
// toda la escala de la cadena, porque es lo que necesitan una camara, una luz o
// un gizmo ("donde esta y hacia donde mira"). Un emisor esta escalado a 0,15,
// asi que medir con ella daba el recorrido en unidades de MALLA - 10,86 en vez
// de 1,63 m - y la primera version de esta comprobacion fallo por eso. Para
// "cuanto se movio esto en metros" hace falta la matriz completa.
DirectX::XMFLOAT3 WorldPositionScaled(const GameObject& node) {
    DirectX::XMFLOAT3 out{};
    DirectX::XMStoreFloat3(&out, ComputeWorldMatrix(node).r[3]);
    return out;
}

float Distance(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

class R4Check : public IScript {
public:
    void OnUpdate(float delta) override {
        ++m_frames;

        // Frame 5: los emisores ya pasaron por su OnStart y la secuencia
        // todavia no empezo, asi que estan escondidos.
        if (m_frames == 5) {
            MedirEscondidos();
            MedirCristalDeLaRecamara();
        }

        // Y despues, en cuanto todos digan que estan encendidos.
        if (m_frames > 5 && !m_midioEncendidos && TodosEncendidos()) MedirEncendidos();

        // --- La musica ----------------------------------------------------
        //
        // NO en un frame fijo: `AudioCheck` tiene el audio prestado durante los
        // primeros segundos (ver Services/Music.h) y el fondo no empieza hasta
        // que lo suelta. Medir en el frame 240 medias el hueco: fallaba, y el
        // texto del fallo decia "no suena" cuando lo cierto era "todavia no le
        // toca".
        //
        // Asi que la cuenta arranca cuando el fondo arranca, y se mide 200
        // frames despues - mas que el fundido de entrada de 3 s.
        if (!m_musicaEmpezo && !Music::Held() && Music::BackgroundPlaying() &&
            AudioService::TrackPlaying()) {
            m_musicaEmpezo = true;
            m_tempranoT = AudioService::TrackTime();
        }
        if (m_musicaEmpezo && !m_midioMusica) m_musicaT += delta;
        // DOS muestras separadas, porque son dos preguntas: "hay una pista
        // puesta" y "el reloj de esa pista AVANZA". La primera se cumple con un
        // stream que no llego a decodificar nada y que el mezclador rellena con
        // silencio - que es exactamente la averia que un decodificador que no
        // llega produce, y no da error en ningun lado.
        // EN SEGUNDOS DE JUEGO Y NO EN FRAMES, porque el fundido tambien se
        // mide en segundos de juego. Contando frames, lo que se espera depende
        // de a que velocidad vaya la corrida: la primera version esperaba 200
        // frames y los media en el tramo rapido de la suite - dos segundos,
        // menos que el fundido de tres - asi que leia el bus a mitad de camino
        // y parecia que el fundido se quedaba corto. No se quedaba corto; la
        // pregunta estaba mal hecha.
        if (m_musicaEmpezo && !m_midioMusica && m_musicaT >= 4.0f) MedirMusica();
    }

    void MedirMusica() {
        m_midioMusica = true;

        Check(L"la musica de fondo esta sonando", AudioService::TrackPlaying(),
              AudioService::TrackPlaying() ? L"si" : L"NO - mirar el log por el stream");

        const double tarde = AudioService::TrackTime();
        Check(L"y su reloj avanza de verdad", tarde > m_tempranoT + 2.0,
              L"de " + Num(static_cast<float>(m_tempranoT)) + L" s a " +
                  Num(static_cast<float>(tarde)) + L" s en " + Num(m_musicaT) + L" s de juego");

        // El bus es la envolvente del fundido. Arranca en -60 y tiene que haber
        // subido; sin comprobarlo, una pista puesta con el bus en silencio pasa
        // por "hay musica".
        // A los 4 s el fundido de 3 s tiene que estar TERMINADO, no a medias:
        // "salio del silencio" lo cumpliria un fundido que se quedo a -20 dB.
        //
        // "Puesto del todo" es el nivel del ajuste de volumen de musica del
        // jugador (Settings), no 0 dB: desde R6-d el fundido sube hasta ahi.
        const float bus = AudioService::BusVolumeDb(AudioBus::Music);
        Check(L"y el fundido de entrada termino, no se quedo a medias", bus > Music::LevelDb() - 0.5f,
              Num(bus) + L" dB de " + Num(Music::LevelDb()) + L" esperado, tras " + Num(m_musicaT) +
                  L" s (el fundido dura 3)");

        // La distincion que da sentido al servicio: el fondo OCUPA el hueco de
        // la pista -el motor solo tiene uno- pero no ES una pista de fase, asi
        // que nadie tiene que sincronizar una cinematica con el.
        Check(L"pero el fondo no se hace pasar por una pista de fase",
              !Music::TrackLive() && Music::TrackTime() < 0.0,
              L"TrackLive=" + std::wstring(Music::TrackLive() ? L"si" : L"no") + L", TrackTime=" +
                  Num(static_cast<float>(Music::TrackTime())) +
                  L" (el motor contesta " + Num(static_cast<float>(AudioService::TrackTime())) + L")");

        Check(L"y el servicio sabe que el fondo es suyo", Music::BackgroundPlaying(),
              Music::BackgroundPlaying() ? L"si" : L"NO");
    }

    void OnDestroy() override {
        Check(L"se llego a comprobar la musica", m_midioMusica,
              m_midioMusica ? L"si"
                            : (!m_musicaEmpezo
                                   ? L"NO - el fondo no llego a sonar en toda la corrida"
                                   : L"NO - empezo, pero la corrida no llego a los 4 s de juego "
                                     L"siguientes (van " + Num(m_musicaT) + L")"));

        Check(L"la secuencia llego a encender todos los emisores", m_midioEncendidos,
              m_midioEncendidos ? L"si"
                                : L"NO - se quedaron en " + Num(EncendidosAhora()) + L" de " +
                                      Num(Lasers::Count()));
    }

private:
    static bool TodosEncendidos() {
        if (Lasers::Count() == 0) return false;
        for (const Laser* laser : Lasers::Lateral()) {
            if (laser->Stage() != LaserStage::Online) return false;
        }
        for (const Laser* laser : Lasers::Diagonal()) {
            if (laser->Stage() != LaserStage::Online) return false;
        }
        return true;
    }

    static int EncendidosAhora() {
        int n = 0;
        for (const Laser* laser : Lasers::Lateral()) n += laser->Stage() == LaserStage::Online;
        for (const Laser* laser : Lasers::Diagonal()) n += laser->Stage() == LaserStage::Online;
        return n;
    }

    // EL CRISTAL DE LA RECAMARA, que es la unica malla mixta de la sala: el
    // cuerpo de un emisor tiene nueve submallas de metal y una de cristal.
    //
    // Por que se comprueba aqui y no mirando una captura: lo que puede fallar no
    // se ve. Si la cola de transparentes decidiera por OBJETO -como hacia antes
    // de que existieran los materiales por submalla- el cristal se dibujaria en
    // el pase opaco, y un cristal al 15% dibujado como opaco se ve como un
    // cristal algo raro, no como un error. Lo que esto mide es el REPARTO.
    void MedirCristalDeLaRecamara() {
        const GameObject* cuerpo =
            FindByPath(SceneService::Roots(), "Outside/Lasers/LaserLateral1/Inferior");
        if (!cuerpo) {
            Check(L"el cuerpo del emisor esta en la escena", false,
                  L"Outside/Lasers/LaserLateral1/Inferior");
            return;
        }

        MaterialCache* materiales = SceneService::Materials();
        MeshCache* mallas = SceneService::Meshes();
        if (!materiales || !mallas) {
            Check(L"hay caches de material y de malla para mirar el emisor", false, L"faltan");
            return;
        }
        const MeshCache::Resolved malla = mallas->Resolve(SceneService::ProjectRoot(), cuerpo->meshPath);
        if (!malla.Valid()) {
            Check(L"la malla del emisor se resuelve", false, cuerpo->meshPath);
            return;
        }

        // Cuantas submallas caen de cada lado, con la MISMA cuenta que hace el
        // renderer.
        int opacas = 0, transparentes = 0;
        for (const SubMesh& sub : malla.mesh->submeshes) {
            const std::wstring& ruta = SubmeshMaterialPath(*cuerpo, sub);
            const MaterialCache::Resolved r = materiales->Resolve(SceneService::ProjectRoot(), ruta);
            const bool esTransparente =
                !ruta.empty() && r.material != nullptr && r.material->albedoColor.w < 0.999f;
            if (esTransparente) {
                ++transparentes;
            } else {
                ++opacas;
            }
        }
        Check(L"el cuerpo del emisor es una malla MIXTA", transparentes == 1 && opacas > 1,
              Num(opacas) + L" submallas opacas y " + Num(transparentes) + L" transparente");

        // Y que la cola se quede con ella SIN quedarse el nodo entero, que es la
        // diferencia que importa: si devolviera true, el host no dibujaria el
        // metal y el emisor desapareceria salvo su cristal.
        TransparentQueue cola;
        const bool enteroSuyo =
            cola.Enqueue(*materiales, SceneService::ProjectRoot(), *cuerpo,
                         ComputeWorldMatrix(*cuerpo), false, true, DirectX::XMFLOAT3{0.0f, 0.0f, 0.0f});
        Check(L"la cola se queda con su cristal", cola.Count() == 1,
              Num(cola.Count()) + L" nodos encolados");
        Check(L"pero NO con el nodo entero, o el metal no lo dibujaria nadie", !enteroSuyo,
              enteroSuyo ? L"devolvio true (se lo quedo entero)" : L"devolvio false, como debe");
    }

    void MedirEscondidos() {
        Check(L"los siete emisores se registraron solos", Lasers::Count() == 7,
              Num(Lasers::Count()) + L" registrados: " + Num(static_cast<int>(Lasers::Lateral().size())) +
                  L" laterales y " + Num(static_cast<int>(Lasers::Diagonal().size())) + L" diagonales");

        // Escondidos ANTES de que la secuencia corra. Es lo que impide que un
        // emisor que nunca se movio pase por uno que subio: si arrancara ya
        // fuera, la medida de despues no probaria nada.
        int escondidos = 0;
        for (const Laser* laser : Lasers::Lateral()) escondidos += laser->Stage() == LaserStage::Hidden;
        for (const Laser* laser : Lasers::Diagonal()) escondidos += laser->Stage() == LaserStage::Hidden;
        Check(L"y arrancan escondidos dentro de la pared", escondidos == Lasers::Count(),
              Num(escondidos) + L" de " + Num(Lasers::Count()));

        // El exterior, apagado y agrupado en filas. Se mide igual que los
        // emisores y por una razon todavia mas fuerte: el exterior solo se ve a
        // traves del ventanal, y el motor dibuja ese cristal OPACO (no hay
        // mezcla alfa en geometria del mundo). O sea que hoy no hay ninguna
        // captura desde la que se pueda ver si estas luces prendieron.
        Check(L"el exterior arranca apagado, en filas", OutsidePower::RowCount() == 4 &&
                                                            OutsidePower::LightCount() == 16 &&
                                                            !OutsidePower::On(),
              Num(OutsidePower::RowCount()) + L" filas, " + Num(OutsidePower::LightCount()) +
                  L" luces, encendido=" + (OutsidePower::On() ? L"si" : L"no"));
        m_luzApagada = TotalIntensidadExterior();
        Check(L"y con todas sus luces en cero", m_luzApagada < 0.001f,
              L"suma de intensidades: " + Num(m_luzApagada));

        const GameObject* probe = FindByPath(SceneService::Roots(), kProbePath);
        m_tieneProbe = probe != nullptr;
        Check(L"la pieza que se va a medir esta en la escena", m_tieneProbe, Utf8ToWide(kProbePath));
        if (probe) m_escondido = WorldPositionScaled(*probe);
    }

    // EL PLASMA, medido cuando los siete estan encendidos.
    //
    // Lo que importa comprobar es la propiedad que hizo falta un paquete de
    // motor para tener: que cada emisor tiene SU copia del material. Si algun
    // dia la copia dejara de serlo -por ejemplo, alguien vuelve a escribir por
    // ruta- los siete seguirian encendiendose, del mismo color y a la vez, y
    // en una captura de la sala eso se ve "bien". Lo que delata el fallo es
    // que un lateral y un diagonal tengan el mismo color, o que el `.strmat`
    // del disco haya cambiado.
    void MedirPlasma() {
        MaterialCache* materiales = SceneService::Materials();
        const std::vector<Laser*>& todos = Lasers::All();
        if (!materiales || todos.empty()) {
            Check(L"hay emisores y cache de materiales para mirar el plasma", false, L"faltan");
            return;
        }

        int conCopia = 0, llenos = 0, conEsferas = 0;
        const Material* lateral = nullptr;
        const Material* diagonal = nullptr;
        for (const char* nombre : {"LaserLateral1", "LaserLateral2", "LaserLateral3", "LaserDiagonal1",
                                   "LaserDiagonal2", "LaserDiagonal3", "LaserDiagonal4"}) {
            const std::string ruta = std::string("Outside/Lasers/") + nombre + "/Inferior";
            const GameObject* cuerpo = FindByPath(SceneService::Roots(), ruta);
            if (!cuerpo) continue;
            const Material* nucleo = nullptr;
            for (const GameObject::RuntimeMaterial& r : cuerpo->runtimeMaterials) {
                if (r.materialName == "Material.001") nucleo = r.material.get();
            }
            if (nucleo) {
                ++conCopia;
                if (nucleo->userParams[0].x > 0.99f) ++llenos;
                if (std::string(nombre).rfind("LaserDiagonal", 0) == 0) {
                    diagonal = nucleo;
                } else {
                    lateral = nucleo;
                }
            }
            bool bola = false, halo = false;
            for (const auto& hijo : cuerpo->children) {
                if (hijo && hijo->name == "PlasmaBall") bola = true;
                if (hijo && hijo->name == "PlasmaHalo") halo = true;
            }
            if (bola && halo) ++conEsferas;
        }

        Check(L"cada emisor tiene SU copia del material del nucleo", conCopia == 7,
              Num(conCopia) + L" de 7");
        Check(L"y encendidos, los siete nucleos estan llenos", llenos == 7, Num(llenos) + L" de 7");
        Check(L"cada recamara tiene su bola y su halo", conEsferas == 7, Num(conEsferas) + L" de 7");

        const bool distintos = lateral && diagonal &&
                               std::fabs(lateral->userParams[4].x - diagonal->userParams[4].x) > 0.1f;
        Check(L"un lateral y un diagonal comparten .strmat y tienen colores distintos", distintos,
              lateral && diagonal ? L"medio lateral r=" + Num(lateral->userParams[4].x) + L", diagonal r=" +
                                        Num(diagonal->userParams[4].x)
                                  : L"falta alguno de los dos");

        // Y el material COMPARTIDO sigue como esta en el disco: carga cero y el
        // azul de serie. Si esto falla, alguien esta escribiendo por ruta.
        const Material* compartido =
            materiales->Resolve(SceneService::ProjectRoot(), L"Assets/Materials/PlasmaCore.strmat").material;
        const bool intacto = compartido && compartido->userParams[0].x == 0.0f &&
                             std::fabs(compartido->userParams[4].x - 0.12f) < 0.001f;
        Check(L"y el .strmat compartido no se entero de nada", intacto,
              compartido ? L"carga=" + Num(compartido->userParams[0].x) + L" medio r=" +
                               Num(compartido->userParams[4].x) + L" (en el disco: 0 y 0.12)"
                         : L"no se resolvio");

        // El halo SUMA luz: su material es aditivo, y eso lo manda entero a la
        // cola de transparentes aunque su alfa valga 1.
        const GameObject* halo = FindByPath(SceneService::Roots(), "Outside/Lasers/LaserLateral1/Inferior/PlasmaHalo");
        bool aLaCola = false;
        if (halo) {
            TransparentQueue cola;
            aLaCola = cola.Enqueue(*materiales, SceneService::ProjectRoot(), *halo, ComputeWorldMatrix(*halo),
                                   false, true, DirectX::XMFLOAT3{0.0f, 0.0f, 0.0f});
        }
        Check(L"el halo es aditivo y va entero a la cola de transparentes", aLaCola,
              halo ? (aLaCola ? L"si" : L"no, se dibujaria opaco") : L"no hay halo");
    }

    void MedirEncendidos() {
        m_midioEncendidos = true;
        MedirPlasma();
        // Para cuando los emisores estan encendidos, el barrido del exterior
        // ya paso hace rato: es lo primero de la secuencia.
        const float encendido = TotalIntensidadExterior();
        Check(L"el exterior se encendio durante la secuencia",
              OutsidePower::On() && encendido > 0.1f,
              L"suma de intensidades: " + Num(m_luzApagada) + L" -> " + Num(encendido));

        Check(L"los siete emisores terminan encendidos", TodosEncendidos(),
              Num(EncendidosAhora()) + L" de " + Num(Lasers::Count()) + L" en el frame " + Num(m_frames));
        if (!m_tieneProbe) return;

        const GameObject* probe = FindByPath(SceneService::Roots(), kProbePath);
        if (!probe) return;
        const float recorrido = Distance(WorldPositionScaled(*probe), m_escondido);

        // El cuerpo del emisor mide poco mas de metro y medio (10,86 unidades de
        // malla por la escala 0,15) y sale entero. Se
        // comprueba un rango ancho a proposito: el numero exacto sale de la
        // malla y reimportarla es un cambio legitimo. Lo que NO puede pasar es
        // que sea cero - el emisor no se movio - ni diez metros, que seria la
        // escala mal aplicada, que es el error facil aqui.
        Check(L"y su cuerpo salio de verdad de la pared", recorrido > 0.2f && recorrido < 5.0f,
              L"se movio " + Num(recorrido) + L" m desde escondido");
    }

    // La suma de las intensidades de las luces del exterior. Una sola cifra
    // alcanza: lo que se comprueba es que pasen de cero a algo, no cual.
    static float TotalIntensidadExterior() {
        const GameObject* root = FindByPath(SceneService::Roots(), "Outside/OutsideLights");
        if (!root) return 0.0f;
        float total = 0.0f;
        for (const auto& child : root->children) {
            if (child && child->light) total += child->light->intensity;
        }
        return total;
    }

    int m_frames = 0;
    double m_tempranoT = -1.0;
    bool m_musicaEmpezo = false;
    float m_musicaT = 0.0f;
    bool m_midioMusica = false;
    float m_luzApagada = 0.0f;
    bool m_tieneProbe = false;
    bool m_midioEncendidos = false;
    DirectX::XMFLOAT3 m_escondido{0.0f, 0.0f, 0.0f};
};

AN0NALY_REGISTER_CHECK(R4Check)
