#pragma once

namespace anomaly::lente
{

struct Look
{
    float exposure = 0.0f;
    float contrast = 1.0f;
    float saturation = 1.0f;
    float temperature = 0.0f;
    float bloom = 0.0f;
    float warp = 0.0f;
    float focus = 0.0f;
    float blur = 0.0f;
};

void Open();
void Close();
void Update(float deltaSeconds);

void Go(const Look& look, float seconds);
void Punch(float warp, float flash);
void Center(float x, float y);
bool IsOpen();

}