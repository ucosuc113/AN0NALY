#pragma once

#include <string>

namespace anomaly::fase1 {

void Init();
void Update(float deltaSeconds);
void Shutdown();
bool Done();
bool Active();
const std::string& GuidePlace();
const std::string& ObjectiveTitle();
const std::string& ObjectiveText();

}