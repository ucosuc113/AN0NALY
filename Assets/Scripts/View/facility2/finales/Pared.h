#pragma once

#include <array>

namespace anomaly::pared
{

struct Dominoes
{
    float level = 1.0f;
    float fall = -1.0f;
};

struct Lung
{
    float level = 1.0f;
    float own = 0.0f;
    float guide = 0.0f;
    float match = 1.0f;
    float faint = 0.0f;
    float guideLight = 1.0f;
    float death = 0.0f;
};

struct Board
{
    float level = 1.0f;
    std::array<float, 4> sides = {1.0f, 1.0f, 1.0f, 1.0f};
    float trap = 1.0f;
    float power = 1.0f;
    float wanted = 0.0f;
    float centerX = 0.0f;
    float closing = 0.0f;
};

void Show(const Dominoes& look);
void Show(const Lung& look);
void Show(const Board& look);
void Push(float fromX);
void Release();
void Update(float deltaSeconds);

}
