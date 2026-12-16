#pragma once

// Como se llaman en la escena las piezas del panel.
//
// En Godot esto era cableado: `control_panel.gd` recibia cada palanca y cada
// boton por `@export`, y el editor guardaba un NodePath en la escena. Aqui un
// `IScript` no puede llevar campos, asi que la correspondencia se declara - y
// se declara UNA vez, aqui, porque la necesitan dos scripts que tienen que
// estar de acuerdo: `LeverHandle` (que mide el riel de la placa) y `PanelHud`
// (que dibuja el medidor encima de esa misma placa). Con una tabla en cada uno,
// la forma de fallar es que discrepen, y el sintoma seria un medidor pintado
// sobre la palanca de al lado.
//
// Los nombres NO son regulares, y por eso la tabla esta escrita entera en vez
// de deducida de un sufijo: la cuarta palanca se llama "...RefroVentilador2" y
// es la del refrigerante, no la de ventiladores. Salieron asi del convertidor
// de Godot y cambiarlos seria tocar la escena para que el codigo quede bonito.

#include "../Core/ControlPanel.h"

#include <string_view>

namespace anomaly::layout {

// La raiz de la sala: todo lo del panel cuelga de aqui.
inline constexpr const char* kRoomRoot = "MapAnomalyPlayerRoom";

struct LeverNodes {
    // El nodo que lleva la malla del mango, y que es el que se mueve.
    const char* model;
    // La placa con los numeros 1..5 y el simbolo.
    const char* plate;
    Lever lever;
};

inline constexpr LeverNodes kLevers[] = {
    {"PalancaModeloEnergiaHorizontal", "AnomalyPalancaEnergiaHorizontal", Lever::Lateral},
    {"PalancaModeloEnergiaDiagonal", "AnomalyPalancaEnergiaDiagonal", Lever::Diagonal},
    {"PalancaModeloRefroVentilador", "AnomalyPalancaRefriVentilador", Lever::Fans},
    {"PalancaModeloRefroVentilador2", "AnomalyPalancaRefriDiagonal", Lever::Shield},
};

// La bolita de cada fase, en orden (fase 1, 2, 3).
inline constexpr const char* kPhaseButtons[] = {
    "AnomalyBoton1Bolita",
    "AnomalyBoton2Bolita",
    "AnomalyBoton3Bolita",
};

inline const LeverNodes* LeverByModel(std::string_view modelName) {
    for (const LeverNodes& entry : kLevers) {
        if (modelName == entry.model) return &entry;
    }
    return nullptr;
}

inline const LeverNodes* LeverById(Lever lever) {
    for (const LeverNodes& entry : kLevers) {
        if (entry.lever == lever) return &entry;
    }
    return nullptr;
}

} // namespace anomaly::layout
