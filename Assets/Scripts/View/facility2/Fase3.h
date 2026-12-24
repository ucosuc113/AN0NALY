#pragma once
#include <DirectXMath.h>
#include <string>
#include <functional>

namespace anomaly::fase3 {

enum class Organ { Crown, Capsule, Coil, Petal, Guide, Helix, Ring, Core, Iris, Barrel, Tank, Injector };

inline constexpr float kAxisY = -4.5f;
inline constexpr DirectX::XMFLOAT3 kMuzzle[6] = {{-27.1f, 3.6f, 36.3f}, {-27.1f, 3.6f, 15.7f}, {27.1f, 3.6f, 36.3f},
                                     {27.1f, 3.6f, 15.7f},  {0.0f, -13.0f, 26.0f}, {0.0f, 13.0f, 26.0f}};
                                     
enum class Motion { Turn, Tilt, Slide, Press, Stick };
void Init();
void Update(float deltaSeconds);
void Shutdown();
bool Done();
bool Owns(const std::string& name);
const std::string& GuidePlace();
bool SkipStep();
bool SkipPhase();
void Notify(const std::string& text, bool good);
float Imbalance();
int WorstInjector();
void MatchInjectors();
void Attach(const std::string& name, Motion motion, float unit, std::function<float()> show, std::function<void()> click);
void AttachNeedle(const std::string& name, std::function<float()> value);

}
