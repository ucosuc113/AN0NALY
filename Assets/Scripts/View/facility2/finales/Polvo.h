#pragma once

#include <DirectXMath.h>

namespace anomaly::polvo
{

void Arm();
void Forget();
void Update(float deltaSeconds);

void Puff(const DirectX::XMFLOAT3& at, float size, float strength, float life);
void Clear();

}
