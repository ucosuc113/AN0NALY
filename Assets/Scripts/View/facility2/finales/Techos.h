#pragma once

#include <DirectXMath.h>

#include <string>

namespace anomaly::techos
{

void Arm();
void Forget();
void Update(float deltaSeconds);

void Collapse(const std::string& room, const std::string& ending);
void Rest(const std::string& room);
void Focus(const std::string& room);
void Hide();
void Hush();
float Ground(float x, float y, float z);

}
