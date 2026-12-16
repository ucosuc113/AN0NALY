#pragma once

// Las pruebas (`*Check.cpp`) estan colgadas en la escena junto a los scripts
// del juego, asi que corrian en CADA Play: abrir el juego era correr la suite,
// con sus clics guionados, sus saltos de fase y sus sonidos encima de la
// partida. Desde aqui solo existen si la corrida las pide con
// `AN0NALY_TESTS=1` (lo pone `build.cmd test`).
//
// Se descarta sacarlas de la escena: habria que volver a colgar diecisiete
// scripts a mano para cada suite. Y se descarta un `if` al principio de cada
// OnStart/OnUpdate/OnDestroy: basta con olvidar uno. Sin la variable, la
// fabrica entrega un IScript vacio y la prueba ni se construye.

#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"

#include <cstdlib>

namespace an0naly {

inline bool TestsRequested() {
    const char* env = std::getenv("AN0NALY_TESTS");
    if (env && env[0] != '\0' && env[0] != '0') return true;
    // El guion de desarrollo del hambre (`AN0NALY_HUNGER_AT`) vive dentro de
    // HungerCheck: quien lo pone esta pidiendo pruebas.
    return std::getenv("AN0NALY_HUNGER_AT") != nullptr;
}

} // namespace an0naly

#define AN0NALY_REGISTER_CHECK(ClassName)                                     \
    static strace::IScript* AnomalyCreate_##ClassName() {                     \
        if (an0naly::TestsRequested()) return new ClassName();                \
        return new strace::IScript();                                         \
    }                                                                         \
    static strace::ScriptRegistrar AnomalyRegistrar_##ClassName(              \
        #ClassName, &AnomalyCreate_##ClassName);
