#include "TransformMath.h"

#include "Engine/Scene/GameObject.h"

namespace anomaly {

bool DecomposeTo(const DirectX::XMMATRIX& m, strace::Transform& out) {
    DirectX::XMVECTOR scale, rotation, translation;
    if (!DirectX::XMMatrixDecompose(&scale, &rotation, &translation, m)) return false;
    DirectX::XMFLOAT3 s{}, t{};
    DirectX::XMStoreFloat3(&s, scale);
    DirectX::XMStoreFloat3(&t, translation);
    const DirectX::XMFLOAT3 e = EulerDegreesOf(DirectX::XMMatrixRotationQuaternion(rotation));
    out.position[0] = t.x;
    out.position[1] = t.y;
    out.position[2] = t.z;
    out.rotation[0] = e.x;
    out.rotation[1] = e.y;
    out.rotation[2] = e.z;
    out.scale[0] = s.x;
    out.scale[1] = s.y;
    out.scale[2] = s.z;
    return true;
}

} // namespace anomaly
