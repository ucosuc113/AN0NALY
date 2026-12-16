// La direccion de R1: quien hace avanzar el dominio, quien lo ata a la vista y
// quien tira el rayo del puntero.
//
// Va en el nodo raiz `Node3D`, que es donde el convertidor dejo los scripts.
//
// POR QUE EL DOMINIO LO TICKEA ESTE Y NO CADA PIEZA
//
// En Godot, `ControlPanel` y `ReactorSim` eran nodos y Godot les llamaba
// `_process` solo. Aqui no hay nodo que sostenga un objeto de C++, asi que
// alguien tiene que llamarlos - y tiene que ser UNO, en un orden fijo: primero
// el panel (que puede completar una fase), despues la simulacion (que lee los
// niveles que el panel acaba de cambiar), y al final el puntero (que ya ve el
// estado de este frame). Repartido entre scripts, ese orden dependeria de en
// que orden el motor construyo las instancias, que no esta definido.
//
// QUIEN CONECTA LAS SENALES
//
// Solo este. `GameWorld::Reset()` las limpia todas al arrancar, asi que un
// segundo Play no deja manejadores duplicados; si otro script conectara las
// suyas por su cuenta, se perderian o no segun cual de los dos OnStart corriera
// primero. Las piezas de la vista preguntan (`StateOf`, `Level`) en vez de
// escuchar, que ademas es lo que hace que no les importe el orden.

#include "../Data/PanelTuning.h"
#include "../Services/CinematicBars.h"
#include "../Services/GameFlow.h"
#include "../Services/GameWorld.h"
#include "../Services/BlackHole.h"
#include "../Services/Lasers.h"
#include "../Services/Lighting.h"
#include "../Services/OutsidePower.h"
#include "../Services/Monitors.h"
#include "../Services/Music.h"
#include "../Services/Pointer.h"
#include "../Services/Sfx.h"
#include "../Services/ClampPrompts.h"
#include "../Services/Fans.h"
#include "../Services/Hunger.h"
#include "../Services/ScreenFlash.h"
#include "../Services/Settings.h"
#include "../Services/Sparks.h"
#include "../Services/Shield.h"
#include "../Services/SplitView.h"
#include "../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"
#include "Engine/Input/InputService.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Engine/Text.h"

#include <string>

using namespace strace;
using namespace anomaly;

namespace {

// La tapa que le toca abrirse cuando termina cada fase. En Godot esto era un
// array de NodePath en la escena; aqui son rutas de nombres, que es lo mas
// parecido que hay.
const char* CoverPathFor(int phase) {
    switch (phase) {
        case 1: return "MapAnomalyPlayerRoom/AnomalyBoton2Cristal";
        case 2: return "MapAnomalyPlayerRoom/AnomalyBoton3Cristal";
        case 3: return "MapAnomalyPlayerRoom/AnomalyPalancasTapa";
        default: return nullptr;
    }
}

// La tapa se desliza: primero baja un poco (se "suelta") y despues se va hacia
// la pared, y al final se oculta.
//
// El desplazamiento es en X, que en esta sala es hacia la pared. Se escribe
// sobre la posicion LOCAL porque el padre de las tres tapas no tiene rotacion
// ni escala; si alguna vez cuelgan de algo rotado, hay que pasar por la matriz
// del padre como hace LeverHandle::ApplyPosition.
Co SlideCover(GameObject* cover, int phase) {
    using namespace anomaly::tuning;
    Sfx::Play("cover_slide");
    const float restY = cover->transform.position[1];
    co_await TweenTo(&cover->transform.position[1], restY - kCoverDrop, kCoverDuration * 0.15f)
        .Trans(Transition::Sine)
        .Ease(Easing::Out);
    const float restX = cover->transform.position[0];
    co_await TweenTo(&cover->transform.position[0], restX + kCoverSlideX, kCoverDuration * 0.85f)
        .Trans(Transition::Cubic)
        .Ease(Easing::InOut);
    cover->active = false;
    // Y recien ahora el panel deja pasar al boton siguiente. Es el `await
    // cover.open()` del original, del derecho: el dominio pregunta y la vista
    // contesta cuando termino, en vez de que el dominio espere a una animacion.
    GameWorld::Panel().CoverOpened(phase);
}

} // namespace

// LO QUE SE MUEVE NO PROYECTA SOMBRA, y es lo que separa 34 FPS de 140.
//
// El motor vuelve a dibujar las seis caras de una luz cuando cambia cualquier
// cosa que proyecta dentro de su alcance. El exterior tiene dos docenas de
// puntuales con sombra y las aspas y los emisores no paran de girar: con la
// fase 1 encendida se iban 26 de los 30 ms en redibujar sombras, cada frame,
// en una 3050. Quietas, se dibujan una vez y se reutilizan.
//
// Se pasa cada frame y no una vez porque los emisores, las chispas y lo que
// traga el agujero crean nodos en marcha.
void StopShadows(GameObject& node) {
    node.castShadows = false;
    for (const auto& child : node.children) {
        if (child) StopShadows(*child);
    }
}

void StopMovingShadows() {
    static const char* const kMoving[] = {"Outside/Fans", "Outside/Lasers", "Outside/GravityShield", "BlackHole"};
    for (const char* path : kMoving) {
        if (GameObject* node = FindByPath(SceneService::MutableRoots(), path)) StopShadows(*node);
    }
}

class GameRoot : public IScript {
public:
    void OnStart() override {
        GameWorld::Reset();
        CinematicBars::Reset();
        Monitors::AllOff();
        Lasers::AllHidden();
        OutsidePower::Install();
        Lighting::Install(gameObject);

        // El escudo. Va DESPUES de `Lasers::AllHidden()` y antes de cualquier
        // fase por la misma razon que el exterior: sin esto la segunda partida
        // dentro del mismo Editor empieza con el escudo formado, porque el
        // estado de un `Scripts.dll` sobrevive a Detener.
        Shield::Install(gameObject);
        BlackHole::Install(gameObject);
        SplitView::Install(gameObject);

        // Los planos de las cinematicas se registran solos (cada fase los
        // suyos), pero vaciarlos es de aqui: los de la corrida anterior apuntan
        // a donde estaba el escudo entonces, y quien empieza una partida es el
        // unico que sabe que es una partida nueva.
        Views::ClearRegistered();

        // La musica. Install() abre el fondo por adelantado; Reset() deja el bus
        // abajo y sin pista, que es lo que un segundo Play necesita.
        Music::Reset();
        Music::Install(gameObject);

        // Los efectos: el sintetizador arranca en otro hilo (ver Services/Sfx.h).
        Sfx::Install();

        // Los ventiladores del exterior, y las chispas (que no son del motor:
        // ver Services/Sparks.h).
        Fans::Install();
        Sparks::Clear();
        // El hambre del agujero negro cuelga lo que crea (ondas, copias que
        // caen) de este nodo, que no tiene transform.
        Hunger::Install(gameObject);
        ClampPrompts::Reset();
        ScreenFlash::Clear();
        // Los ajustes del jugador, leidos del disco y aplicados.
        Settings::Install();

        // EL FONDO ENTRA AQUI, Y EN EL ORIGINAL NO.
        //
        // Alla lo dispara `GameIntro.room_revealed`: la sala queda a la vista
        // cuando el monitor del CRT sale de cuadro y el personaje levanta la
        // mirada. Ese intro es R7 y todavia no existe, asi que hoy el momento
        // equivalente es este - la partida empieza con la sala ya a la vista.
        //
        // Cuando el intro llegue, esta llamada se muda ahi y no cambia nada
        // mas: el servicio no sabe quien se lo pide.
        //
        // YA LLEGO (R7, primer paquete): con menu (`GameFlow::Wanted`) el fondo
        // lo arranca `View/MainMenu` al quedar la sala a la vista, que es el
        // momento del original. Sin menu - la suite y los guiones de
        // desarrollo - sigue entrando aqui, como siempre.
        if (!GameFlow::Wanted()) StartCoroutine(Music::StartBackground(), gameObject);

        InputActions& input = InputService::Actions();
        // El clic. Va por el mapa de acciones y no leyendo el boton crudo para
        // que el dia que esto sea configurable no haya que tocar el puntero.
        input.BindMouseButton("pointer_click", MouseButton::Left);

        ControlPanel& panel = GameWorld::Panel();
        ReactorSim& sim = GameWorld::Sim();

        panel.phaseStarted.Connect(
            [](int phase) { Log::Info(L"[r1] fase " + std::to_wstring(phase) + L" empezada"); });
        panel.phaseCompleted.Connect([&sim](int phase) {
            sim.OnPhaseCompleted(phase);
            Log::Info(L"[r1] fase " + std::to_wstring(phase) + L" completada");
        });
        panel.coverOpening.Connect([this](int phase) { OpenCover(phase); });
        panel.leversUnlocked.Connect([] { Log::Info(L"[r1] palancas desbloqueadas"); });
        sim.statusChanged.Connect([](ReactorStatus status) {
            Log::Info(L"[r1] reactor: " + Utf8ToWide(ReactorStatusName(status)));
        });

        Log::Info(L"[r1] panel listo; " + std::to_wstring(GameWorld::RegisteredCount()) +
                  L" piezas tocables registradas hasta ahora");
    }

    void OnUpdate(float deltaTime) override {
        // El orden es el punto de este script: panel, simulacion, puntero.
        Music::Update();
        Sfx::Update();
        StopMovingShadows();
        // En pausa nada de la partida avanza ni se puede tocar.
        if (GameFlow::Paused()) {
            Pointer::BlockThisFrame();
            return;
        }
        GameWorld::Panel().Tick(deltaTime);
        GameWorld::Sim().Tick(deltaTime);
        // El escudo y la camara ANTES del puntero, y eso es parte del orden: el
        // puntero tira un rayo desde la camara, asi que tiene que verla donde va
        // a estar dibujada este frame. Con la sacudida aplicada despues, el rayo
        // saldria de donde estaba la camara el frame anterior - invisible en una
        // sala quieta y del tamano de la sacudida en una cinematica.
        Shield::Update(deltaTime);
        BlackHole::Update(deltaTime);
        Fans::Update(deltaTime);
        Views::Update(deltaTime);
        // Las chispas se dibujan con la camara ya donde va a estar este frame
        // (la sacudida incluida), por lo mismo que el puntero.
        Sparks::Update(deltaTime);

        // A QUE CAMARA LE TOCA EL CURSOR. Con la pantalla partida abierta, la
        // mitad de abajo la mira otra camara por otro rectangulo; tirar el rayo
        // desde la camara de la sala agarraria lo que hay DETRAS de la franja,
        // que es la peor forma de fallar porque a veces acierta.
        // Los cercos de rescate ANTES que el puntero: un clic en un cerco es de
        // la UI, y no puede ademas apretar lo que hay detras (ver ClampPrompts.h).
        ClampPrompts::Update(deltaTime);

        const float cursorY = InputService::Actions().CursorY();
        if (SplitView::CursorInPane(cursorY)) {
            Pointer::Update(SplitView::PaneCamera(), SplitView::PaneTop(), SplitView::PaneHeight());
        } else {
            Pointer::Update(FindActiveCamera(SceneService::Roots()));
        }
    }

    void OnDestroy() override {
        // Soltar el puntero antes de que el arbol se desarme: si queda un
        // arrastre vivo, el siguiente frame lo buscaria en un registro que
        // apunta a objetos que ya no existen.
        Pointer::Clear();
        // Lo que el agujero negro creo cuelga de este nodo: se borra con la
        // partida, antes de que el arbol se desarme.
        Hunger::Reset();

        // Y soltar el stream de musica, que es lo que evita que el Editor se
        // cuelgue al cerrar. La explicacion entera esta en Services/Music.h; la
        // version corta es que el destructor de un `AudioStream` hace `join` de
        // su hilo decodificador, y si eso pasa al DESCARGAR el DLL ocurre dentro
        // del candado del cargador de Windows, que es un bloqueo mutuo.
        //
        // Va aqui y no en otro sitio porque este OnDestroy corre dentro de
        // `scriptInstances.Stop()`, que el host llama JUSTO ANTES de
        // `scriptHost.Unload()`. Es el ultimo momento en que este DLL puede
        // soltar algo del motor por su cuenta.
        Music::Shutdown();
        // El hilo del sintetizador, por la misma razon: un join al descargar el
        // DLL es un bloqueo mutuo dentro del cargador de Windows.
        Sfx::Shutdown();
    }

private:
    void OpenCover(int phase) {
        const char* path = CoverPathFor(phase);
        GameObject* cover = path ? FindByPath(SceneService::MutableRoots(), path) : nullptr;
        if (!cover) {
            // Sin tapa no se puede esperar a que se abra: el panel se quedaria
            // trabado en esa fase para siempre. Se avisa y se sigue.
            Log::Warn(L"[r1] no se encontro la tapa de la fase " + std::to_wstring(phase) +
                      L" - se destapa sin animacion");
            GameWorld::Panel().CoverOpened(phase);
            return;
        }
        StartCoroutine(SlideCover(cover, phase), gameObject);
    }
};

STRACE_REGISTER_SCRIPT(GameRoot)
