#pragma once

#include <DirectXMath.h>

#include <string>

namespace anomaly::ruina
{

void Arm();
void Forget();
void Update(float deltaSeconds);

void Blow(const std::string& group, const DirectX::XMFLOAT3& from, float force, float share);
void Tilt(const std::string& group, const DirectX::XMFLOAT3& degrees, float seconds);
void Debris(const DirectX::XMFLOAT3& from, int count, float force, float size);
void Rain(const DirectX::XMFLOAT3& low, const DirectX::XMFLOAT3& high, int count, float size);
void Slow(float scale);
int Flying();

}
