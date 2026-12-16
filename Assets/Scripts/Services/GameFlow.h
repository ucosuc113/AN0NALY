#pragma once

#include <cstdlib>

namespace anomaly {

class GameFlow {
public:
    enum class Stage {
        Skipped,
        Menu,
        Entering,
        Playing,
    };

    static bool Wanted() {
        const char* skip = std::getenv("AN0NALY_SKIP_MENU");
        if (skip && *skip && *skip != '0') return false;
        if (std::getenv("AN0NALY_DEV")) return false;
        if (std::getenv("AN0NALY_HUNGER_AT")) return false;
        return true;
    }

    enum class CrtRequest { None, Settings, Endings, Facilities };

    static void SelectFacility(int number) { FacilityRef() = number; }
    static int SelectedFacility() { return FacilityRef(); }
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
    static int& FacilityRef() {
        static int facility = 1;
        return facility;
    }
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
