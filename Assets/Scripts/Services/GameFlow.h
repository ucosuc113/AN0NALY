#pragma once

// El marco de la partida: menu principal -> entrada -> partida. R7, primer
// paquete. Lo que en el original conectan las senales de `main.tscn`
// (`enter_pressed` -> `GameIntro.start` -> `room_revealed` -> `start_background`).
//
// QUIEN LO PIDE Y QUIEN LO SIGUE
//
// `View/MainMenu` es quien lo lleva. Esto es solo lo que otros necesitan
// preguntar: la direccion, para no arrancar la musica de fondo antes de que la
// sala este a la vista, y las piezas que no tienen sentido con el menu delante.
//
// EL MENU SE SALTA EN LAS CORRIDAS AUTOMATICAS, Y NO ES UN ATAJO COMODO
//
// Toda la suite asume la sala viva desde el frame 0: las comprobaciones miden
// el panel, los emisores y las fases contra un reloj que empieza con la
// partida. Con el menu delante, ninguna de las 317 llegaria a correr y la
// corrida saldria verde por no haber comprobado nada. Por eso hay una variable
// de entorno que lo apaga (`AN0NALY_SKIP_MENU=1`, que `build.cmd test` pone) y
// por eso tambien se apaga con los guiones de desarrollo (`AN0NALY_DEV`,
// `AN0NALY_HUNGER_AT`), que necesitan la sala desde el principio.

#include <cstdlib>

namespace anomaly {

class GameFlow {
public:
    enum class Stage {
        Skipped,  // sin menu: la partida empieza con la sala a la vista
        Menu,     // la sala oculta y el menu flotando en la oscuridad
        Entering, // el menu se fue; negro, golpe de luces
        Playing,  // la sala a la vista y jugable
    };

    // Si esta corrida tiene menu. Se decide una vez por Play (lo llama
    // `MainMenu` al arrancar y `GameRoot` para decidir la musica).
    static bool Wanted() {
        const char* skip = std::getenv("AN0NALY_SKIP_MENU");
        if (skip && *skip && *skip != '0') return false;
        if (std::getenv("AN0NALY_DEV")) return false;
        if (std::getenv("AN0NALY_HUNGER_AT")) return false;
        return true;
    }

    // --- El menu y el CRT se turnan la pantalla ---------------------------
    //
    // Lo que en el original son las senales `settings_pressed` /
    // `endings_pressed` (menu -> monitor) y `view_cleared` (monitor -> menu).
    // Se piden y se consumen: quien atiende se lleva el aviso.
    enum class CrtRequest { None, Settings, Endings };
    static void AskCrt(CrtRequest request) { RequestRef() = request; }
    static CrtRequest TakeCrtRequest() {
        const CrtRequest request = RequestRef();
        RequestRef() = CrtRequest::None;
        return request;
    }
    static void SetViewCleared() { ClearedRef() = true; }
    static bool TakeViewCleared() {
        const bool cleared = ClearedRef();
        ClearedRef() = false;
        return cleared;
    }

    // Volver desde la pausa (`SKIP_BOOT_META` del original): la escena recargada
    // arranca con el monitor ya fuera de cuadro, directo al menu principal.
    static void SkipBootNextTime() { SkipBootRef() = true; }
    static bool TakeSkipBoot() {
        const bool skip = SkipBootRef();
        SkipBootRef() = false;
        return skip;
    }

    // Despues de un final (`DIRECT_START_META`): la escena recargada no pasa
    // ni por el CRT ni por el menu, entra como recien apretado ENTER THE
    // ANOMALY. Se apoya en lo de arriba: el monitor arranca fuera de cuadro y
    // el menu, al ver que quedo libre, entra en vez de mostrarse.
    static void DirectStartNextTime() {
        SkipBootRef() = true;
        DirectRef() = true;
    }
    static bool DirectStartPending() { return DirectRef(); }
    static bool TakeDirectStart() {
        const bool direct = DirectRef();
        DirectRef() = false;
        return direct;
    }

    static Stage Current() { return StageRef(); }
    static void Set(Stage stage) { StageRef() = stage; }

    // La pausa (`View/PauseMenu`): la simulacion del reactor y la crisis se
    // quedan quietas mientras sea true. No toca el reloj del motor.
    static bool Paused() { return PausedRef(); }
    static void SetPaused(bool on) { PausedRef() = on; }

    // La sala a la vista y jugable: lo que antes era "siempre".
    static bool Playing() { return StageRef() == Stage::Playing || StageRef() == Stage::Skipped; }

private:
    GameFlow() = delete;
    static CrtRequest& RequestRef() {
        static CrtRequest request = CrtRequest::None;
        return request;
    }
    static bool& ClearedRef() {
        static bool cleared = false;
        return cleared;
    }
    static bool& SkipBootRef() {
        static bool skip = false;
        return skip;
    }
    static bool& DirectRef() {
        static bool direct = false;
        return direct;
    }
    static bool& PausedRef() {
        static bool paused = false;
        return paused;
    }
    static Stage& StageRef() {
        static Stage stage = Stage::Skipped;
        return stage;
    }
};

} // namespace anomaly
