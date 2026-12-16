// R5 (las fases 2 y 3), comprobada donde no se puede mirar.
//
// POR QUE ESTO NO SE VERIFICA SOLO CON UNA CAPTURA
//
// Una captura dice si el escudo SE VE, y eso hace falta y se hace aparte. Lo
// que no dice es nada de lo que esta cinematica es: que la semilla haya crecido
// de 4 a 24 cm y no de golpe, que los siete emisores hayan respondido a los
// bombos, que el exterior haya bajado al 45%, que los planos de camara apunten
// al escudo y no a la pared de al lado, y que la simulacion se haya enterado en
// el compas correcto. Ocho de esas nueve cosas son un numero cambiando en el
// tiempo; una imagen fija no puede contestar por ninguna.
//
// SE MIDE LO QUE ESTA CORRIENDO, SIN TOCARLO
//
// Esta comprobacion no aprieta el boton 02 (de eso ya se encarga R1Check, que
// abre las tres fases) y no cambia de vista ni para la musica. Observa: guarda
// maximos mientras la cinematica corre y contesta cuando la fase termina. Mover
// la camara para comprobar una vista dejaria la prueba interfiriendo con lo que
// mide, que es como se llega a una suite que falla segun el orden de sus
// scripts.
//
// LA FASE 3, QUE ES MEDIO INVISIBLE A PROPOSITO
//
// Su mitad vistosa es el agujero negro, y eso es R3. Lo que R5-b entrega es lo
// que pasa ALREDEDOR: la sala que se apaga tubo por tubo, el exterior que se va
// detras, el escudo comprimiendose sobre su semilla hasta que implosiona, y la
// sala que vuelve al 75% al final. Ninguna de esas cinco cosas se puede ver en
// una captura -son un numero cambiando en el tiempo, y ademas pasan a oscuras-
// asi que se miden aqui o no se miden.
//
// LA MEDIDA DE LAS VISTAS, EN SITU
//
// Los tres planos (CineCenter, CineWide, CineLow) se calculan de la posicion
// del escudo, y lo que hay que comprobar es la CONVENCION DE ANGULOS del motor
// - que es exactamente donde el puerto del mapa UV ya se equivoco una vez, con
// una camara mirando al lado opuesto. Asi que cuando la cinematica esta en uno
// de esos planos, se mide el angulo entre el frente de la camara y la direccion
// al escudo. Cero grados es correcto; 180 es el error clasico de traducir un
// motor diestro a uno zurdo, y no se parece a nada mas.

#include "Services/Lasers.h"
#include "Services/Lighting.h"
#include "Services/Music.h"
#include "Services/OutsidePower.h"
#include "Services/Shield.h"
#include "Services/Views.h"
#include "Services/GameWorld.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[r5] OK   " : L"[r5] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(int v) { return std::to_wstring(v); }
std::wstring Num(float v) { return std::to_wstring(v); }

constexpr const char* kShieldPath = "Outside/GravityShield";

// La suma de las intensidades de las luces de cabezal de los siete emisores.
// Una sola cifra alcanza: lo que se comprueba es que pasen de cero a algo y que
// los golpes la muevan, no cual es.
float TotalLaserLight() {
    float total = 0.0f;
    for (const Laser* laser : Lasers::All()) total += laser->LightIntensity();
    return total;
}

// El angulo, en grados, entre el frente de la camara y la direccion al escudo.
bool AngleToShield(float& outDegrees) {
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    const GameObject* shield = FindByPath(SceneService::Roots(), kShieldPath);
    if (!camera || !shield) return false;

    const DirectX::XMFLOAT3 eye = ComputeWorldPosition(*camera);
    const DirectX::XMFLOAT3 target = ComputeWorldPosition(*shield);
    const DirectX::XMFLOAT3 forward = ComputeWorldForward(*camera);

    DirectX::XMFLOAT3 to{target.x - eye.x, target.y - eye.y, target.z - eye.z};
    const float length = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
    if (length < 1e-4f) return false;
    to = {to.x / length, to.y / length, to.z / length};

    const float dot = std::clamp(forward.x * to.x + forward.y * to.y + forward.z * to.z, -1.0f, 1.0f);
    outDegrees = std::acos(dot) * 57.2957795f;
    return true;
}

bool IsCineView(const std::string& view) {
    return view == "CineCenter" || view == "CineWide" || view == "CineLow";
}

} // namespace

class R5Check : public IScript {
public:
    void OnUpdate(float delta) override {
        ++m_frames;
        // LOS SEGUNDOS DE JUEGO, QUE SON LA UNIDAD DE VERDAD.
        //
        // La corrida se pide en FRAMES (`--frames N`) y la cinematica dura
        // SEGUNDOS, asi que cuantos frames hacen falta depende de lo rapido que
        // vaya la maquina - y eso cambia entre corridas en la misma. Medido
        // aqui: 3600 frames fueron 143 s en una corrida y 91 s en la siguiente.
        //
        // Mientras `--frames` sea lo unico que hay, este contador es lo que
        // convierte "se quedo a medias" en un numero accionable: dice cuanto
        // duro la corrida y cuanto necesitaba.
        m_gameT += delta;

        // Frame 5: el escudo y los emisores ya pasaron por su instalacion y la
        // fase 2 no puede haber empezado (R1Check aprieta la 1 en el 10).
        if (m_frames == 5) MedirEnReposo();

        // --- Lo que hay que mirar MIENTRAS corre --------------------------
        m_seedMax = std::max(m_seedMax, Shield::SeedSize());
        m_energyMax = std::max(m_energyMax, Shield::SeedEnergy());
        m_densityMax = std::max(m_densityMax, Shield::Density());
        m_glowMax = std::max(m_glowMax, Shield::GlowIntensity());
        m_ripples = Shield::Ripples();
        m_ondasVivasMax = std::max(m_ondasVivasMax, Shield::RipplesAlive());
        if (Shield::Visible()) {
            const float light = TotalLaserLight();
            m_laserMax = std::max(m_laserMax, light);
            if (m_laserMin < 0.0f) m_laserMin = light;
            m_laserMin = std::min(m_laserMin, light);
            m_outsideMin = std::min(m_outsideMin, OutsidePower::Level());
            if (Music::TrackLive()) m_huboPista = true;
        }

        // Los planos de la cinematica, medidos cuando la camara esta en uno.
        if (IsCineView(Views::Current())) {
            float degrees = 0.0f;
            if (AngleToShield(degrees)) {
                m_peorAngulo = std::max(m_peorAngulo, degrees);
                ++m_framesEnPlano;
            }
        }

        // --- La fase 3, desde que la 2 esta hecha -------------------------
        //
        // Se separan de los de arriba a proposito: los de la fase 2 se leen en
        // cuanto esa fase termina, y si siguieran acumulando, el maximo de
        // semilla de la 3 (0,26) contestaria por el de la 2 (0,24). Dos fases
        // midiendo sobre el mismo contador es como una prueba pasa por el
        // motivo equivocado.
        if (GameWorld::Panel().Phase() >= 2) {
            m_compresionMax = std::max(m_compresionMax, Shield::Compression());
            m_semilla3Max = std::max(m_semilla3Max, Shield::SeedSize());
            // El minimo DESPUES de haber crecido: antes de la compresion la
            // semilla viene de la fase 2 y vale 0,16, asi que un minimo tomado
            // desde el principio mediria eso y no la implosion.
            if (m_semilla3Max > 0.24f) m_semilla3Min = std::min(m_semilla3Min, Shield::SeedSize());
            m_salaMin = std::min(m_salaMin, Lighting::RoomLightTotal());
            if (Lighting::BlackedOut()) m_huboApagon = true;
        }

        // Y el balance, en cuanto el panel diga que la fase 2 esta hecha.
        if (!m_midio && GameWorld::Panel().Phase() >= 2) MedirAlTerminar();
        if (!m_midio3 && GameWorld::Panel().Phase() >= 3) MedirFaseTres();

        // LA VUELTA DE LA SALA SE MIDE MEDIO SEGUNDO DESPUES, Y ESTO ES UN
        // ERROR QUE LA CORRIDA ENCONTRO.
        //
        // La primera version la media en el mismo sitio que todo lo demas, o
        // sea 18 ms despues de que la secuencia lanzara `RoomOn`. Y `RoomOn` no
        // es instantanea: son cinco tirones de fluorescente de 0,05 s cada uno,
        // asi que lo que se leia era el PRIMER paso - 0,8 de 0,75 = 0,60 - y la
        // prueba fallaba diciendo que la sala habia vuelto al 60%.
        //
        // La sala estaba bien; la pregunta estaba mal hecha. Medir en el
        // instante en que algo ARRANCA una animacion de un cuarto de segundo no
        // mide el resultado, mide el primer fotograma - y el numero que sale
        // parece un valor de verdad, que es lo que lo hace peligroso.
        //
        // Medio segundo es el doble de lo que dura el tiron. No se espera a que
        // "se estabilice" porque eso no distingue una vuelta que termino de una
        // que nunca empezo.
        if (m_midio3 && !m_midioVuelta && m_gameT >= m_t3 + 0.5f) MedirVuelta();
    }

    void OnDestroy() override {
        Check(L"se llego a comprobar la fase 2", m_midio,
              m_midio ? L"si en el segundo " + Num(m_t2) + L" de la corrida"
                      : L"NO - la corrida duro " + Num(m_gameT) + L" s de juego en " +
                            Num(m_frames) + L" frames, y termino con el panel en la fase " +
                            Num(GameWorld::Panel().Phase()) +
                            L". La fase 2 termina sobre los 135 s: hacen falta mas FRAMES, y "
                            L"cuantos depende de a que velocidad vaya esta maquina");

        // Las DOS cosas: que la fase 3 se midiera, y que se llegara a medir su
        // vuelta medio segundo despues. Sin la segunda, una corrida que se corta
        // justo ahi daria por buena una vuelta que nadie miro.
        Check(L"se llego a comprobar la fase 3", m_midio3 && m_midioVuelta,
              m_midio3 && m_midioVuelta
                  ? L"si en el segundo " + Num(m_t3) + L" de la corrida"
                  : (m_midio3 ? L"a medias - la corrida se corto en los " + Num(m_gameT) +
                                    L" s, antes de poder mirar la vuelta de la sala"
                              : L"NO - la corrida duro " + Num(m_gameT) + L" s de juego en " +
                                    Num(m_frames) + L" frames. La fase 3 termina sobre los 225 s"));
    }

private:
    void MedirEnReposo() {
        Check(L"el escudo esta en la escena, con sus tres piezas", Shield::Ready(),
              Shield::Ready() ? L"Shell, Seed y Glow" : L"NO - mirar el log de la instalacion");

        // Escondido y en cero ANTES de la fase. Es lo que impide que un escudo
        // que nunca se formo pase por uno que si: si arrancara visible, la
        // medida de despues no probaria nada.
        Check(L"y arranca escondido y en cero",
              !Shield::Visible() && Shield::SeedSize() < 0.001f && Shield::Density() < 0.001f &&
                  Shield::GlowIntensity() < 0.001f,
              L"visible=" + std::wstring(Shield::Visible() ? L"si" : L"no") + L", semilla " +
                  Num(Shield::SeedSize()) + L" m, densidad " + Num(Shield::Density()) +
                  L", luz " + Num(Shield::GlowIntensity()));

        // LA LUZ DE LOS EMISORES, QUE ESTABA ENCENDIDA Y NADIE LA TOCABA.
        //
        // Esta es la comprobacion de un bug real de R4: los siete emisores
        // traen `Inferior/OmniLight3D` y el script buscaba la luz entre sus
        // hijos DIRECTOS, asi que nunca la encontraba y las siete se quedaban a
        // 1,0 desde que cargaba la escena - con el emisor escondido dentro de la
        // pared. No daba error en ningun sitio.
        Check(L"los emisores arrancan sin luz de cabezal", TotalLaserLight() < 0.001f,
              L"suma de intensidades: " + Num(TotalLaserLight()) + L" en " + Num(Lasers::Count()) +
                  L" emisores");
    }

    // LOS HACES TERMINAN EN EL ESCUDO.
    //
    // Se mide el extremo de cada haz contra el centro, porque la forma de fallar
    // no da error en ningun sitio: un haz que pasa de largo en una captura se ve
    // como un haz algo torcido. Ya lo encontro una vez - la primera version
    // mandaba el haz por el eje del emisor, que en los cuatro diagonales esta
    // desviado hasta 14,5 grados, y pasaban a entre 52 y 75 cm del centro.
    void MedirHaces() {
        const DirectX::XMFLOAT3 centro = Shield::Center();
        int activos = 0, llegan = 0;
        float peor = 0.0f;
        for (const char* nombre : {"LaserLateral1", "LaserLateral2", "LaserLateral3", "LaserDiagonal1",
                                   "LaserDiagonal2", "LaserDiagonal3", "LaserDiagonal4"}) {
            const GameObject* haz =
                FindByPath(SceneService::Roots(), std::string("Outside/Lasers/") + nombre + "/Beam");
            if (!haz || !haz->active) continue;
            ++activos;
            // El extremo lejano del cilindro: y = +0,5 en su espacio.
            DirectX::XMFLOAT3 punta{};
            DirectX::XMStoreFloat3(&punta, DirectX::XMVector3Transform(DirectX::XMVectorSet(0.0f, 0.5f, 0.0f, 1.0f),
                                                                       ComputeWorldMatrix(*haz)));
            const float dx = punta.x - centro.x, dy = punta.y - centro.y, dz = punta.z - centro.z;
            const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
            peor = std::max(peor, d);
            if (d < 0.05f) ++llegan;
        }
        Check(L"al terminar la fase 2 los siete haces estan disparados", activos == 7, Num(activos) + L" de 7");
        Check(L"y cada uno termina en el centro del escudo", llegan == 7 && activos == 7,
              Num(llegan) + L" de 7 a menos de 5 cm; el peor a " + Num(peor * 100.0f) + L" cm");
    }

    void MedirAlTerminar() {
        m_midio = true;
        m_t2 = m_gameT;
        MedirHaces();
        ReactorSim& sim = GameWorld::Sim();

        Check(L"la semilla crecio hasta su tamano del climax", m_seedMax > 0.2f && m_seedMax < 0.4f,
              L"llego a " + Num(m_seedMax) + L" m (la secuencia pide 0,24)");

        Check(L"y su energia llego a la del climax", m_energyMax > 1.8f,
              L"llego a " + Num(m_energyMax) + L" (la secuencia pide 2,0)");

        Check(L"el campo se cargo", m_densityMax > 0.7f,
              L"densidad maxima " + Num(m_densityMax) + L" (la secuencia pide 0,85)");

        // LO QUE HACE QUE ESTO LLEGUE A LA SALA. El escudo sin luz seria un
        // escudo que se forma en un sitio donde no pasa nada.
        Check(L"y el escudo llego a iluminar la sala", m_glowMax > 0.5f,
              L"la luz del centro llego a " + Num(m_glowMax));

        Check(L"los emisores encendieron su luz de cabezal", m_laserMax > 0.5f,
              L"suma de intensidades: hasta " + Num(m_laserMax));

        // Los golpes. Se compara el maximo contra el minimo DURANTE la fase: un
        // emisor que enciende y se queda fijo da los dos iguales, y es
        // exactamente lo que pasaria si `Pulse` no llegara a la luz.
        Check(L"y los bombos se les notan", m_laserMax > m_laserMin * 1.2f + 0.01f,
              L"entre " + Num(m_laserMin) + L" y " + Num(m_laserMax) + L" durante la fase");

        Check(L"el exterior bajo para que resalte el escudo",
              Lighting::Dimmed() && m_outsideMin < 0.6f,
              L"el nivel del exterior bajo a " + Num(m_outsideMin) + L" (se pide 0,45)");

        // Las ondas y la reticula NO se pintan hoy (ver Services/Shield.h). Lo
        // que se comprueba es que la cinematica las PIDA en sus compases: es lo
        // que hara que el dia que se puedan pintar no haya que volver a
        // averiguar donde iban.
        Check(L"la cinematica pidio sus ondas y tejio la reticula",
              m_ripples >= 10 && Shield::Build() > 0.9f,
              Num(m_ripples) + L" ondas pedidas (la secuencia tiene 13) y reticula al " +
                  Num(Shield::Build()));

        Check(L"la simulacion tiene el escudo en linea y ya no formandose",
              sim.shieldOnline && !sim.shieldForming,
              L"online=" + std::wstring(sim.shieldOnline ? L"si" : L"no") + L", formandose=" +
                  std::wstring(sim.shieldForming ? L"si" : L"no"));

        // Los planos. El angulo es la comprobacion de la convencion de angulos
        // del motor; el 180 es el error de traducir un motor diestro a uno
        // zurdo, que ya mordio una vez.
        Check(L"los planos de la cinematica apuntan al escudo",
              m_framesEnPlano > 0 && m_peorAngulo < 12.0f,
              m_framesEnPlano == 0
                  ? L"NO se llego a ninguno de los tres planos"
                  : L"peor desvio " + Num(m_peorAngulo) + L" grados en " + Num(m_framesEnPlano) +
                        L" frames de plano cinematico");

        Check(L"la cinematica corrio contra su propia pista, no contra el fondo", m_huboPista,
              m_huboPista ? L"si" : L"NO - fue por cronometro; mirar el log por Interfacing.mp3");

        // --- QUE LO QUE EL JUEGO CALCULA LLEGUE AL SHADER ------------------
        //
        // Esta es la comprobacion del cambio de motor de R3
        // (`SceneService::Materials()`), y se hace leyendo el material DE
        // VUELTA en vez de creyendole al servicio. La diferencia importa: que
        // `Shield::Density()` valga 0,85 dice lo que el juego cree, y lo que
        // hay que saber es si eso llego al `Material` que el renderer va a leer
        // este frame. Son dos cosas distintas y solo la segunda se ve.
        //
        // Sin esto, el modo de fallar seria mudo: el shader se anima solo con
        // `Time.x`, asi que un escudo que no recibe NADA sigue teniendo
        // reticula y borde, y se PARECE a uno que funciona.
        MaterialCache* materials = SceneService::Materials();
        Material* shell = materials ? materials->GetMutable(L"Assets/Materials/Shield.strmat")
                                    : nullptr;
        const float enElMaterial = shell ? shell->userParams[0].y : -1.0f;
        Check(L"y lo que el juego calcula llega al material del escudo",
              Shield::DrivingMaterial() && shell != nullptr &&
                  std::fabs(enElMaterial - Shield::Density()) < 0.001f,
              shell ? L"densidad " + Num(Shield::Density()) + L" en el juego, " +
                          Num(enElMaterial) + L" en el material"
                    : L"NO hay MaterialCache o el material no esta resuelto");

        // Y las ondas, que son el otro uniform. Se comprueba que alguna llegara
        // a estar VIVA, no solo que se pidieran: `Ripples()` cuenta llamadas y
        // `RipplesAlive()` cuenta frentes en el aire, que es lo que el shader
        // pinta.
        Check(L"y sus ondas llegan a estar vivas, no solo pedidas", m_ondasVivasMax > 0,
              Num(m_ondasVivasMax) + L" ondas a la vez como maximo, de " + Num(m_ripples) +
                  L" pedidas (hay 4 huecos)");
    }

    // La vuelta de la sala, medida cuando su tiron ya termino (ver OnUpdate).
    void MedirVuelta() {
        m_midioVuelta = true;
        const float sala = Lighting::RoomLightTotal();
        const float esperado = Lighting::RoomLightFull() * 0.75f;
        Check(L"y al terminar vuelve la sala al 75%, sin el exterior",
              sala > esperado * 0.95f && sala < esperado * 1.05f && !OutsidePower::On(),
              L"la sala quedo en " + Num(sala) + L" de " + Num(esperado) + L" esperado, " +
                  Num(m_gameT - m_t3) + L" s despues de que la fase la pidiera");
    }

    void MedirFaseTres() {
        m_midio3 = true;
        m_t3 = m_gameT;
        ReactorSim& sim = GameWorld::Sim();

        // EL APAGON. La sala tiene que haber llegado a CERO, no a poco: el
        // original apaga los tubos del todo, y una sala que se queda al 10%
        // parecia correcta en el log y se ve como que el apagon no ocurrio.
        Check(L"la sala se apago del todo durante la fase 3",
              m_huboApagon && m_salaMin < 0.001f,
              L"la suma de los " + Num(Lighting::RoomLightCount()) + L" tubos bajo a " +
                  Num(m_salaMin) + L" desde " + Num(Lighting::RoomLightFull()));

        // Y el exterior detras. Se mira `On()` y no las intensidades porque el
        // apagado por filas deja los factores en cero uno a uno: la bandera es
        // quien dice que la cascada TERMINO.
        Check(L"y el exterior se fue detras de ella", !OutsidePower::On(),
              L"encendido=" + std::wstring(OutsidePower::On() ? L"si" : L"no") + L", nivel " +
                  Num(OutsidePower::Level()));

        // LA COMPRESION: el escudo se achica un cuarto y despues se relaja. El
        // 1,0 es el instante del DROP, y es el unico momento de todo el juego
        // en que el escudo llega ahi.
        Check(L"el escudo se comprimio hasta el DROP", m_compresionMax > 0.95f,
              L"compresion maxima " + Num(m_compresionMax) + L" (la secuencia pide 1,0)");
        Check(L"y despues se relajo", Shield::Compression() < 0.6f,
              L"quedo en " + Num(Shield::Compression()) + L" (la secuencia pide 0,35)");

        // LA IMPLOSION. Dos numeros, porque son dos cosas: que la semilla haya
        // crecido durante la compresion, y que despues se haya ido a nada. Con
        // uno solo, una semilla que nunca crecio tambien da "esta en cero".
        Check(L"la semilla crecio y despues implosiono",
              m_semilla3Max > 0.24f && m_semilla3Min < 0.01f,
              L"llego a " + Num(m_semilla3Max) + L" m y bajo a " + Num(m_semilla3Min) +
                  L" m (la secuencia pide 0,26 y despues 0)");

        Check(L"la simulacion tiene la singularidad en linea y ya no formandose",
              sim.singularityOnline && !sim.singularityForming,
              L"online=" + std::wstring(sim.singularityOnline ? L"si" : L"no") + L", formandose=" +
                  std::wstring(sim.singularityForming ? L"si" : L"no"));
    }

    int m_frames = 0;
    float m_gameT = 0.0f;
    // El segundo de la corrida en que se midio cada fase. Se guardan porque el
    // mensaje los dice, y decir `m_gameT` desde el OnDestroy seria decir cuando
    // TERMINO la corrida, que es otra cosa.
    float m_t2 = 0.0f;
    float m_t3 = 0.0f;
    bool m_midio = false;
    bool m_midio3 = false;
    bool m_midioVuelta = false;
    float m_compresionMax = 0.0f;
    float m_semilla3Max = 0.0f;
    float m_semilla3Min = 999.0f;
    float m_salaMin = 999.0f;
    bool m_huboApagon = false;

    float m_seedMax = 0.0f;
    float m_energyMax = 0.0f;
    float m_densityMax = 0.0f;
    float m_glowMax = 0.0f;
    float m_laserMax = 0.0f;
    float m_laserMin = -1.0f;
    float m_outsideMin = 999.0f;
    float m_peorAngulo = 0.0f;
    int m_ripples = 0;
    int m_ondasVivasMax = 0;
    int m_framesEnPlano = 0;
    bool m_huboPista = false;
};

AN0NALY_REGISTER_CHECK(R5Check)
