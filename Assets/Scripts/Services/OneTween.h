#pragma once

// UN VALOR, UN TWEEN.
//
// El motor deja que dos tweens escriban el mismo float a la vez, y gana el que
// termine mas tarde. A velocidad normal las ordenes de las cinematicas no se
// pisan; salteandolas (F1) arrancan todas en el mismo frame y la larga del
// principio ganaba a la corta del final: la semilla del escudo seguia crecida
// junto al agujero negro en el que ya habia colapsado, y el disco quedaba a
// medias.
//
// Aqui una orden nueva sobre un valor cancela la anterior. Es tambien lo que se
// quiere decir sin saltear nada: "ahora ve ahi".

#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Gameplay/Tween.h"

#include <unordered_map>

namespace anomaly {

// `seconds <= 0` es poner el valor ya. El que llama vuelve a aplicar el estado
// en ese caso, como antes.
inline void OneTween(float* target, float value, float seconds, strace::Transition transition,
                     strace::Easing easing, const strace::GameObject* owner) {
    // Cancelar uno que ya termino no hace nada, y los ids no se repiten: no
    // hace falta limpiar la tabla entre partidas.
    static std::unordered_map<const float*, strace::CoId> running;
    const auto it = running.find(target);
    if (it != running.end()) strace::CoroutineScheduler::Cancel(it->second);
    if (seconds <= 0.0f) {
        *target = value;
        return;
    }
    running[target] = strace::TweenTo(target, value, seconds).Trans(transition).Ease(easing).Start(owner);
}

} // namespace anomaly
