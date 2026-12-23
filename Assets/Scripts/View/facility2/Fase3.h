#pragma once
#include <string>

namespace anomaly::fase3 {

void Init();
void Update(float deltaSeconds);
void Shutdown();
bool Done();
bool Owns(const std::string& name);
const std::string& GuidePlace();
bool SkipStep();
bool SkipPhase();

}