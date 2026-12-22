#pragma once

#include <DirectXMath.h>

#include <string>

namespace strace {
struct GameObject;
}

namespace anomaly {

class Views {
public:
    static void SetContext(strace::GameObject* camera, strace::GameObject* viewsRoot);
    static void ClearContext();
    static bool Ready();

    static bool GoTo(const std::string& view);

    static void Back();

    static void Pose(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target, float roll = 0.0f);

    static bool Has(const std::string& view);

    static void Register(const std::string& view, const DirectX::XMFLOAT3& eye,
                         const DirectX::XMFLOAT3& target, const std::string& parent = {});

    static std::string ParentOf(const std::string& view);

    static void ClearRegistered();

    static void Dolly(const DirectX::XMFLOAT3& localOffset, float seconds, bool linear = false);
    static void StopDolly();

    // Sacudida que decae. `amount` en metros, como el `strength` del original.
    static void Shake(float amount = 0.004f, float seconds = 0.18f);

    static void Update(float deltaSeconds);

    static float OffsetFromView();

    static void SetCinematic(bool on);
    static bool Cinematic();

    static const std::string& Current();
    static const std::string& Home();
    static bool AtHome();

private:
    Views() = delete;
};

}
