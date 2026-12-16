#pragma once

// Los ajustes del jugador. Port de `Proyectos godot/AN0MALY/scripts/game_settings.gd`.
//
// Once ajustes, guardados en `settings.cfg` (Services/SaveData) y aplicados al
// momento. La pantalla SETTINGS del CRT los muestra y los cambia por aqui.
//
// LO QUE SE APLICA Y LO QUE NO, ajuste por ajuste:
//
//   vsync            RenderSettings::SetVsync - el host presenta con el
//   master / sfx     el volumen de esos BUSES del mezclador
//   music            el nivel de "puesto" de la musica (Music::SetLevelDb): el
//                    bus Music es la envolvente de los fundidos, y pisarlo
//                    directo cortaria un fundido a medias
//   graphics         la calidad de sombras (RenderSettings::SetShadowQuality)
//   reduce_flashing  lo leen los que destellan: el escudo, las chispas, los
//                    cercos, el destello de pantalla
//   bloom            el bloom del SubViewport (`PixelViewport`)
//   show_fps         el contador de cuadros (View/DebugHud)
//   extra_lights     los rebotes de relleno de la sala (RoomLights/Bounce*)
//
//   fullscreen       SE GUARDA PERO NO SE APLICA: un script no puede cambiar el
//                    modo de la ventana (paquete de motor E4, sin aprobar). En
//                    el Player, Alt+Enter sigue funcionando.
//   mute_unfocused   SE GUARDA PERO NO SE APLICA: el juego no se entera de que
//                    la ventana perdio el foco (lo mismo).

#include <string>

namespace anomaly {

class Settings {
public:
    static constexpr int kLevelMax = 10;
    enum Graphics { Fast = 0, Medium = 1, High = 2 };

    // Lee del disco (la primera vez) y aplica todo. Lo llama la direccion al
    // empezar la partida.
    static void Install();

    static int Get(const std::string& id);
    static bool On(const std::string& id) { return Get(id) != 0; }
    static void Set(const std::string& id, int value);
    static void Toggle(const std::string& id) { Set(id, On(id) ? 0 : 1); }
    static bool Known(const std::string& id);

    static bool ReduceFlashing() { return On("reduce_flashing"); }

    // Lo que el Inspector de la suite necesita: no escribir el archivo del
    // jugador mientras se prueba.
    static void SetSandbox(bool sandbox);

private:
    Settings() = delete;
};

} // namespace anomaly
