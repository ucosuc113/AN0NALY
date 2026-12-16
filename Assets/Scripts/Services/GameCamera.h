#pragma once

// La matriz con la que se esta dibujando el juego, para quien tenga que poner
// algo 2D encima de algo 3D (las chispas, los cercos de rescate, el HUD).
//
// La regla es la de siempre en este proyecto: tiene que ser LA MISMA matriz con
// la que se dibujo, o la marca no queda sobre la pieza. Por eso sale de la
// camara activa y del tamano de la UI (que con el SubViewport es la
// resolucion interna, no la de la ventana), igual que en Pointer y PanelHud.

#include "Engine/Project.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/UI/UiService.h"

#include <DirectXMath.h>

namespace anomaly {

struct GameView {
    DirectX::XMMATRIX viewProj;
    float width = 0.0f;
    float height = 0.0f;
    const strace::GameObject* camera = nullptr;
};

inline bool CurrentGameView(GameView& out) {
    const strace::GameObject* camera = strace::FindActiveCamera(strace::SceneService::Roots());
    if (!camera || !camera->camera) return false;
    out.width = strace::UiService::Width();
    out.height = strace::UiService::Height();
    if (out.width <= 0.0f || out.height <= 0.0f) return false;
    out.camera = camera;
    out.viewProj = strace::ComputeGameCameraView(*camera) *
                   strace::ComputeGameCameraProjection(*camera->camera, strace::ProjectType::Project3D,
                                                       out.width / out.height);
    return true;
}

// Del mundo a pixeles de la UI. False detras de la camara.
inline bool ProjectToUi(const GameView& view, const DirectX::XMFLOAT3& p, float& x, float& y) {
    const DirectX::XMVECTOR clip = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&p), view.viewProj);
    const float w = DirectX::XMVectorGetW(clip);
    if (w <= 0.0001f) return false;
    x = (DirectX::XMVectorGetX(clip) / w * 0.5f + 0.5f) * view.width;
    y = (0.5f - DirectX::XMVectorGetY(clip) / w * 0.5f) * view.height;
    return true;
}

} // namespace anomaly
