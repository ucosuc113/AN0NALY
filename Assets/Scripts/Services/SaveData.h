#pragma once

// Lo que el juego guarda entre partidas: los finales vistos y los ajustes. Es
// el `user://endings.cfg` y el `user://settings.cfg` del original.
//
// DEL LADO DEL JUEGO, Y SOLO EN WINDOWS POR AHORA
//
// Lo correcto es que el motor ofrezca una carpeta de datos del jugador por
// plataforma - en Android no hay %APPDATA%, hay la carpeta interna de la app -
// y eso estaba en el paquete de motor E4, que no se aprobo. Asi que esto
// escribe directo en `%APPDATA%\STRACE\AN0NALY\`, que en Windows es el sitio de
// siempre para esto, y en cualquier otra plataforma NO GUARDA (avisa una vez):
// el juego corre igual, solo que olvida los finales al cerrar. El dia que el
// motor tenga la carpeta, cambia una funcion de este archivo y nada mas.
//
// Ni un `ifstream` del motor (`FileSystem.h`) sirve aqui, y es a proposito: eso
// es para LEER datos del juego, que en un Build vienen empaquetados. Lo que el
// jugador produce no esta en ningun paquete.

#include <string>

namespace anomaly {

class SaveData {
public:
    // False si no existe o no se pudo leer.
    static bool Read(const std::string& name, std::string& out);
    static bool Write(const std::string& name, const std::string& text);
    // Donde se esta guardando (vacio = en ningun sitio).
    static std::wstring Folder();

private:
    SaveData() = delete;
};

} // namespace anomaly
