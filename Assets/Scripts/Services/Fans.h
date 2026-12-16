#pragma once

// Las aspas de los ventiladores del exterior. Port de
// `Proyectos godot/AN0MALY/scripts/fan_spinner.gd`.
//
// Giran a la velocidad real de la simulacion (`ReactorSim::fanRpm`): quietas
// hasta la fase 1 y mas rapidas con la palanca de refrigeracion. Durante el
// derretimiento el agujero negro las sacude (`Rattle`) y se las arranca de a una
// (`SetBladeActive(false)`).
//
// CADA ASPA GIRA SOBRE SU PROPIO EJE, y el eje sale de la malla: es la direccion
// en la que el disco de aspas es mas delgado (la componente principal menor de
// sus vertices). Asi funciona con los ventiladores inclinados - los laterales
// estan a 45 grados - y no hace falta que el origen del modelo este en el eje,
// que en estos modelos no lo esta.
//
// Para eso cada ventilador tiene que ser su PROPIO objeto, y en el .fbx venian
// de a dos. `Tools/MeshSplit/split_strmesh.py` los separo (ver su cabecera); la
// escena tiene `AspaLaterales1/2` y `AspaSuperiores1/2`.
//
// El brillo propio (`self_light`): en el original las aspas lejos de las luces
// se veian negras, y se les puso un emisivo de su propio color. Aqui igual, por
// SUBMALLA y sobre una copia de material solo de ese objeto
// (`SceneService::UniqueMaterial`).

#include <vector>

namespace strace {
struct GameObject;
}

namespace anomaly {

class Fans {
public:
    static void Install();
    static void Update(float deltaSeconds);

    // Las aspas, para la onda expansiva y para el agujero negro.
    static const std::vector<strace::GameObject*>& Blades();

    // Arrancada (false) o de vuelta (true).
    static void SetBladeActive(strace::GameObject* blade, bool active);
    static bool BladeActive(const strace::GameObject* blade);

    // Un sacudon: el aspa vibra y pierde el paso un momento.
    static void Rattle(strace::GameObject* blade, float amount);

    // Escala el brillo propio (0 = sin brillo: el apagon).
    static void SetSelfLight(float scale);

    // Para las pruebas: el eje medido de cada aspa (unitario) y cuanto giro.
    static float Angle();

private:
    Fans() = delete;
};

} // namespace anomaly
