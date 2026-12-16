#include "Hunger.h"

#include "BlackHole.h"
#include "ClampPrompts.h"
#include "Fans.h"
#include "Lasers.h"
#include "Lighting.h"
#include "MeshPoints.h"
#include "Monitors.h"
#include "ScreenFlash.h"
#include "Sfx.h"
#include "Shield.h"
#include "Sparks.h"
#include "TransformMath.h"
#include "Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Coroutine.h"
#include "Engine/Gameplay/GameTime.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Rendering/Material.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <random>
#include <string>

using namespace strace;

namespace anomaly {

namespace {

// Los @export del original.
constexpr float kWaveRadius = 7.0f;
constexpr float kWaveTime = 1.9f;
const DirectX::XMFLOAT3 kWaveColor{1.0f, 0.35f, 0.25f};
constexpr const char* kOutsideLights = "Outside/OutsideLights";
constexpr float kPi = 3.14159265f;

struct Devoured {
    const GameObject* node = nullptr;
    std::function<void()> restore;
};

struct State {
    GameObject* owner = nullptr;
    std::vector<Devoured> devoured;
    // Copias en vuelo (se borran al llegar o al restaurar), con su estela.
    std::vector<std::pair<GameObject*, uint32_t>> flying;
    // Piezas de las que esta tirando ahora mismo (todavia se pueden salvar).
    std::vector<const GameObject*> pending;
    // Sube con cada RestoreAll: los tirones en curso se dan por cancelados.
    int generation = 0;
    int waves = 0;
    // Sube solo con Reset (las ondas no se cancelan al restaurar: se terminan).
    int resets = 0;
    std::mt19937 rng{9001};
};

State& Get() {
    static State s;
    return s;
}

float Rand(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(Get().rng); }

DirectX::XMFLOAT3 Add(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
DirectX::XMFLOAT3 Sub(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
DirectX::XMFLOAT3 Mul(const DirectX::XMFLOAT3& a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float Len(const DirectX::XMFLOAT3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
DirectX::XMFLOAT3 Lerp3(const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b, float k) {
    return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k};
}
DirectX::XMFLOAT3 RandomDir() {
    DirectX::XMFLOAT3 v{Rand(-1, 1), Rand(-1, 1), Rand(-1, 1)};
    const float l = Len(v);
    return l > 1e-4f ? Mul(v, 1.0f / l) : DirectX::XMFLOAT3{0.0f, 1.0f, 0.0f};
}
float LinearToDb(float v) { return 20.0f * std::log10(std::max(v, 1e-5f)); }

// Un objeto nuevo colgado del nodo raiz (sin transform: local = mundo).
GameObject* Spawn(const char* name) {
    State& s = Get();
    if (!s.owner) return nullptr;
    auto node = std::make_unique<GameObject>();
    node->name = name;
    node->castShadows = false;
    node->parent = s.owner;
    GameObject* raw = node.get();
    s.owner->children.push_back(std::move(node));
    return raw;
}

void Remove(GameObject* node) {
    State& s = Get();
    if (!s.owner || !node) return;
    auto& kids = s.owner->children;
    kids.erase(std::remove_if(kids.begin(), kids.end(),
                              [node](const std::unique_ptr<GameObject>& c) { return c.get() == node; }),
               kids.end());
}

bool Pending(const GameObject* node) {
    const auto& p = Get().pending;
    return std::find(p.begin(), p.end(), node) != p.end();
}

void Unpend(const GameObject* node) {
    auto& p = Get().pending;
    p.erase(std::remove(p.begin(), p.end(), node), p.end());
}

Co After(float seconds, std::function<void()> what) {
    co_await WaitSeconds(seconds);
    what();
}

void Later(float seconds, std::function<void()> what) {
    State& s = Get();
    StartCoroutine(After(seconds, std::move(what)), s.owner);
}

// Llama a `what` cuando el frente de la onda llega a `pos`.
void AtRadius(const DirectX::XMFLOAT3& center, const DirectX::XMFLOAT3& pos, std::function<void()> what) {
    const float d = Len(Sub(pos, center));
    if (d >= kWaveRadius) return;
    const float x = 1.0f - std::cbrt(1.0f - d / kWaveRadius);
    Later(x * kWaveTime, std::move(what));
}

std::vector<GameObject*> OutsideLights() {
    std::vector<GameObject*> out;
    GameObject* root = FindByPath(SceneService::MutableRoots(), kOutsideLights);
    if (!root) return out;
    for (const auto& c : root->children) {
        if (c && c->light) out.push_back(c.get());
    }
    return out;
}

// --- Las copias --------------------------------------------------------------

// Clona las mallas visibles de `src` en un objeto nuevo cuyo origen esta en el
// CENTRO de esas mallas, no en el origen del modelo (que puede quedar lejos):
// asi gira sobre si misma y cae desde donde se ve. Las piezas van planas, como
// hijos directos, cada una con su transform de mundo relativo a ese centro.
void CopyInto(GameObject* root, const GameObject& node, const DirectX::XMFLOAT3& center) {
    if (!node.active) return;
    if (!node.meshPath.empty() || node.primitive != PrimitiveType::Empty) {
        {
            auto copy = std::make_unique<GameObject>();
            copy->name = node.name;
            copy->meshPath = node.meshPath;
            copy->primitive = node.primitive;
            copy->materialPath = node.materialPath;
            copy->submeshMaterials = node.submeshMaterials;
            copy->faceCulling = node.faceCulling;
            copy->castShadows = false;
            copy->parent = root;
            const DirectX::XMMATRIX world =
                ComputeWorldMatrix(node) * DirectX::XMMatrixTranslation(-center.x, -center.y, -center.z);
            DecomposeTo(world, copy->transform);
            root->children.push_back(std::move(copy));
        }
    }
    for (const auto& child : node.children) {
        if (child && !child->light) CopyInto(root, *child, center);
    }
}

GameObject* CopyMeshes(const GameObject& src) {
    DirectX::XMFLOAT3 lo{}, hi{};
    DirectX::XMFLOAT3 center = ComputeWorldPosition(src);
    if (SubtreeBoundsWorld(src, lo, hi)) center = {(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
    GameObject* root = Spawn("Devoured");
    if (!root) return nullptr;
    root->transform.position[0] = center.x;
    root->transform.position[1] = center.y;
    root->transform.position[2] = center.z;
    CopyInto(root, src, center);
    return root;
}

// Una luz de brillo propio colgada de lo que cae: en la sala a oscuras del
// climax la pieza se perderia.
void AddGlow(GameObject* root, const DirectX::XMFLOAT3& color, float intensity, float range) {
    if (!root) return;
    auto glow = std::make_unique<GameObject>();
    glow->name = "Glow";
    glow->parent = root;
    LightComponent light;
    light.type = LightType::Point;
    light.color = color;
    light.intensity = intensity;
    light.range = range;
    light.castsShadows = false;
    glow->light = light;
    root->children.push_back(std::move(glow));
}

// La caida en espiral hacia el horizonte: acelera, gira sobre si misma y se
// encoge hasta desaparecer.
//
// Lo que NO se porta es la ESPAGUETIZACION - el original estira la pieza sobre
// el eje que apunta al centro con una base no ortogonal, y un TRS no puede
// guardar eso (ver TransformMath.h). Se ve encogerse y girar; no se ve
// estirarse. A los tamanos a los que pasa (centimetros, al final de la caida)
// y a 320x180, son uno o dos pixeles.
Co FallCo(GameObject* node, float time, float spin) {
    State& s = Get();
    // RestoreAll y Reset borran las copias en vuelo: a partir de ahi `node`
    // apunta a un objeto que ya no existe, y la generacion es lo que lo dice.
    const int gen = s.generation;
    const DirectX::XMFLOAT3 center = BlackHole::Center();
    const DirectX::XMFLOAT3 normal = BlackHole::DiscNormal();
    const DirectX::XMFLOAT3 start{node->transform.position[0], node->transform.position[1], node->transform.position[2]};
    const DirectX::XMFLOAT3 offset = Sub(start, center);
    const DirectX::XMFLOAT3 tumble = RandomDir();
    // Lo lejano casi no gira al principio: si no, a varios metros la espiral lo
    // saca de cuadro. El giro se concentra al final, cerca del horizonte.
    const float turns = std::clamp(1.4f / std::max(Len(offset), 0.5f), 0.12f, 1.6f) * Rand(0.9f, 1.2f) *
                        (Rand(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f);
    const DirectX::XMVECTOR n = DirectX::XMLoadFloat3(&normal);
    const DirectX::XMVECTOR off = DirectX::XMLoadFloat3(&offset);
    const DirectX::XMVECTOR axis = DirectX::XMLoadFloat3(&tumble);
    for (float t = 0.0f; t < time; t += GameTime::Delta()) {
        if (gen != s.generation) co_return;
        const float u = t / time;
        const float k = u * u;
        const float ang = u * u * u * 2.0f * kPi * turns;
        DirectX::XMFLOAT3 rotated{};
        DirectX::XMStoreFloat3(&rotated, DirectX::XMVector3Rotate(off, DirectX::XMQuaternionRotationNormal(n, ang)));
        const DirectX::XMFLOAT3 pos = Add(center, Mul(rotated, 1.0f - k));
        const float size = 1.0f + (0.02f - 1.0f) * std::pow(u, 1.6f);
        const DirectX::XMMATRIX m = DirectX::XMMatrixScaling(size, size, size) *
                                    DirectX::XMMatrixRotationAxis(axis, u * spin * kPi + k * spin * 2.0f * kPi) *
                                    DirectX::XMMatrixTranslation(pos.x, pos.y, pos.z);
        DecomposeTo(m, node->transform);
        co_await NextFrame();
    }
    if (gen != s.generation) co_return;
    // Llego: chasquido, rafaga en el horizonte y un golpe a los emisores.
    Sfx::Play("devour", -1.0f, Rand(0.9f, 1.1f));
    Sparks::Burst(center, 40, 2.2f, {1.0f, 0.6f, 0.35f});
    Views::Shake(0.008f, 0.3f);
    for (Laser* l : Lasers::All()) l->Pulse(0.8f);
    for (size_t i = 0; i < s.flying.size(); ++i) {
        if (s.flying[i].first == node) {
            Sparks::StopTrail(s.flying[i].second);
            s.flying.erase(s.flying.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    Remove(node);
}

void Fall(GameObject* node, float time, float spin) {
    State& s = Get();
    if (!node) return;
    const uint32_t trail = Sparks::Trail(node, {1.0f, 0.7f, 0.4f});
    s.flying.push_back({node, trail});
    StartCoroutine(FallCo(node, time, spin), s.owner);
}

// --- Los tirones ----------------------------------------------------------------

// Crujido previo de lo que se va a tragar entero: tiembla cada vez mas, con
// chispas. Termina antes si en el medio alguien lo restauro.
Co Groan(GameObject* node, std::function<void()> sparks) {
    Sfx::Play("metal_groan", -2.0f, Rand(0.85f, 1.15f));
    const float rest[3] = {node->transform.position[0], node->transform.position[1], node->transform.position[2]};
    const float unit = std::max(node->transform.scale[0], 0.001f);
    constexpr int kSteps = 18;
    for (int i = 0; i < kSteps; ++i) {
        if (!Hunger::IsDevoured(node)) break;
        const float k = static_cast<float>(i) / kSteps;
        const DirectX::XMFLOAT3 d{Rand(-1, 1), Rand(-1, 1), Rand(-1, 1)};
        const float a = 0.012f * (0.3f + k) / unit;
        node->transform.position[0] = rest[0] + d.x * a;
        node->transform.position[1] = rest[1] + d.y * a;
        node->transform.position[2] = rest[2] + d.z * a;
        if (i % 6 == 0 && sparks) sparks();
        co_await WaitSeconds(0.05f);
    }
    node->transform.position[0] = rest[0];
    node->transform.position[1] = rest[1];
    node->transform.position[2] = rest[2];
}

// El tiron de una pieza que todavia se puede salvar: se sacude cada vez mas
// fuerte mientras dure la ventana. No limpia el temblor al terminar: de eso se
// encargan TearOff (se la llevaron) o ClampPart (la salvaron).
Co Shudder(const GameObject* part, Laser* holder, float seconds, std::function<void()> sparks, int gen) {
    Sfx::Play("metal_groan", -4.0f, Rand(0.85f, 1.15f));
    const float unit = holder ? holder->LocalUnit() : 1.0f;
    const int steps = std::max(static_cast<int>(seconds / 0.05f), 1);
    for (int i = 0; i < steps; ++i) {
        if (gen != Get().generation || !Pending(part)) co_return;
        const float k = static_cast<float>(i) / steps;
        if (holder) {
            const DirectX::XMFLOAT3 d{Rand(-1, 1), Rand(-1, 1), Rand(-1, 1)};
            holder->ShakePart(const_cast<GameObject*>(part), Mul(d, 0.013f * (0.25f + k) / unit));
        }
        if (i % 5 == 0 && sparks) sparks();
        co_await WaitSeconds(0.05f);
    }
}

GameObject* NextPart(const Laser* l) {
    auto free = [](const GameObject* p) { return p && p->active && !Hunger::IsDevoured(p) && !Pending(p); };
    std::vector<GameObject*> loose;
    for (GameObject* p : l->LooseParts()) {
        if (free(p)) loose.push_back(p);
    }
    if (!loose.empty()) return loose[static_cast<size_t>(Rand(0.0f, static_cast<float>(loose.size()) - 0.001f))];
    GameObject* body = l->BodyPart();
    return free(body) ? body : nullptr;
}

DirectX::XMFLOAT3 CenterOf(const GameObject& node) {
    DirectX::XMFLOAT3 c{};
    return SubtreeCenterWorld(node, c) ? c : ComputeWorldPosition(node);
}

Co WaitWindow(int prompt, float window) {
    if (prompt == 0) {
        co_await WaitSeconds(window);
        co_return;
    }
    co_await WaitUntil([prompt] { return ClampPrompts::Resolved(prompt); });
}

Co TearPartCo(Laser* l, float window, float fallTime) {
    State& s = Get();
    GameObject* part = NextPart(l);
    if (!part) co_return;
    const int gen = s.generation;
    s.pending.push_back(part);
    const int prompt = window > 0.0f ? ClampPrompts::Open(part, window, l->LightColor()) : 0;
    // El temblor corre en paralelo al aviso y dura exactamente lo que la ventana.
    StartCoroutine(Shudder(part, l, window, [l] {
                       l->Pulse(1.1f);
                       l->Spark(0.7f);
                   }, gen),
                   s.owner);
    co_await WaitWindow(prompt, window);
    Unpend(part);
    if (gen != s.generation) co_return;
    if (prompt != 0 && ClampPrompts::Saved(prompt)) {
        l->ClampPart(part);
        Sparks::Burst(CenterOf(*part), 14, 1.1f, {0.65f, 0.95f, 1.0f});
        co_return;
    }

    // Se la lleva. El cuerpo es la ultima: ahi el emisor queda muerto.
    const bool body = part == l->BodyPart();
    s.devoured.push_back({part, [l, part] { l->RestorePart(part); }});
    GameObject* copy = CopyMeshes(*part);
    l->TearOff(part);
    AddGlow(copy, Lerp3(l->LightColor(), {1.0f, 0.25f, 0.25f}, 0.55f), 1.6f, 1.1f);
    Sparks::Burst(CenterOf(*part), body ? 26 : 16, 1.6f, {1.0f, 0.8f, 0.5f});
    Views::Shake(body ? 0.012f : 0.007f, 0.35f);
    Fall(copy, fallTime, body ? 2.5f : 5.0f);
}

Co TearBladeCo(GameObject* blade, float window, float fallTime) {
    State& s = Get();
    const int gen = s.generation;
    s.pending.push_back(blade);
    const int prompt = window > 0.0f ? ClampPrompts::Open(blade, window, {0.7f, 0.85f, 1.0f}) : 0;
    StartCoroutine(Shudder(blade, nullptr, window, [blade] { Fans::Rattle(blade, 1.2f); }, gen), s.owner);
    co_await WaitWindow(prompt, window);
    Unpend(blade);
    if (gen != s.generation) co_return;
    if (prompt != 0 && ClampPrompts::Saved(prompt)) {
        Fans::Rattle(blade, 0.3f);
        Sfx::Play("laser_lock", -6.0f, Rand(1.1f, 1.25f));
        Sparks::Burst(CenterOf(*blade), 12, 1.0f, {0.65f, 0.95f, 1.0f});
        co_return;
    }
    s.devoured.push_back({blade, [blade] { Fans::SetBladeActive(blade, true); }});
    GameObject* copy = CopyMeshes(*blade);
    Fans::SetBladeActive(blade, false);
    Sparks::Burst(CenterOf(*blade), 18, 1.8f, {1.0f, 0.8f, 0.5f});
    Fall(copy, fallTime, 6.0f);
}

Co DevourLaserCo(Laser* l, float fallTime) {
    State& s = Get();
    GameObject* node = l->Node();
    const float beam = l->Beam();
    s.devoured.push_back({node, [l, beam] { l->Restored(beam); }});
    l->SetBeam(0.0f, 0.25f);
    co_await Groan(node, [l] {
        l->Pulse(1.5f);
        l->Spark(1.0f);
    });
    if (!Hunger::IsDevoured(node)) co_return;
    GameObject* copy = CopyMeshes(*node);
    AddGlow(copy, Lerp3(l->LightColor(), {1.0f, 0.2f, 0.25f}, 0.6f), 1.8f, 1.4f);
    l->Swallowed();
    Fall(copy, fallTime, 2.5f);
}

Co DevourBladeCo(GameObject* blade, float fallTime) {
    State& s = Get();
    s.devoured.push_back({blade, [blade] { Fans::SetBladeActive(blade, true); }});
    Fans::Rattle(blade, 1.5f);
    co_await Groan(blade, [blade] { Fans::Rattle(blade, 1.0f); });
    if (!Hunger::IsDevoured(blade)) co_return;
    GameObject* copy = CopyMeshes(*blade);
    Fans::SetBladeActive(blade, false);
    Fall(copy, fallTime, 6.0f);
}

Co DevourLightCo(GameObject* light, float fallTime) {
    State& s = Get();
    s.devoured.push_back({light, [light] { light->active = true; }});
    // La luz se aferra: parpadea, y sale arrancada como un orbe.
    const float e = std::max(light->light->intensity, 0.4f);
    for (float f : {2.5f, 0.2f, 1.8f, 0.1f, 3.0f}) {
        light->light->intensity = e * f;
        co_await WaitSeconds(0.06f);
    }
    light->light->intensity = e;
    if (!Hunger::IsDevoured(light)) co_return;
    const DirectX::XMFLOAT3 at = ComputeWorldPosition(*light);
    GameObject* orb = Spawn("Orb");
    if (!orb) co_return;
    orb->transform.position[0] = at.x;
    orb->transform.position[1] = at.y;
    orb->transform.position[2] = at.z;
    {
        auto ball = std::make_unique<GameObject>();
        ball->name = "Ball";
        ball->primitive = PrimitiveType::Sphere;
        ball->materialPath = L"Assets/Materials/Orb.strmat";
        ball->castShadows = false;
        ball->transform.scale[0] = ball->transform.scale[1] = ball->transform.scale[2] = 0.1f;
        ball->parent = orb;
        GameObject* raw = ball.get();
        orb->children.push_back(std::move(ball));
        if (Material* m = SceneService::UniqueMaterial(*raw)) {
            const DirectX::XMFLOAT3 c = Lerp3(light->light->color, {1.0f, 1.0f, 1.0f}, 0.5f);
            m->userParams[1] = {c.x, c.y, c.z, 0.0f};
        }
    }
    AddGlow(orb, light->light->color, e * 3.0f, std::max(light->light->range, 1.0f));
    light->active = false;
    Sparks::Burst(at, 24, 1.5f, Lerp3(light->light->color, {1.0f, 1.0f, 1.0f}, 0.4f));
    Sfx::Play("spark", -6.0f, Rand(0.7f, 1.0f));
    Fall(orb, fallTime, 3.0f);
}

Co DevourPropCo(GameObject* node, float fallTime, std::string rip) {
    State& s = Get();
    s.devoured.push_back({node, [node] { node->active = true; }});
    co_await Groan(node, [node] { Sparks::Burst(CenterOf(*node), 18, 1.4f, {1.0f, 0.8f, 0.5f}); });
    if (!Hunger::IsDevoured(node)) co_return;
    GameObject* copy = CopyMeshes(*node);
    AddGlow(copy, {1.0f, 0.45f, 0.3f}, 1.5f, 1.2f);
    const DirectX::XMFLOAT3 at = CenterOf(*node);
    node->active = false;
    if (!rip.empty()) Sfx::Play(rip, 0.0f, Rand(0.85f, 1.0f));
    Sparks::Burst(at, 40, 2.0f, {1.0f, 0.85f, 0.6f});
    Views::Shake(0.015f, 0.4f);
    Fall(copy, fallTime, 1.5f);
}

// El golpe de la onda en una luz del exterior: destello, caida y vuelta.
Co LightHit(GameObject* light, float strength) {
    if (!light->light) co_return;
    const float e = light->light->intensity;
    light->light->intensity = e * (1.0f + 2.0f * strength);
    co_await WaitSeconds(0.04f);
    light->light->intensity = e * 0.1f;
    co_await WaitSeconds(0.08f);
    for (float t = 0.0f; t < 0.2f; t += GameTime::Delta()) {
        light->light->intensity = e * (0.1f + 0.9f * t / 0.2f);
        co_await NextFrame();
    }
    light->light->intensity = e;
}

// La onda cruza la sala.
void RoomHit(float strength) {
    Views::Shake(0.006f + 0.014f * strength, 0.45f);
    StartCoroutine(Lighting::Flicker(strength), Get().owner);
    Monitors::GlitchAll(std::clamp(strength, 0.3f, 1.0f));
    if (ScreenFlash::Alpha() <= 0.001f) {
        ScreenFlash::Set({1.0f, 0.4f, 0.3f}, 0.16f * strength);
        StartCoroutine(ScreenFlash::AlphaTo(0.0f, 0.35f), Get().owner);
    }
}

Co WaveCo(GameObject* ring, GameObject* shell, float strength) {
    State& s = Get();
    const int resets = s.resets;
    const DirectX::XMFLOAT3 center = BlackHole::Center();
    const DirectX::XMFLOAT3 up = BlackHole::DiscNormal();
    // El anillo acostado en el plano del disco: su +Y es la normal del disco.
    const DirectX::XMVECTOR u = DirectX::XMLoadFloat3(&up);
    const DirectX::XMVECTOR ref = std::fabs(up.z) < 0.9f ? DirectX::XMVectorSet(0, 0, -1, 0) : DirectX::XMVectorSet(1, 0, 0, 0);
    const DirectX::XMVECTOR side = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(u, ref));
    const DirectX::XMVECTOR fwd = DirectX::XMVector3Cross(side, u);
    DirectX::XMMATRIX basis = DirectX::XMMatrixIdentity();
    basis.r[0] = side;
    basis.r[1] = u;
    basis.r[2] = fwd;
    Material* ringMat = SceneService::UniqueMaterial(*ring);
    Material* shellMat = SceneService::UniqueMaterial(*shell);
    const float seed = Rand(0.0f, 100.0f);
    if (ringMat) ringMat->userParams[0] = {0.0f, 0.0f, seed, 0.08f};
    if (shellMat) shellMat->userParams[0] = {1.0f, 0.0f, seed, 0.08f};
    if (ringMat) ringMat->userParams[1] = {kWaveColor.x, kWaveColor.y, kWaveColor.z, 0.0f};
    if (shellMat) shellMat->userParams[1] = {kWaveColor.x, kWaveColor.y, kWaveColor.z, 0.0f};
    for (float t = 0.0f; t < kWaveTime; t += GameTime::Delta()) {
        const float x = t / kWaveTime;
        // Sale disparado y frena.
        const float r = std::max(kWaveRadius * (1.0f - std::pow(1.0f - x, 3.0f)), 0.001f);
        const float fade = std::pow(1.0f - x, 1.5f) * strength;
        DecomposeTo(DirectX::XMMatrixScaling(r, 1.0f, r) * basis * DirectX::XMMatrixTranslation(center.x, center.y, center.z),
                    ring->transform);
        shell->transform.position[0] = center.x;
        shell->transform.position[1] = center.y;
        shell->transform.position[2] = center.z;
        shell->transform.scale[0] = shell->transform.scale[1] = shell->transform.scale[2] = r * 2.0f;
        if (ringMat) ringMat->userParams[0].y = fade * 2.2f;
        if (shellMat) shellMat->userParams[0].y = fade * 0.9f;
        co_await NextFrame();
        // Reset borra las ondas en vuelo (es una partida nueva).
        if (resets != s.resets) co_return;
    }
    Remove(ring);
    Remove(shell);
    --s.waves;
}

GameObject* WaveMesh(const char* name, PrimitiveType primitive) {
    GameObject* n = Spawn(name);
    if (!n) return nullptr;
    n->primitive = primitive;
    n->materialPath = L"Assets/Materials/Shockwave.strmat";
    n->faceCulling = false;
    return n;
}

} // namespace

void Hunger::Install(GameObject* owner) {
    // El dueno de la partida anterior ya no existe si la escena se recargo
    // (volver al menu): Reset() recorreria sus hijos, que estan liberados. Lo
    // que colgaba de el se fue con el.
    Get().owner = nullptr;
    Reset();
    Get().owner = owner;
}

void Hunger::Reset() {
    State& s = Get();
    ++s.generation;
    ++s.resets;
    for (auto& f : s.flying) Sparks::StopTrail(f.second);
    if (s.owner) {
        auto& kids = s.owner->children;
        kids.erase(std::remove_if(kids.begin(), kids.end(),
                                  [](const std::unique_ptr<GameObject>& c) {
                                      return c && (c->name == "Devoured" || c->name == "Orb" ||
                                                   c->name == "ShockRing" || c->name == "ShockShell");
                                  }),
                   kids.end());
    }
    s.flying.clear();
    s.devoured.clear();
    s.pending.clear();
    s.waves = 0;
}

void Hunger::Shockwave(float strength) {
    State& s = Get();
    if (!s.owner || !BlackHole::Visible()) return;
    const DirectX::XMFLOAT3 center = BlackHole::Center();
    const DirectX::XMFLOAT3 normal = BlackHole::DiscNormal();
    Sfx::Play("shockwave", LinearToDb(std::clamp(0.35f + strength * 0.5f, 0.2f, 1.0f)), Rand(0.9f, 1.1f));

    GameObject* ring = WaveMesh("ShockRing", PrimitiveType::Plane);
    GameObject* shell = WaveMesh("ShockShell", PrimitiveType::Sphere);
    if (ring && shell) {
        ++s.waves;
        StartCoroutine(WaveCo(ring, shell, strength), s.owner);
    }

    if (Shield::Visible()) {
        Shield::Ripple({-normal.x, -normal.y, -normal.z});
        Shield::Flash(0.4f * strength);
    }
    // Cada cosa recibe el golpe cuando el frente la alcanza.
    for (Laser* l : Lasers::All()) {
        if (!Alive(l)) continue;
        AtRadius(center, ComputeWorldPosition(*l->Node()), [l, strength] {
            l->Pulse(1.2f * strength);
            l->Spark(strength);
        });
    }
    for (GameObject* blade : Fans::Blades()) {
        if (IsDevoured(blade)) continue;
        AtRadius(center, CenterOf(*blade), [blade, strength] { Fans::Rattle(blade, strength); });
    }
    for (GameObject* light : OutsideLights()) {
        if (IsDevoured(light)) continue;
        AtRadius(center, ComputeWorldPosition(*light), [light, strength] {
            StartCoroutine(LightHit(light, strength), Get().owner);
            Sparks::Burst(ComputeWorldPosition(*light), static_cast<int>(10 + 20 * strength), 1.2f, {1.0f, 0.85f, 0.5f});
        });
    }
    if (const GameObject* cam = FindActiveCamera(SceneService::Roots())) {
        AtRadius(center, ComputeWorldPosition(*cam), [strength] { RoomHit(strength); });
    }
}

bool Hunger::IsDevoured(const GameObject* node) {
    for (const Devoured& d : Get().devoured) {
        if (d.node == node) return true;
    }
    return false;
}

bool Hunger::Alive(const Laser* l) { return l && !IsDevoured(l->Node()) && !l->Dead(); }

int Hunger::OperationalLasers() {
    int n = 0;
    for (Laser* l : Lasers::All()) n += Alive(l) && l->Operational() ? 1 : 0;
    return n;
}

Laser* Hunger::NextLaser(const std::vector<int>& order) {
    const auto& all = Lasers::All();
    for (int i : order) {
        if (i >= 0 && i < static_cast<int>(all.size()) && Alive(all[static_cast<size_t>(i)])) return all[static_cast<size_t>(i)];
    }
    return nullptr;
}

Laser* Hunger::NextTornLaser(bool spread) {
    std::vector<Laser*> left;
    for (Laser* l : Lasers::All()) {
        if (Alive(l) && NextPart(l)) left.push_back(l);
    }
    if (left.empty()) return nullptr;
    int best = left.front()->Torn();
    for (Laser* l : left) best = spread ? std::min(best, l->Torn()) : std::max(best, l->Torn());
    // Entre los que empatan, uno al azar (si no, siempre cae el mismo).
    std::vector<Laser*> tied;
    for (Laser* l : left) {
        if (l->Torn() == best) tied.push_back(l);
    }
    return tied[static_cast<size_t>(Rand(0.0f, static_cast<float>(tied.size()) - 0.001f))];
}

GameObject* Hunger::NextBlade() {
    for (GameObject* b : Fans::Blades()) {
        if (!IsDevoured(b) && !Pending(b)) return b;
    }
    return nullptr;
}

std::vector<GameObject*> Hunger::RemainingBlades() {
    std::vector<GameObject*> out;
    for (GameObject* b : Fans::Blades()) {
        if (!IsDevoured(b) && !Pending(b)) out.push_back(b);
    }
    return out;
}

std::vector<GameObject*> Hunger::NextLights(int count) {
    const DirectX::XMFLOAT3 center = BlackHole::Center();
    std::vector<GameObject*> left;
    for (GameObject* l : OutsideLights()) {
        if (!IsDevoured(l)) left.push_back(l);
    }
    std::sort(left.begin(), left.end(), [&center](const GameObject* a, const GameObject* b) {
        return Len(Sub(ComputeWorldPosition(*a), center)) < Len(Sub(ComputeWorldPosition(*b), center));
    });
    if (static_cast<int>(left.size()) > count) left.resize(static_cast<size_t>(std::max(count, 0)));
    return left;
}

void Hunger::TearPart(Laser* l, float window, float fallTime) {
    if (!Alive(l)) return;
    StartCoroutine(TearPartCo(l, window, fallTime), Get().owner);
}

void Hunger::TearBlade(GameObject* blade, float window, float fallTime) {
    if (!blade || IsDevoured(blade) || Pending(blade)) return;
    StartCoroutine(TearBladeCo(blade, window, fallTime), Get().owner);
}

void Hunger::DevourLaser(Laser* l, float fallTime) {
    if (!Alive(l)) return;
    StartCoroutine(DevourLaserCo(l, fallTime), Get().owner);
}

void Hunger::DevourBlade(GameObject* blade, float fallTime) {
    if (!blade || IsDevoured(blade)) return;
    StartCoroutine(DevourBladeCo(blade, fallTime), Get().owner);
}

void Hunger::DevourLight(GameObject* light, float fallTime) {
    if (!light || !light->light || IsDevoured(light)) return;
    StartCoroutine(DevourLightCo(light, fallTime), Get().owner);
}

void Hunger::DevourProp(GameObject* node, float fallTime, const char* ripSound) {
    if (!node || IsDevoured(node)) return;
    StartCoroutine(DevourPropCo(node, fallTime, ripSound ? ripSound : ""), Get().owner);
}

void Hunger::Disintegrate(float strength, const DirectX::XMFLOAT3& color) {
    if (!BlackHole::Visible()) return;
    Sparks::Shards(BlackHole::Center(), std::max(BlackHole::SphereRadius() * 1.15f, 0.02f), strength, color);
    Sfx::Play("shockwave", LinearToDb(std::clamp(0.35f + strength * 0.35f, 0.2f, 1.0f)), Rand(0.55f, 0.75f));
}

void Hunger::RestoreAll() {
    State& s = Get();
    // Los tirones en curso se dan por cancelados y los avisos se cierran.
    ++s.generation;
    s.pending.clear();
    ClampPrompts::Clear();
    for (Laser* l : Lasers::All()) l->ClearShakes();
    for (auto& f : s.flying) {
        Sparks::StopTrail(f.second);
        Remove(f.first);
    }
    s.flying.clear();
    int i = 0;
    for (Devoured& d : s.devoured) {
        const GameObject* node = d.node;
        auto restore = d.restore;
        Later(0.25f * static_cast<float>(i), [node, restore] {
            restore();
            if (node) Sparks::Burst(CenterOf(*node), 20, 1.0f, {0.5f, 0.9f, 1.0f});
            Sfx::Play("monitor_on", -8.0f, Rand(0.8f, 1.1f));
        });
        ++i;
    }
    s.devoured.clear();
}

int Hunger::DevouredCount() { return static_cast<int>(Get().devoured.size()); }
int Hunger::FlyingCount() { return static_cast<int>(Get().flying.size()); }
int Hunger::WavesAlive() { return Get().waves; }
int Hunger::PendingCount() { return static_cast<int>(Get().pending.size()); }

} // namespace anomaly
