#pragma once

#include <DirectXMath.h>

namespace strace
{
struct GameObject;
}

namespace anomaly::plano
{

enum class Move
{
    Steady,
    Settle
};

void Open();
void Close();
void Update(float deltaSeconds);

void Cut(const strace::GameObject* shot);
void Travel(const strace::GameObject* shot, float seconds, Move move);
void Breathe(float metres, float degrees);
void Follow(float x, float y);
void Kick(float degrees);

bool IsOpen();
bool Moving();
bool Project(const DirectX::XMFLOAT3& point, float& x, float& y);

}