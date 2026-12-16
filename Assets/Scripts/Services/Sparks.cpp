#include "Sparks.h"

#include "Engine/Project.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace strace;

namespace anomaly {

namespace {

// Un tope, para que una rafaga de mas no se coma el frame. Los numeros del
// original suman unos pocos cientos en el peor momento del climax.
constexpr size_t kMaxParticles = 6000;

struct Particle {
    DirectX::XMFLOAT3 pos;
    DirectX::XMFLOAT3 vel;
    DirectX::XMFLOAT3 color;
    float life = 0.7f;
    float age = 0.0f;
    float gravity = -2.5f;
    float damping = 0.0f;
    float size = 0.025f; // metros, como el quad del original
    bool shard = false;  // los fragmentos crecen y se encogen con una curva
};

struct TrailState {
    uint32_t id = 0;
    const GameObject* node = nullptr;
    DirectX::XMFLOAT3 color{};
    float carry = 0.0f; // fraccion de particula pendiente de emitir
};

struct State {
    std::vector<Particle> particles;
    std::vector<TrailState> trails;
    uint32_t nextTrail = 1;
    std::mt19937 rng{7341};
    bool calm = false;
    int drawn = 0;
};

State& Get() {
    static State s;
    return s;
}

float Rand(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(Get().rng); }

// Una direccion al azar uniforme en la esfera (`spread = 180` del original).
DirectX::XMFLOAT3 RandomDir() {
    const float z = Rand(-1.0f, 1.0f);
    const float a = Rand(0.0f, 6.2831853f);
    const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return {r * std::cos(a), r * std::sin(a), z};
}

void Push(const Particle& p) {
    State& s = Get();
    if (s.particles.size() >= kMaxParticles) return;
    s.particles.push_back(p);
}

// La rampa del original (`_spark_ramp`): blanco calido al nacer, el tinte al
// 30% de la vida, y transparente al final.
UiColor RampAt(const DirectX::XMFLOAT3& color, float t) {
    const DirectX::XMFLOAT3 white{1.0f, 0.98f, 0.9f};
    if (t < 0.3f) {
        const float k = t / 0.3f;
        return UiColor::Rgba(white.x + (color.x - white.x) * k, white.y + (color.y - white.y) * k,
                             white.z + (color.z - white.z) * k, 1.0f);
    }
    const float k = (t - 0.3f) / 0.7f;
    return UiColor::Rgba(color.x, color.y, color.z, 1.0f - k);
}

// La curva de tamano de los fragmentos: nacen chicos, crecen rapido y se
// encogen hasta desaparecer (la `Curve` del original: 0,15 -> 1 al 20% -> 0).
float ShardCurve(float t) {
    if (t < 0.2f) return 0.15f + 0.85f * (t / 0.2f);
    return 1.0f - (t - 0.2f) / 0.8f;
}

} // namespace

void Sparks::Burst(const DirectX::XMFLOAT3& pos, int amount, float speed, const DirectX::XMFLOAT3& color) {
    State& s = Get();
    const int n = s.calm ? std::max(amount / 2, 1) : std::max(amount, 1);
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = pos;
        const DirectX::XMFLOAT3 d = RandomDir();
        const float v = Rand(speed * 0.3f, speed);
        p.vel = {d.x * v, d.y * v, d.z * v};
        p.color = color;
        p.life = 0.7f;
        // `explosiveness = 0.95`: casi todas a la vez, alguna un poquito tarde.
        p.age = -Rand(0.0f, 0.035f);
        p.gravity = -2.5f;
        p.size = 0.025f * Rand(0.5f, 1.2f);
        Push(p);
    }
}

void Sparks::Shards(const DirectX::XMFLOAT3& center, float radius, float strength, const DirectX::XMFLOAT3& color) {
    State& s = Get();
    int n = std::max(static_cast<int>(140.0f * strength), 12);
    if (s.calm) n = std::max(n / 2, 6);
    const float life = 4.5f + 3.5f * strength;
    for (int i = 0; i < n; ++i) {
        Particle p;
        const DirectX::XMFLOAT3 d = RandomDir();
        // Desde la SUPERFICIE de la esfera de emision, hacia afuera: es el
        // horizonte el que revienta, no un punto en su centro.
        const float r = std::max(radius, 0.02f) * std::cbrt(Rand(0.0f, 1.0f));
        p.pos = {center.x + d.x * r, center.y + d.y * r, center.z + d.z * r};
        const float v = Rand(0.2f, 1.5f) * strength;
        p.vel = {d.x * v, d.y * v, d.z * v};
        p.color = color;
        p.life = life;
        p.age = -Rand(0.0f, life * 0.12f); // `explosiveness = 0.88`
        p.gravity = 0.0f;
        p.damping = Rand(0.1f, 0.45f);
        p.size = 0.06f * Rand(0.7f, 2.4f);
        p.shard = true;
        Push(p);
    }
}

void Sparks::ShieldShards(const DirectX::XMFLOAT3& center, float radius, const DirectX::XMFLOAT3& rim,
                          const DirectX::XMFLOAT3& color) {
    State& s = Get();
    const int n = s.calm ? 45 : 90;
    for (int i = 0; i < n; ++i) {
        Particle p;
        const DirectX::XMFLOAT3 d = RandomDir();
        p.pos = {center.x + d.x * radius, center.y + d.y * radius, center.z + d.z * radius};
        const float v = Rand(1.5f, 4.0f);
        p.vel = {d.x * v, d.y * v, d.z * v};
        // La rampa del original va del borde al campo; aqui la rampa comun
        // arranca blanca, que a esta escala es el mismo destello.
        p.color = {(rim.x + color.x) * 0.5f, (rim.y + color.y) * 0.5f, (rim.z + color.z) * 0.5f};
        p.life = 2.2f;
        p.gravity = 0.0f;
        p.damping = Rand(0.5f, 1.5f);
        p.size = 0.045f * Rand(0.4f, 1.2f);
        Push(p);
    }
}

uint32_t Sparks::Trail(const GameObject* node, const DirectX::XMFLOAT3& color) {
    State& s = Get();
    TrailState t;
    t.id = s.nextTrail++;
    t.node = node;
    t.color = color;
    s.trails.push_back(t);
    return t.id;
}

void Sparks::StopTrail(uint32_t id) {
    auto& trails = Get().trails;
    trails.erase(std::remove_if(trails.begin(), trails.end(), [id](const TrailState& t) { return t.id == id; }),
                 trails.end());
}

void Sparks::SetCalm(bool calm) { Get().calm = calm; }

void Sparks::Clear() {
    State& s = Get();
    s.particles.clear();
    s.trails.clear();
    s.drawn = 0;
}

int Sparks::Alive() { return static_cast<int>(Get().particles.size()); }
int Sparks::DrawnLastFrame() { return Get().drawn; }

void Sparks::Update(float dt) {
    State& s = Get();

    // Las estelas: 60 particulas por 0,6 s de vida en el original, o sea unas
    // cien por segundo, de una esfera de 8 cm alrededor de lo que cae.
    for (TrailState& t : s.trails) {
        if (!t.node) continue;
        const DirectX::XMFLOAT3 at = ComputeWorldPosition(*t.node);
        t.carry += dt * (s.calm ? 50.0f : 100.0f);
        while (t.carry >= 1.0f) {
            t.carry -= 1.0f;
            Particle p;
            const DirectX::XMFLOAT3 d = RandomDir();
            const float r = 0.08f * std::cbrt(Rand(0.0f, 1.0f));
            p.pos = {at.x + d.x * r, at.y + d.y * r, at.z + d.z * r};
            const float v = Rand(0.1f, 0.6f);
            p.vel = {d.x * v, d.y * v, d.z * v};
            p.color = t.color;
            p.life = 0.6f;
            p.gravity = 0.0f;
            Push(p);
        }
    }

    // La simulacion. Integracion explicita: a 60 fps y con vidas de menos de un
    // segundo no hace falta nada mejor, y es lo que hace CPUParticles3D.
    for (Particle& p : s.particles) {
        p.age += dt;
        if (p.age < 0.0f) continue;
        p.vel.y += p.gravity * dt;
        if (p.damping > 0.0f) {
            const float k = std::max(0.0f, 1.0f - p.damping * dt);
            p.vel = {p.vel.x * k, p.vel.y * k, p.vel.z * k};
        }
        p.pos = {p.pos.x + p.vel.x * dt, p.pos.y + p.vel.y * dt, p.pos.z + p.vel.z * dt};
    }
    s.particles.erase(std::remove_if(s.particles.begin(), s.particles.end(),
                                     [](const Particle& p) { return p.age >= p.life; }),
                      s.particles.end());

    // El dibujo.
    s.drawn = 0;
    if (s.particles.empty()) return;
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    if (!camera || !camera->camera) return;
    const float w = UiService::Width();
    const float h = UiService::Height();
    if (w <= 0.0f || h <= 0.0f) return;
    const DirectX::XMMATRIX viewProj =
        ComputeGameCameraView(*camera) * ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D, w / h);
    // Cuantos pixeles mide un metro a un metro de distancia: con esto un
    // fragmento de 6 cm cerca de la camara son varios pixeles y lejos uno.
    const float tanHalf = std::tan(camera->camera->fovYDegrees * 0.5f * 0.0174532925f);
    const float pxPerMeterAt1 = h / (2.0f * std::max(tanHalf, 0.01f));

    UiDrawList& ui = UiService::Frame();
    const float alphaScale = s.calm ? 0.6f : 1.0f;
    for (const Particle& p : s.particles) {
        if (p.age < 0.0f) continue;
        const DirectX::XMVECTOR clip = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&p.pos), viewProj);
        const float cw = DirectX::XMVectorGetW(clip);
        if (cw <= 0.05f) continue;
        const float x = (DirectX::XMVectorGetX(clip) / cw * 0.5f + 0.5f) * w;
        const float y = (0.5f - DirectX::XMVectorGetY(clip) / cw * 0.5f) * h;
        if (x < -4.0f || y < -4.0f || x > w + 4.0f || y > h + 4.0f) continue;
        const float t = std::clamp(p.age / p.life, 0.0f, 1.0f);
        float size = p.size * (p.shard ? ShardCurve(t) : 1.0f);
        float px = std::round(size * pxPerMeterAt1 / cw);
        if (px < 1.0f) px = 1.0f;
        if (px > 4.0f) px = 4.0f;
        UiColor c = RampAt(p.color, t);
        c.a *= alphaScale;
        if (c.a <= 0.01f) continue;
        ui.AddRect(UiRect{std::floor(x - px * 0.5f), std::floor(y - px * 0.5f), px, px}, c);
        ++s.drawn;
    }
}

} // namespace anomaly
