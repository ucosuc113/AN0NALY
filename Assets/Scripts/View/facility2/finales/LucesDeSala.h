#pragma once

#include <DirectXMath.h>

#include <string>

namespace anomaly::luces
{

void Collect();
void Forget();
void Update(float deltaSeconds);

void Level(const std::string& room, float level, float seconds);
void LevelAll(float level, float seconds);
void Tint(const std::string& room, const DirectX::XMFLOAT3& color, float amount, float seconds);
void TintAll(const DirectX::XMFLOAT3& color, float amount, float seconds);
void Pulse(float amount);
void Flicker(const std::string& room, float amount);

int Count(const std::string& room);
void Lamp(const std::string& room, int index, float level, float seconds);
void Kill(int count);
void Restore(float seconds);

}