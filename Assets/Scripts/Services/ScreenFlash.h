#pragma once

// El destello a pantalla completa (`FlashLayer/Flash` del original: un
// ColorRect encima de todo). Lo usan la onda expansiva (un velo rojo tenue),
// la explosion final (blanco -> naranja -> negro) y los micro-destellos de la
// detonacion.
//
// Es UI, y va encima de todo lo demas de la UI - el HUD, el aviso, las franjas
// de cine -: lo dibuja `View/OverlayLayer`, que es el ULTIMO script del nodo
// raiz por eso mismo. Y va DEBAJO del post-proceso, como en el original, donde
// el FlashLayer esta dentro del PixelViewport: el negro final tambien pasa por
// el cuantizado.

#include "Engine/Gameplay/Coroutine.h"
#include "Engine/UI/UiDrawList.h"

#include <DirectXMath.h>

namespace anomaly {

class ScreenFlash {
public:
    // Pone el color de golpe (rgb + alfa).
    static void Set(const DirectX::XMFLOAT3& rgb, float alpha);
    // Funde hacia un color y alfa en `seconds`. Encadenables con `co_await`.
    static strace::Co To(DirectX::XMFLOAT3 rgb, float alpha, float seconds);
    static strace::Co AlphaTo(float alpha, float seconds);
    static float Alpha();
    static void Clear();
    static void Draw(strace::UiDrawList& ui, float width, float height);

private:
    ScreenFlash() = delete;
};

} // namespace anomaly
