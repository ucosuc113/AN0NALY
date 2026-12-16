#pragma once

// De una matriz a lo que un GameObject sabe guardar: posicion, rotacion en
// grados y escala.
//
// POR QUE HACE FALTA
//
// Godot deja escribir `global_transform` entero - una base cualquiera mas un
// origen - y el original lo usa en todo lo que gira sobre un eje que no es el
// suyo: las aspas de los ventiladores (cada una alrededor de su propio centro,
// que no es el origen del modelo), lo que el agujero negro se traga (girando
// sobre si mismo mientras cae en espiral), el anillo de la onda expansiva
// (acostado en el plano del disco, que esta inclinado). Un GameObject de este
// motor guarda TRES numeros por eje y nada mas, y la matriz la arma el motor
// (`ComputeLocalMatrix`: escala, despues la rotacion roll-pitch-yaw, despues la
// traslacion).
//
// Asi que lo que el original escribe como una matriz, aqui se calcula como
// matriz y se DESCOMPONE. Funciona mientras la matriz sea rotacion + escala por
// eje + traslacion, que es todo lo que este juego pide; una cizalla no se puede
// guardar en un TRS, y por eso el "estiramiento hacia el horizonte" de lo que
// cae (que el original hace con una base no ortogonal) se deja fuera: ver
// Services/Hunger.cpp.

#include <DirectXMath.h>

#include <cmath>

namespace strace {
struct Transform;
}

namespace anomaly {

// Los tres angulos (en grados, como `Transform::rotation`) de la rotacion pura
// `r`, para la convencion de `XMMatrixRotationRollPitchYaw` (x = pitch,
// y = yaw, z = roll). La comprobacion de ida y vuelta esta en HungerCheck: una
// convencion equivocada aqui no da error, da piezas que caen girando para el
// lado que no es.
inline DirectX::XMFLOAT3 EulerDegreesOf(const DirectX::XMMATRIX& r) {
    DirectX::XMFLOAT4X4 m{};
    DirectX::XMStoreFloat4x4(&m, r);
    const float s = -m._32;
    const float pitch = std::asin(s > 1.0f ? 1.0f : (s < -1.0f ? -1.0f : s));
    float yaw = 0.0f;
    float roll = 0.0f;
    if (std::fabs(s) < 0.9999f) {
        yaw = std::atan2(m._31, m._33);
        roll = std::atan2(m._12, m._22);
    } else {
        // Mirando derecho arriba o abajo: yaw y roll giran sobre el mismo eje y
        // solo importa su suma. Se deja todo en yaw.
        yaw = std::atan2(-m._13, m._11);
        roll = 0.0f;
    }
    constexpr float kDeg = 57.2957795f;
    return {pitch * kDeg, yaw * kDeg, roll * kDeg};
}

// Una matriz de mundo (o local) a posicion / rotacion / escala. False si la
// matriz no se puede descomponer (escala cero).
bool DecomposeTo(const DirectX::XMMATRIX& m, strace::Transform& out);

// La rotacion `angle` (radianes) alrededor del eje unitario `axis` que pasa por
// `pivot`, como matriz (convencion del motor: vector fila, v * M).
inline DirectX::XMMATRIX RotationAbout(const DirectX::XMFLOAT3& pivot, const DirectX::XMFLOAT3& axis, float angle) {
    const DirectX::XMVECTOR p = DirectX::XMLoadFloat3(&pivot);
    return DirectX::XMMatrixTranslationFromVector(DirectX::XMVectorNegate(p)) *
           DirectX::XMMatrixRotationAxis(DirectX::XMLoadFloat3(&axis), angle) *
           DirectX::XMMatrixTranslationFromVector(p);
}

} // namespace anomaly
