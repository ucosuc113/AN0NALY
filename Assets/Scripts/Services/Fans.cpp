#include "Fans.h"

#include "GameWorld.h"
#include "TransformMath.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/Material.h"
#include "Engine/Rendering/MeshCache.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <string>

using namespace strace;

namespace anomaly {

namespace {

// Los @export del original.
constexpr float kVisualRpsPer1000Rpm = 2.2f;
constexpr float kSelfLight = 0.45f;
constexpr float kChassisLight = 0.25f;

constexpr const char* kBladeGroups[] = {"Outside/Fans/AspasVentiladoresLaterales",
                                        "Outside/Fans/AspasVentiladoresSuperiores"};
constexpr const char* kChassis = "Outside/Fans/ChasisVentiladores";

struct Fan {
    GameObject* node = nullptr;
    Transform rest{};
    DirectX::XMFLOAT3 pivot{};   // en el espacio del PADRE
    DirectX::XMFLOAT3 axis{0.0f, 1.0f, 0.0f};
    float dir = 1.0f;
    float rattle = 0.0f;
    bool off = false;
};

struct Lit {
    Material* material = nullptr;
    DirectX::XMFLOAT3 base{};
    float amount = 0.0f;
};

struct State {
    std::vector<Fan> fans;
    std::vector<GameObject*> blades;
    std::vector<Lit> lit;
    float angle = 0.0f;
    float selfLight = 1.0f;
    std::mt19937 rng{2207};
};

State& Get() {
    static State s;
    return s;
}

float Rand(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(Get().rng); }

// Direccion de menor varianza de los puntos (la normal del disco de aspas). El
// mismo metodo trigonometrico del original para el menor autovalor de una
// matriz simetrica 3x3, y el autovector como el producto cruz mas largo de dos
// filas de (C - lambda I).
DirectX::XMFLOAT3 ThinAxis(const std::vector<MeshVertex>& vertices) {
    if (vertices.empty()) return {0.0f, 1.0f, 0.0f};
    double cx = 0, cy = 0, cz = 0;
    for (const MeshVertex& v : vertices) {
        cx += v.position.x;
        cy += v.position.y;
        cz += v.position.z;
    }
    const double n = static_cast<double>(vertices.size());
    cx /= n;
    cy /= n;
    cz /= n;
    double xx = 0, yy = 0, zz = 0, xy = 0, xz = 0, yz = 0;
    for (const MeshVertex& v : vertices) {
        const double dx = v.position.x - cx, dy = v.position.y - cy, dz = v.position.z - cz;
        xx += dx * dx;
        yy += dy * dy;
        zz += dz * dz;
        xy += dx * dy;
        xz += dx * dz;
        yz += dy * dz;
    }
    const double q = (xx + yy + zz) / 3.0;
    const double p1 = xy * xy + xz * xz + yz * yz;
    const double p2 = (xx - q) * (xx - q) + (yy - q) * (yy - q) + (zz - q) * (zz - q) + 2.0 * p1;
    const double pp = std::sqrt(p2 / 6.0);
    if (pp < 1e-12) return {0.0f, 1.0f, 0.0f};
    // det(B) / 2, con B = (C - qI) / pp
    const double b00 = (xx - q) / pp, b11 = (yy - q) / pp, b22 = (zz - q) / pp;
    const double b01 = xy / pp, b02 = xz / pp, b12 = yz / pp;
    const double det = b00 * (b11 * b22 - b12 * b12) - b01 * (b01 * b22 - b12 * b02) + b02 * (b01 * b12 - b11 * b02);
    const double r = std::clamp(det / 2.0, -1.0, 1.0);
    const double phi = std::acos(r) / 3.0;
    const double smallest = q + 2.0 * pp * std::cos(phi + 2.0 * 3.14159265358979 / 3.0);
    // Las filas de (C - lambda I).
    const double m[3][3] = {{xx - smallest, xy, xz}, {xy, yy - smallest, yz}, {xz, yz, zz - smallest}};
    auto cross = [](const double* a, const double* b, double* o) {
        o[0] = a[1] * b[2] - a[2] * b[1];
        o[1] = a[2] * b[0] - a[0] * b[2];
        o[2] = a[0] * b[1] - a[1] * b[0];
    };
    double c[3][3];
    cross(m[0], m[1], c[0]);
    cross(m[0], m[2], c[1]);
    cross(m[1], m[2], c[2]);
    int best = 0;
    double bestLen = -1.0;
    for (int i = 0; i < 3; ++i) {
        const double len = c[i][0] * c[i][0] + c[i][1] * c[i][1] + c[i][2] * c[i][2];
        if (len > bestLen) {
            bestLen = len;
            best = i;
        }
    }
    if (bestLen <= 0.0) return {0.0f, 1.0f, 0.0f};
    const double l = std::sqrt(bestLen);
    return {static_cast<float>(c[best][0] / l), static_cast<float>(c[best][1] / l), static_cast<float>(c[best][2] / l)};
}

// Emisivo de su propio color, por submalla, en una copia solo de este objeto.
void AddSelfLight(GameObject& node, const MeshData& mesh, float amount) {
    State& s = Get();
    std::vector<std::string> done;
    for (const SubMesh& sub : mesh.submeshes) {
        if (sub.materialName.empty()) continue;
        if (std::find(done.begin(), done.end(), sub.materialName) != done.end()) continue;
        done.push_back(sub.materialName);
        Material* m = SceneService::UniqueMaterial(node, sub.materialName);
        if (!m) continue;
        const DirectX::XMFLOAT3 base{sub.baseColor.x, sub.baseColor.y, sub.baseColor.z};
        m->emissiveColor = {base.x * amount, base.y * amount, base.z * amount};
        s.lit.push_back({m, base, amount});
    }
}

const MeshData* MeshOf(const GameObject& node) {
    MeshCache* meshes = SceneService::Meshes();
    if (!meshes || node.meshPath.empty()) return nullptr;
    return meshes->Resolve(SceneService::ProjectRoot(), node.meshPath).mesh;
}

} // namespace

void Fans::Install() {
    State& s = Get();
    s.fans.clear();
    s.blades.clear();
    s.lit.clear();
    s.angle = 0.0f;
    s.selfLight = 1.0f;

    float dir = 1.0f;
    for (const char* group : kBladeGroups) {
        GameObject* parent = FindByPath(SceneService::MutableRoots(), group);
        if (!parent) {
            Log::Warn(L"[fans] no esta '" + std::wstring(group, group + std::strlen(group)) + L"'");
            continue;
        }
        for (const auto& child : parent->children) {
            if (!child) continue;
            const MeshData* mesh = MeshOf(*child);
            if (!mesh) continue;
            Fan f;
            f.node = child.get();
            f.rest = child->transform;
            const DirectX::XMMATRIX rest = ComputeLocalMatrix(f.rest);
            const DirectX::XMFLOAT3 center{(mesh->boundsMin.x + mesh->boundsMax.x) * 0.5f,
                                           (mesh->boundsMin.y + mesh->boundsMax.y) * 0.5f,
                                           (mesh->boundsMin.z + mesh->boundsMax.z) * 0.5f};
            DirectX::XMStoreFloat3(&f.pivot, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&center), rest));
            const DirectX::XMFLOAT3 local = ThinAxis(mesh->vertices);
            DirectX::XMStoreFloat3(&f.axis, DirectX::XMVector3Normalize(
                                                DirectX::XMVector3TransformNormal(DirectX::XMLoadFloat3(&local), rest)));
            f.dir = dir;
            dir = -dir;
            s.fans.push_back(f);
            s.blades.push_back(child.get());
            AddSelfLight(*child, *mesh, kSelfLight);
        }
    }
    if (GameObject* chassis = FindByPath(SceneService::MutableRoots(), kChassis)) {
        if (const MeshData* mesh = MeshOf(*chassis)) AddSelfLight(*chassis, *mesh, kChassisLight);
    }
    Log::Info(L"[fans] " + std::to_wstring(s.fans.size()) + L" ventiladores, cada uno sobre su eje");
}

void Fans::Update(float dt) {
    State& s = Get();
    if (s.fans.empty()) return;
    const float rps = GameWorld::Sim().fanRpm / 1000.0f * kVisualRpsPer1000Rpm;
    s.angle = std::fmod(s.angle + rps * 6.2831853f * dt, 6.2831853f);
    for (Fan& f : s.fans) {
        if (f.off) continue;
        const float shake = f.rattle;
        if (rps <= 0.0f && shake <= 0.0f) continue;
        const float ang = s.angle * f.dir + Rand(-0.4f, 0.4f) * shake;
        DirectX::XMMATRIX m = ComputeLocalMatrix(f.rest) * RotationAbout(f.pivot, f.axis, ang);
        if (shake > 0.0f) {
            m = m * DirectX::XMMatrixTranslation(Rand(-1.0f, 1.0f) * 0.02f * shake, Rand(-1.0f, 1.0f) * 0.02f * shake,
                                                 Rand(-1.0f, 1.0f) * 0.02f * shake);
            f.rattle = std::max(shake - dt * 1.5f, 0.0f);
        }
        DecomposeTo(m, f.node->transform);
    }
}

const std::vector<GameObject*>& Fans::Blades() { return Get().blades; }

void Fans::SetBladeActive(GameObject* blade, bool active) {
    for (Fan& f : Get().fans) {
        if (f.node == blade) {
            f.off = !active;
            blade->active = active;
        }
    }
}

bool Fans::BladeActive(const GameObject* blade) {
    for (const Fan& f : Get().fans) {
        if (f.node == blade) return !f.off;
    }
    return false;
}

void Fans::Rattle(GameObject* blade, float amount) {
    for (Fan& f : Get().fans) {
        if (f.node == blade) f.rattle = std::max(f.rattle, amount);
    }
}

void Fans::SetSelfLight(float scale) {
    State& s = Get();
    s.selfLight = scale;
    for (Lit& l : s.lit) {
        const float k = l.amount * scale;
        l.material->emissiveColor = {l.base.x * k, l.base.y * k, l.base.z * k};
    }
}

float Fans::Angle() { return Get().angle; }

} // namespace anomaly
