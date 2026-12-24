#include "Pantallas.h"
#include "FocusNav.h"
#include "Fase4.h"
#include "finales/Finales.h"

#include "../../Services/CinematicSkip.h"
#include "../../Services/GameFlow.h"
#include "../../Services/MeshPoints.h"
#include "../../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/Screens.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/SceneTransform.h"

#include <DirectXMath.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

using namespace strace;
namespace dx = DirectX;
using namespace anomaly;

#pragma optimize("gt", on)

namespace {

namespace solaxis {

constexpr float kPi = 3.14159265f;
constexpr float kTau = 6.2831853f;
constexpr float kAxisX = 0.76604444f;
constexpr float kAxisY = -0.64278761f;

struct Tone {
    float r;
    float g;
    float b;
};

constexpr Tone kWhite{1.0f, 0.97f, 0.92f};
constexpr Tone kSteel{0.62f, 0.68f, 0.76f};
constexpr Tone kAmber{1.0f, 0.62f, 0.18f};
constexpr Tone kEmber{1.0f, 0.34f, 0.05f};
constexpr Tone kGreen{0.42f, 1.0f, 0.58f};

struct Run {
    std::int16_t x;
    std::int16_t y;
    std::int16_t n;
    std::int16_t h;
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
};

struct Label {
    int x;
    int y;
    std::string text;
    Tone tone;
    float alpha;
};

struct Picture {
    std::vector<Run> runs;
    std::vector<Label> labels;
};

float Sat(float v) { return std::clamp(v, 0.0f, 1.0f); }
float Mix(float a, float b, float t) { return a + (b - a) * t; }
Tone Blend(const Tone& a, const Tone& b, float t) { return {Mix(a.r, b.r, t), Mix(a.g, b.g, t), Mix(a.b, b.b, t)}; }

float Ease(float time, float from, float length) {
    const float t = Sat((time - from) / length);
    return t * t * (3.0f - 2.0f * t);
}

float Noise(int i) {
    std::uint32_t v = static_cast<std::uint32_t>(i) * 374761393u + 668265263u;
    v = (v ^ (v >> 13)) * 1274126177u;
    return static_cast<float>((v ^ (v >> 16)) & 1023u) / 1023.0f;
}

struct Canvas {
    int w = 0;
    int h = 0;
    std::vector<float> light;
    std::vector<float> glow;
    std::vector<float> temp;

    void Reset(int width, int height) {
        w = width;
        h = height;
        light.assign(static_cast<size_t>(w) * h * 3, 0.0f);
    }

    void Add(int x, int y, const Tone& c, float a) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.0f) return;
        float* p = &light[(static_cast<size_t>(y) * w + x) * 3];
        p[0] += c.r * a;
        p[1] += c.g * a;
        p[2] += c.b * a;
    }

    void Shade(int x, int y, float keep) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        float* p = &light[(static_cast<size_t>(y) * w + x) * 3];
        p[0] *= keep;
        p[1] *= keep;
        p[2] *= keep;
    }

    void Point(float x, float y, const Tone& c, float a) {
        const float fx = x - 0.5f;
        const float fy = y - 0.5f;
        const int ix = static_cast<int>(std::floor(fx));
        const int iy = static_cast<int>(std::floor(fy));
        const float tx = fx - static_cast<float>(ix);
        const float ty = fy - static_cast<float>(iy);
        Add(ix, iy, c, a * (1.0f - tx) * (1.0f - ty));
        Add(ix + 1, iy, c, a * tx * (1.0f - ty));
        Add(ix, iy + 1, c, a * (1.0f - tx) * ty);
        Add(ix + 1, iy + 1, c, a * tx * ty);
    }

    void Line(float x0, float y0, float x1, float y1, const Tone& c, float a) {
        const float length = std::hypot(x1 - x0, y1 - y0);
        const int steps = std::max(1, static_cast<int>(std::ceil(length)));
        for (int i = 0; i < steps; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(steps);
            Point(Mix(x0, x1, t), Mix(y0, y1, t), c, a * std::min(1.0f, length / static_cast<float>(steps) + 0.15f));
        }
    }

    void Arc(float cx, float cy, float rx, float ry, float turn, float from, float to, const Tone& c, float a) {
        if (to <= from || a <= 0.0f) return;
        const int steps = std::max(6, static_cast<int>((to - from) * std::max(rx, ry) * 0.5f));
        const float cs = std::cos(turn);
        const float sn = std::sin(turn);
        float px = 0.0f;
        float py = 0.0f;
        for (int i = 0; i <= steps; ++i) {
            const float e = from + (to - from) * static_cast<float>(i) / static_cast<float>(steps);
            const float u = rx * std::cos(e);
            const float v = ry * std::sin(e);
            const float x = cx + u * cs - v * sn;
            const float y = cy + u * sn + v * cs;
            if (i > 0) Line(px, py, x, y, c, a);
            px = x;
            py = y;
        }
    }

    void Box(float x, float y, float bw, float bh, const Tone& c, float a) {
        for (int j = static_cast<int>(y); j < static_cast<int>(y + bh); ++j) {
            for (int i = static_cast<int>(x); i < static_cast<int>(x + bw); ++i) Add(i, j, c, a);
        }
    }

    void Flare(float cx, float cy, float radius, const Tone& c, float a) {
        if (a <= 0.0f) return;
        for (int j = static_cast<int>(cy - radius); j <= static_cast<int>(cy + radius); ++j) {
            for (int i = static_cast<int>(cx - radius); i <= static_cast<int>(cx + radius); ++i) {
                const float d = std::hypot(static_cast<float>(i) + 0.5f - cx, static_cast<float>(j) + 0.5f - cy);
                const float f = Sat(1.0f - d / radius);
                Add(i, j, c, a * f * f);
            }
        }
    }

    void Bloom(float strength) {
        const int gw = (w + 1) / 2;
        const int gh = (h + 1) / 2;
        const size_t size = static_cast<size_t>(gw) * gh * 3;
        glow.assign(size, 0.0f);
        temp.assign(size, 0.0f);
        float* small = glow.data();
        float* spare = temp.data();
        float* full = light.data();
        const float* src = full;
        for (int y = 0; y < h; ++y) {
            float* row = small + static_cast<size_t>(y / 2) * gw * 3;
            for (int x = 0; x < w; ++x, src += 3) {
                if (src[0] <= 0.25f && src[1] <= 0.25f && src[2] <= 0.25f) continue;
                float* q = row + (x / 2) * 3;
                if (src[0] > 0.25f) q[0] += (src[0] - 0.25f) * 0.25f;
                if (src[1] > 0.25f) q[1] += (src[1] - 0.25f) * 0.25f;
                if (src[2] > 0.25f) q[2] += (src[2] - 0.25f) * 0.25f;
            }
        }
        const int line = gw * 3;
        for (int pass = 0; pass < 2; ++pass) {
            const float* from = pass == 0 ? small : spare;
            float* to = pass == 0 ? spare : small;
            const int step = pass == 0 ? 3 : line;
            const int limit = pass == 0 ? gw : gh;
            for (int y = 0; y < gh; ++y) {
                for (int x = 0; x < gw; ++x) {
                    const int at = pass == 0 ? x : y;
                    const size_t here = static_cast<size_t>(y) * line + static_cast<size_t>(x) * 3;
                    const float* c = from + here;
                    const float* l1 = at > 0 ? c - step : c;
                    const float* l2 = at > 1 ? c - step * 2 : l1;
                    const float* r1 = at < limit - 1 ? c + step : c;
                    const float* r2 = at < limit - 2 ? c + step * 2 : r1;
                    float* q = to + here;
                    q[0] = (l2[0] + r2[0]) * 0.12f + (l1[0] + r1[0]) * 0.23f + c[0] * 0.30f;
                    q[1] = (l2[1] + r2[1]) * 0.12f + (l1[1] + r1[1]) * 0.23f + c[1] * 0.30f;
                    q[2] = (l2[2] + r2[2]) * 0.12f + (l1[2] + r1[2]) * 0.23f + c[2] * 0.30f;
                }
            }
        }
        float* dst = full;
        for (int y = 0; y < h; ++y) {
            const float* row = small + static_cast<size_t>(y / 2) * line;
            for (int x = 0; x < w; ++x, dst += 3) {
                const float* q = row + (x / 2) * 3;
                dst[0] += q[0] * strength;
                dst[1] += q[1] * strength;
                dst[2] += q[2] * strength;
            }
        }
    }

    void Emit(std::vector<Run>& runs) const {
        runs.clear();
        std::vector<int> above(static_cast<size_t>(w), -1);
        std::vector<std::uint8_t> row(static_cast<size_t>(w) * 3);
        const float* p = light.data();
        for (int y = 0; y < h; ++y) {
            std::uint8_t* q = row.data();
            for (int x = 0; x < w * 3; ++x, ++p, ++q) {
                const float v = *p <= 0.75f ? *p : 0.75f + 0.25f * (1.0f - std::exp(-(*p - 0.75f) * 2.0f));
                *q = static_cast<std::uint8_t>(std::min(255, static_cast<int>(v * 15.0f + 0.5f) * 17));
            }
            const std::uint8_t* c = row.data();
            int x = 0;
            while (x < w) {
                const std::uint8_t r = c[x * 3];
                const std::uint8_t g = c[x * 3 + 1];
                const std::uint8_t b = c[x * 3 + 2];
                int end = x + 1;
                while (end < w && c[end * 3] == r && c[end * 3 + 1] == g && c[end * 3 + 2] == b) ++end;
                if (r || g || b) {
                    const int last = above[static_cast<size_t>(x)];
                    if (last >= 0 && runs[static_cast<size_t>(last)].n == end - x && runs[static_cast<size_t>(last)].r == r &&
                        runs[static_cast<size_t>(last)].g == g && runs[static_cast<size_t>(last)].b == b &&
                        runs[static_cast<size_t>(last)].y + runs[static_cast<size_t>(last)].h == y) {
                        ++runs[static_cast<size_t>(last)].h;
                    } else {
                        above[static_cast<size_t>(x)] = static_cast<int>(runs.size());
                        runs.push_back({static_cast<std::int16_t>(x), static_cast<std::int16_t>(y), static_cast<std::int16_t>(end - x), 1, r, g, b});
                    }
                }
                x = end;
            }
        }
    }
};

void Singularity(Canvas& c, float cx, float cy, float R, float time, float form, float orbits, float alpha) {
    if (alpha <= 0.0f || R < 2.0f) return;
    const float px = 1.0f / R;
    const float pull = (1.0f - form) * (1.0f - form);
    const auto place = [&](float u, float v, float& x, float& y) {
        x = cx + (u * kAxisX + v * kAxisY) * R;
        y = cy + (u * kAxisY - v * kAxisX) * R;
    };
    const int count = std::clamp(static_cast<int>(R * R * 2.4f), 130, 700);
    struct Speck {
        float x;
        float y;
        float a;
        Tone tone;
    };
    std::vector<Speck> front;
    for (int i = 0; i < count; ++i) {
        const float k = Noise(i * 7 + 1);
        const float rd = 1.28f + 1.55f * k * k;
        const float spin = 2.6f * std::pow(rd, -1.5f);
        const float th = Noise(i * 7 + 2) * kTau + time * spin * 2.2f + pull * (3.0f + 4.0f * Noise(i * 7 + 3));
        const float radius = rd * (1.0f + 2.4f * pull);
        const float heat = Sat((rd - 1.28f) / 1.3f);
        const Tone tone = heat < 0.35f ? Blend(kWhite, kAmber, heat / 0.35f) : Blend(kAmber, kEmber, (heat - 0.35f) / 0.65f);
        const float doppler = 1.0f + 0.65f * std::cos(th);
        const float a = alpha * doppler * (0.62f - 0.30f * heat) * (1.0f + 1.6f * pull);
        const float s = std::sin(th);
        const float u = radius * std::cos(th);
        const float lift = (Noise(i * 7 + 4) - 0.5f) * 0.07f;
        float x = 0.0f;
        float y = 0.0f;
        place(u, s * radius * (0.10f + 0.45f * pull) + lift, x, y);
        if (s < 0.0f) {
            front.push_back({x, y, a, tone});
        } else if (std::hypot(u, s * radius * 0.10f) > 1.05f) {
            c.Point(x, y, tone, a * 0.7f);
        }
        if (s > 0.0f && form > 0.35f) {
            const float bend = 1.09f + (rd - 1.28f) * 0.26f;
            const float grow = Sat((form - 0.35f) / 0.65f);
            place(bend * std::cos(th), bend * s, x, y);
            c.Point(x, y, tone, a * 1.35f * grow);
            if (i % 2 == 0) {
                place(bend * 0.93f * std::cos(th), -bend * 0.93f * s, x, y);
                c.Point(x, y, tone, a * 0.55f * grow);
            }
        }
    }
    c.Arc(cx, cy, R * 1.04f, R * 1.04f, 0.0f, 0.0f, kTau, kWhite, alpha * 0.55f * form);
    c.Arc(cx, cy, R * 1.17f, R * 1.17f, 0.0f, kPi * 1.02f, kPi * 1.98f, kAmber, alpha * 0.55f * form);
    c.Arc(cx, cy, R * 1.30f, R * 1.30f, 0.0f, kPi * 1.12f, kPi * 1.88f, kEmber, alpha * 0.45f * form);
    const int reach = static_cast<int>(R) + 1;
    for (int j = -reach; j <= reach; ++j) {
        for (int i = -reach; i <= reach; ++i) {
            const int x = static_cast<int>(cx) + i;
            const int y = static_cast<int>(cy) + j;
            const float d = std::hypot(static_cast<float>(x) + 0.5f - cx, static_cast<float>(y) + 0.5f - cy);
            const float cover = Sat((R - d) + 0.5f) * alpha * Sat(form * 2.0f);
            if (cover > 0.0f) c.Shade(x, y, 1.0f - cover);
        }
    }
    const float blade = Sat((form - 0.55f) / 0.45f);
    if (blade > 0.0f) {
        const float half = 3.0f * blade;
        const int steps = static_cast<int>(half * 2.0f * R * 1.4f);
        for (int i = 0; i <= steps; ++i) {
            const float u = -half + 2.0f * half * static_cast<float>(i) / static_cast<float>(std::max(steps, 1));
            const float taper = 1.0f - std::pow(std::abs(u) / 3.05f, 2.0f);
            float x = 0.0f;
            float y = 0.0f;
            place(u, -0.02f, x, y);
            c.Point(x, y, kWhite, alpha * 0.70f * taper);
            if (R > 8.0f) {
                place(u, -0.02f - px, x, y);
                c.Point(x, y, kAmber, alpha * 0.45f * taper);
                place(u, -0.02f + px, x, y);
                c.Point(x, y, kAmber, alpha * 0.45f * taper);
            }
        }
    }
    for (const Speck& s : front) c.Point(s.x, s.y, s.tone, s.a);
    if (orbits <= 0.0f) return;
    static const float kTurn[3] = {0.35f, 1.40f, 2.45f};
    static const float kSpeed[3] = {2.3f, -2.9f, 2.0f};
    static const float kStart[3] = {0.4f, 3.6f, 5.3f};
    for (int k = 0; k < 3; ++k) {
        const float A = 2.25f * R;
        const float B = 0.82f * R;
        const float cs = std::cos(kTurn[k]);
        const float sn = std::sin(kTurn[k]);
        const float shown = Sat(orbits * 1.5f - static_cast<float>(k) * 0.25f);
        const int steps = static_cast<int>(A * 7.0f);
        for (int i = 0; i < static_cast<int>(static_cast<float>(steps) * shown); ++i) {
            const float e = kStart[k] + kTau * static_cast<float>(i) / static_cast<float>(steps);
            const float u = A * std::cos(e);
            const float v = B * std::sin(e);
            const float x = u * cs - v * sn;
            const float y = u * sn + v * cs;
            if (std::hypot(x, y) < R * 1.25f) continue;
            c.Point(cx + x, cy + y, kSteel, alpha * 0.42f);
        }
        for (int tail = 0; tail < 9; ++tail) {
            const float e = kStart[k] + kSpeed[k] * (time - static_cast<float>(tail) * 0.022f);
            const float u = A * std::cos(e);
            const float v = B * std::sin(e);
            const float x = u * cs - v * sn;
            const float y = u * sn + v * cs;
            if (std::hypot(x, y) < R * 1.05f) continue;
            const float fade = 1.0f - static_cast<float>(tail) / 9.0f;
            c.Point(cx + x, cy + y, tail < 2 ? kWhite : kAmber, alpha * orbits * (tail == 0 ? 2.4f : 1.4f * fade));
            if (tail == 0) c.Flare(cx + x, cy + y, std::max(2.5f, R * 0.30f), kAmber, alpha * orbits * 0.85f);
        }
    }
}

constexpr char kWord[] = "SOLAXIS";
constexpr float kGap = 0.20f;

struct Dot {
    float x;
    float y;
};

float Advance(char ch) {
    switch (ch) {
        case 'S': return 0.76f;
        case 'O': return 1.04f;
        case 'L': return 0.66f;
        case 'A': return 1.04f;
        case 'X': return 0.92f;
        default: return 0.25f;
    }
}

float WordWidth() {
    float width = -kGap;
    for (const char* ch = kWord; *ch; ++ch) width += Advance(*ch) + kGap;
    return width;
}

bool InPolygon(float x, float y, const Dot* poly, int count) {
    bool hit = false;
    for (int i = 0; i < count; ++i) {
        const Dot a = poly[i];
        const Dot b = poly[(i + 1) % count];
        if ((a.y > y) != (b.y > y) && x < a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y)) hit = !hit;
    }
    return hit;
}

const std::vector<Dot>& Ess() {
    static const std::vector<Dot> path = [] {
        std::vector<Dot> out;
        const auto arc = [&out](float cy, float from, float to, int first) {
            for (int i = first; i <= 14; ++i) {
                const float a = (from + (to - from) * static_cast<float>(i) / 14.0f) * kPi / 180.0f;
                out.push_back({0.38f + 0.27f * std::cos(a), cy - 0.19f * std::sin(a)});
            }
        };
        arc(0.30f, 18.0f, 270.0f, 0);
        arc(0.70f, 90.0f, -162.0f, 1);
        return out;
    }();
    return path;
}

bool InLetter(char ch, float x, float y) {
    if (ch == 'O') {
        const float d = std::hypot(x - 0.52f, y - 0.50f);
        return d >= 0.29f && d <= 0.52f;
    }
    if (ch == 'S') {
        const std::vector<Dot>& path = Ess();
        for (size_t i = 0; i + 1 < path.size(); ++i) {
            const float dx = path[i + 1].x - path[i].x;
            const float dy = path[i + 1].y - path[i].y;
            float t = ((x - path[i].x) * dx + (y - path[i].y) * dy) / (dx * dx + dy * dy);
            if ((t < 0.0f && i == 0) || (t > 1.0f && i + 2 == path.size())) continue;
            t = Sat(t);
            if (std::hypot(x - path[i].x - dx * t, y - path[i].y - dy * t) <= 0.11f) return true;
        }
        return false;
    }
    static const Dot kL[] = {{0.0f, 0.0f}, {0.23f, 0.0f}, {0.23f, 0.79f}, {0.66f, 0.79f}, {0.66f, 1.0f}, {0.0f, 1.0f}};
    static const Dot kI[] = {{0.0f, 0.0f}, {0.24f, 0.0f}, {0.24f, 1.0f}, {0.0f, 1.0f}};
    static const Dot kA[] = {{0.0f, 1.0f},  {0.38f, 0.0f},  {0.66f, 0.0f},  {1.04f, 1.0f},
                             {0.79f, 1.0f}, {0.72f, 0.81f}, {0.32f, 0.81f}, {0.25f, 1.0f}};
    static const Dot kHole[] = {{0.52f, 0.29f}, {0.64f, 0.63f}, {0.40f, 0.63f}};
    static const Dot kX1[] = {{0.0f, 0.0f}, {0.28f, 0.0f}, {0.92f, 1.0f}, {0.64f, 1.0f}};
    static const Dot kX2[] = {{0.64f, 0.0f}, {0.92f, 0.0f}, {0.28f, 1.0f}, {0.0f, 1.0f}};
    if (ch == 'L') return InPolygon(x, y, kL, 6);
    if (ch == 'I') return InPolygon(x, y, kI, 4);
    if (ch == 'A') return InPolygon(x, y, kA, 8) && !InPolygon(x, y, kHole, 3);
    return InPolygon(x, y, kX1, 4) || InPolygon(x, y, kX2, 4);
}

void Wordmark(Canvas& c, float left, float top, float cap, float reveal, float alpha) {
    if (reveal <= 0.0f || alpha <= 0.0f || cap < 5.0f) return;
    const float total = WordWidth() * cap;
    const float edge = left - 4.0f + (total + 12.0f) * reveal;
    float cursor = 0.0f;
    for (const char* ch = kWord; *ch; ++ch) {
        const float width = Advance(*ch);
        const int x0 = static_cast<int>(left + (cursor - 0.3f) * cap);
        const int x1 = static_cast<int>(left + (cursor + width + 0.3f) * cap) + 1;
        for (int y = static_cast<int>(top) - 3; y < static_cast<int>(top + cap) + 4; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (static_cast<float>(x) > edge) continue;
                const float lx = (static_cast<float>(x) + 0.5f - left) / cap - cursor;
                const float ly = (static_cast<float>(y) + 0.5f - top) / cap;
                int hits = 0;
                for (int i = 0; i < 3; ++i) {
                    for (int j = 0; j < 3; ++j) {
                        hits += InLetter(*ch, lx + (static_cast<float>(i) - 1.0f) / (3.0f * cap), ly + (static_cast<float>(j) - 1.0f) / (3.0f * cap)) ? 1 : 0;
                    }
                }
                const float fresh = Sat(1.0f - (edge - static_cast<float>(x)) / (cap * 1.2f)) * (1.0f - Sat((reveal - 0.9f) * 10.0f));
                if (hits) c.Add(x, y, Blend(Tone{0.84f, 0.84f, 0.85f}, kAmber, fresh), alpha * static_cast<float>(hits) / 9.0f);
                if (*ch != 'O') continue;
                const float ex = lx - 0.52f;
                const float ey = ly - 0.50f;
                const float along = ex * kAxisX + ey * kAxisY;
                const float across = std::abs(-ex * kAxisY + ey * kAxisX) * cap;
                if (std::abs(along) >= 0.95f) continue;
                const float taper = 1.0f - std::pow(along / 0.95f, 4.0f);
                c.Shade(x, y, 1.0f - Sat(0.17f * cap * taper - across + 0.5f));
                c.Add(x, y, kAmber, alpha * Sat(std::max(0.09f * cap * taper, 0.6f) - across + 0.5f));
                c.Add(x, y, kWhite, alpha * 0.7f * Sat(0.045f * cap * taper - across + 0.5f));
            }
        }
        cursor += width + kGap;
    }
    if (reveal < 0.98f) c.Box(edge, top - 3.0f, 1.0f, cap + 6.0f, kWhite, alpha * 0.8f);
}

void Say(Picture& out, int x, int y, const std::string& text, const Tone& tone, float alpha, float typed = 1.0f) {
    if (alpha <= 0.02f || typed <= 0.0f) return;
    const size_t n = static_cast<size_t>(std::ceil(static_cast<float>(text.size()) * Sat(typed)));
    out.labels.push_back({x, y, text.substr(0, n), tone, alpha});
}

int Span(const std::string& text) { return text.empty() ? 0 : static_cast<int>(text.size()) * 6 - 1; }

void FinaleFacility2(Canvas& c, Picture& out, int width, int height, float t, boot::Role role, const std::string& title) {
    const float in = Ease(t, 2.70f, 0.22f);
    if (in <= 0.0f) return;
    const float draw = Ease(t, 2.72f, 0.62f);
    const float progress = Sat((t - 2.75f) / 0.9f);
    const float done = Ease(t, 3.62f, 0.10f);
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const bool tall = height >= 76;
    const float top = tall ? 14.0f : 1.0f;
    const float bottom = tall ? h - 22.0f : h - 16.0f;
    const float span = bottom - top;
    const float cx = std::floor(w * 0.5f) + 0.5f;
    const float cy = std::floor((top + bottom) * 0.5f) + 0.5f;
    const float chamber = std::max(4.0f, std::min(span * 0.24f, w * 0.07f));
    const Tone violet{0.66f, 0.36f, 1.0f};
    const Tone cyan{0.22f, 0.82f, 1.0f};
    const float outer = 6.0f;
    const float inner = cx - chamber - 4.0f;
    const int rings = std::clamp(static_cast<int>((inner - outer) / 13.0f), 3, 6);
    const bool magnet = role == boot::Role::Magnet;

    for (int side = 0; side < 2; ++side) {
        const auto at = [&](float x) { return side == 0 ? x : 2.0f * cx - x; };
        const float reach = outer + (inner - outer) * draw;
        c.Line(at(outer), cy - 2.0f, at(reach), cy - 2.0f, kSteel, 0.45f * in);
        c.Line(at(outer), cy + 2.0f, at(reach), cy + 2.0f, kSteel, 0.45f * in);
        for (int i = 0; i < rings; ++i) {
            const float k = static_cast<float>(i) / static_cast<float>(rings);
            const float shown = Sat((draw - k * 0.6f) * 3.0f);
            if (shown <= 0.0f) continue;
            const float x = at(outer + 4.0f + (inner - outer - 6.0f) * static_cast<float>(i) / static_cast<float>(rings - 1));
            const float reachY = span * (0.50f - 0.24f * k) * shown;
            const float phase = std::fmod(t * 2.1f - k + 4.0f, 1.0f);
            const float wave = std::pow(1.0f - phase, 3.0f);
            const float lit = done > 0.0f ? 0.85f : 0.18f + wave * (magnet ? 1.5f : 0.95f);
            const float sign = side == 0 ? 1.0f : -1.0f;
            const float tip = x - sign * 3.0f;
            const float foot = x + sign * 3.0f;
            for (const float way : {-1.0f, 1.0f}) {
                const float y0 = cy + way * reachY;
                const float y1 = cy + way * 4.0f;
                c.Line(tip - sign * 1.5f, y0, foot - sign * 1.5f, y1, kSteel, 0.55f * shown);
                c.Line(tip, y0, foot, y1, violet, lit);
                c.Line(tip + sign, y0, foot + sign, y1, violet, lit * 0.7f);
                c.Point(tip, y0, kWhite, wave * 0.9f);
            }
            if (magnet) c.Arc(foot, cy, 3.0f, reachY * 0.8f, 0.0f, side == 0 ? -1.2f : kPi - 1.2f, side == 0 ? 1.2f : kPi + 1.2f, violet, wave);
        }
        const float block = span * 0.34f;
        const bool hot = role == boot::Role::Injector && std::fmod(t * 6.0f, 1.0f) < 0.6f;
        c.Box(at(outer) - 2.0f, cy - block * 0.5f, 4.0f, block, hot ? kAmber : kSteel, (hot ? 1.1f : 0.55f) * in);
        if (role == boot::Role::Injector) {
            const float g = 3.0f + 4.0f * (1.0f - draw);
            const float ex = at(outer);
            for (int i = 0; i < 4; ++i) {
                const float dx = i % 2 ? 1.0f : -1.0f;
                const float dy = i / 2 ? 1.0f : -1.0f;
                const float px = ex + dx * g;
                const float py = cy + dy * (block * 0.5f + g - 2.0f);
                c.Line(px, py, px - dx * 3.0f, py, kWhite, in);
                c.Line(px, py, px, py - dy * 3.0f, kWhite, in);
            }
        }
        c.Line(at(inner + 1.0f), cy - span * 0.17f, at(cx - chamber * 0.8f), cy - 2.0f, kWhite, 0.55f * draw);
        c.Line(at(inner + 1.0f), cy + span * 0.17f, at(cx - chamber * 0.8f), cy + 2.0f, kWhite, 0.55f * draw);
        for (int bunch = 0; bunch < 3; ++bunch) {
            const float k = std::fmod((t - 2.9f) * 1.9f + static_cast<float>(bunch) / 3.0f + 3.0f, 1.0f);
            if (t < 3.0f) break;
            for (int tail = 0; tail < 7; ++tail) {
                const float q = k * k - static_cast<float>(tail) * 0.028f;
                if (q < 0.0f) break;
                c.Point(at(outer + (cx - outer) * q), cy, tail == 0 ? kWhite : kAmber, (1.0f - static_cast<float>(tail) / 7.0f) * 1.3f);
            }
        }
    }

    c.Arc(cx, cy, chamber, chamber, 0.0f, 0.0f, kTau * draw, kSteel, 0.8f);
    const bool core = role == boot::Role::Core;
    for (int i = 0; i < (core ? 3 : 1); ++i) {
        const float rr = chamber * (1.35f + static_cast<float>(i) * 0.38f);
        const float turn = t * (i % 2 ? -2.6f : 2.0f) + static_cast<float>(i) * 2.0f;
        c.Arc(cx, cy, rr, rr, turn, 0.0f, 1.6f * draw, kAmber, core ? 0.9f : 0.45f);
        c.Arc(cx, cy, rr, rr, turn + kPi, 0.0f, 1.0f * draw, kSteel, 0.6f);
    }
    c.Flare(cx, cy, chamber * (0.9f + 0.2f * std::sin(t * 18.0f)), kAmber, progress);

    if (role == boot::Role::Power) {
        const float bus = bottom - 1.0f;
        c.Line(2.0f, bus, w - 3.0f, bus, kAmber, 0.5f * draw);
        for (int i = 0; i < 6; ++i) {
            const float x = outer + 4.0f + (w - 2.0f * outer - 8.0f) * static_cast<float>(i) / 5.0f;
            c.Line(x, bus, x, cy + 4.0f, kAmber, 0.25f * draw);
            const float k = std::fmod(t * 2.4f + static_cast<float>(i) * 0.37f, 1.0f);
            c.Point(x, bus - (bus - cy - 4.0f) * k, kWhite, 1.4f * draw);
            c.Point(2.0f + (w - 5.0f) * std::fmod(k + static_cast<float>(i) / 6.0f, 1.0f), bus, kWhite, 1.4f * draw);
        }
    }
    if (role == boot::Role::Cooling) {
        const float a = top + 1.0f;
        const float b = bottom - 1.0f;
        for (const float y : {a, b}) c.Line(3.0f, y, w - 4.0f, y, cyan, 0.3f * draw);
        c.Line(3.0f, a, 3.0f, b, cyan, 0.3f * draw);
        c.Line(w - 4.0f, a, w - 4.0f, b, cyan, 0.3f * draw);
        for (float x = 3.0f + std::fmod(t * 34.0f, 14.0f); x < w - 9.0f; x += 14.0f) {
            c.Line(x, a, x + 5.0f * draw, a, cyan, 1.0f);
            c.Line(w - x, b, w - x - 5.0f * draw, b, cyan, 1.0f);
        }
    }

    if (done > 0.0f) {
        const float burst = Sat((t - 3.62f) / 0.5f);
        const float fade = 1.0f - burst * 0.75f;
        for (int i = 0; i < 14; ++i) {
            const float a = kTau * Noise(i * 13 + 70);
            const float bend = (Noise(i * 13 + 71) - 0.5f) * 1.8f;
            const float len = chamber * (1.2f + 2.6f * Noise(i * 13 + 72)) * std::sqrt(burst);
            float px = cx;
            float py = cy;
            for (int j = 1; j <= 6; ++j) {
                const float k = static_cast<float>(j) / 6.0f;
                const float x = cx + std::cos(a + bend * k) * len * k;
                const float y = cy + std::sin(a + bend * k) * len * k;
                c.Line(px, py, x, y, i % 3 ? kAmber : kWhite, fade * (1.0f - 0.6f * k));
                px = x;
                py = y;
            }
        }
        c.Flare(cx, cy, chamber * 2.4f, kWhite, (1.0f - burst) * (1.0f - burst));
    }

    const std::string status = done > 0.0f ? "ONLINE" : "SYNC " + std::to_string(static_cast<int>(progress * 100.0f)) + "%";
    const Tone state = done > 0.0f ? kGreen : kAmber;
    const bool fits = Span(title) + Span(status) + 12 <= width;
    if (tall) {
        Say(out, 4, 3, "SOLAXIS", kWhite, in);
        if (width >= 130) Say(out, width - 4 - Span("FACILITY II"), 3, "FACILITY II", kSteel, in);
        const int y = height - 18;
        Say(out, fits ? 4 : (width - Span(title)) / 2, y, title, kWhite, in, Ease(t, 2.75f, 0.3f));
        if (fits) Say(out, width - 4 - Span(status), y, status, state, in);
    } else {
        const int y = height - 13;
        Say(out, fits ? 4 : (width - Span(title)) / 2, y, title, kWhite, in, Ease(t, 2.75f, 0.3f));
        if (fits) Say(out, width - 4 - Span(status), y, status, state, in);
    }
    const float bar = tall ? h - 6.0f : h - 3.0f;
    c.Box(4.0f, bar, w - 8.0f, 2.0f, kSteel, 0.18f * in);
    c.Box(4.0f, bar, (w - 8.0f) * progress, 2.0f, state, 0.9f);
}

void Compose(Canvas& c, Picture& out, int width, int height, float t, boot::Role role, const std::string& title) {
    c.Reset(width, height);
    out.labels.clear();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const bool tall = height >= 76;

    const float open = Ease(t, 0.12f, 0.22f);
    if (t < 0.45f) {
        const float len = w * Ease(t, 0.0f, 0.14f);
        const float thick = std::max(1.0f, h * open);
        const float fade = 1.0f - Ease(t, 0.22f, 0.22f);
        c.Box((w - len) * 0.5f, (h - thick) * 0.5f, len, thick, kSteel, (t < 0.14f ? 1.0f : 0.45f) * fade);
        if (t < 0.16f) c.Box((w - len) * 0.5f, h * 0.5f - 0.5f, len, 1.0f, kWhite, 1.0f);
    }

    const float leave = 1.0f - Ease(t, 2.60f, 0.25f);
    const float side = Ease(t, 1.45f, 0.45f);
    const float word = WordWidth();
    const float R0 = tall ? std::min(h * 0.21f, w * 0.13f) : h * 0.22f;
    float R = R0;
    float ex = w * 0.5f;
    float ey = h * 0.5f;
    float cap = 0.0f;
    float wx = 0.0f;
    float wy = 0.0f;
    if (tall) {
        cap = std::min((w - 24.0f) / word, h * 0.15f);
        R = Mix(R0, R0 * 0.82f, side);
        ey = Mix(h * 0.5f, h * 0.34f, side);
        wx = (w - word * cap) * 0.5f;
        wy = h * 0.68f;
    } else {
        R = Mix(R0, R0 * 0.85f, side);
        const float dock = std::max(w * 0.17f, R0 * 0.85f * 2.3f + 1.0f);
        const float left = dock + R0 * 0.85f * 2.3f + 4.0f;
        ex = Mix(w * 0.5f, dock, side);
        cap = std::min((w - left - 4.0f) / word, h * 0.34f);
        wx = left + (w - left - word * cap) * 0.5f;
        wy = h * 0.5f - cap * 0.5f - 1.0f;
    }

    const float form = Ease(t, 0.28f, 1.05f);
    if (t > 0.25f && leave > 0.0f) {
        Singularity(c, ex, ey, R, t, form, Ease(t, 0.95f, 0.75f), leave);
        const float burst = t - 1.22f;
        if (burst > 0.0f && burst < 0.55f) {
            const float k = burst / 0.55f;
            const float ring = R * (1.0f + 4.5f * std::sqrt(k));
            c.Arc(ex, ey, ring, ring, 0.0f, 0.0f, kTau, kWhite, (1.0f - k) * 0.7f);
            c.Box(0.0f, ey - 0.5f, w, 1.0f, kAmber, (1.0f - k) * (1.0f - k) * 0.9f);
            c.Flare(ex, ey, R * 1.3f, kWhite, (1.0f - k) * (1.0f - k) * 0.55f);
        }
    }

    Wordmark(c, wx, wy, cap, Ease(t, 1.62f, 0.62f), leave);
    if (tall && leave > 0.0f) {
        const std::string tag = "SINGULARITY ENGINEERING";
        if (Span(tag) <= width - 4) {
            Say(out, (width - Span(tag)) / 2, static_cast<int>(wy + cap) + 5, tag, kSteel, leave, Ease(t, 2.0f, 0.4f));
        }
    }

    if (t > 2.68f) FinaleFacility2(c, out, width, height, t, role, title);

    const float cut = t - 2.66f;
    if (cut > 0.0f && cut < 0.16f) {
        for (int i = 0; i < 9; ++i) {
            const int frame = static_cast<int>(t * 30.0f);
            const float y = Noise(frame * 17 + i) * h;
            const float bw = w * (0.2f + 0.8f * Noise(frame * 29 + i));
            c.Box((w - bw) * Noise(frame * 41 + i), y, bw, 1.0f + 2.0f * Noise(frame + i * 5), i % 2 ? kAmber : kSteel, 0.6f);
        }
    }

    c.Bloom(0.9f);
    c.Emit(out.runs);
}

}

#pragma optimize("", on)

constexpr float kRate = 15.0f;

struct Job {
    std::string key;
    int width;
    int height;
    int tick;
    anomaly::boot::Role role;
    std::string title;
};

std::unordered_map<std::string, solaxis::Picture> g_baked;
std::vector<Job> g_jobs;

Job MakeJob(int width, int height, int tick, anomaly::boot::Role role, const std::string& title) {
    const bool shared = static_cast<float>(tick) / kRate < anomaly::boot::kShortStart;
    std::string key = std::to_string(width) + "x" + std::to_string(height) + ":" + std::to_string(tick);
    if (!shared) key += ":" + title;
    return Job{key, width, height, tick, role, title};
}

const solaxis::Picture& Baked(const Job& job) {
    static solaxis::Canvas canvas;
    const auto found = g_baked.find(job.key);
    if (found != g_baked.end()) return found->second;
    solaxis::Picture& made = g_baked[job.key];
    solaxis::Compose(canvas, made, job.width, job.height, static_cast<float>(job.tick) / kRate, job.role, job.title);
    made.runs.shrink_to_fit();
    return made;
}

}

namespace anomaly::boot {

void Queue(int width, int height, Role role, const std::string& title) {
    for (int tick = static_cast<int>(kSeconds * kRate); tick >= 0; --tick) g_jobs.push_back(MakeJob(width, height, tick, role, title));
}

void Bake(float milliseconds) {
    const auto start = std::chrono::steady_clock::now();
    while (!g_jobs.empty()) {
        Baked(g_jobs.back());
        g_jobs.pop_back();
        if (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() >= milliseconds) return;
    }
}

void Forget() {
    g_jobs.clear();
    g_baked.clear();
}

void Draw(UiDrawList& ui, int width, int height, float time, Role role, const std::string& title) {
    const int tick = static_cast<int>(std::clamp(time, 0.0f, kSeconds) * kRate);
    const solaxis::Picture& picture = Baked(MakeJob(width, height, tick, role, title));
    for (const solaxis::Run& run : picture.runs) {
        ui.AddRect(UiRect{static_cast<float>(run.x), static_cast<float>(run.y), static_cast<float>(run.n), static_cast<float>(run.h)},
                   UiColor{run.r / 255.0f, run.g / 255.0f, run.b / 255.0f, 1.0f});
    }
    for (const solaxis::Label& label : picture.labels) {
        ui.AddText(static_cast<float>(label.x), static_cast<float>(label.y), label.text,
                   UiColor{label.tone.r, label.tone.g, label.tone.b, label.alpha}, 1);
    }
}

}

namespace {

constexpr float kPixelsPerMeter = 250.0f;
constexpr float kBootSeconds = boot::kSeconds;
constexpr float kSettleSeconds = 1.2f;
constexpr float kLookDelay = 0.9f;
constexpr float kShot = 1.7f;
constexpr float kPullBack = 0.08f;
const wchar_t* const kScreenMaterial = L"Assets/Materials/Screen.strmat";
const char* const kShots[] = {"Monitor3", "Pantalla_Iny2", "Monitor_Refri2"};

struct Fixed {
    const char* name;
    int width;
    int height;
};

constexpr Fixed kFixed[] = {{"Monitor3", 180, 50}, {"Pantalla_Imanes", 180, 80}};

struct Pane {
    GameObject* node = nullptr;
    ScreenId id = kNoScreen;
    int submesh = -1;
    int width = 0;
    int height = 0;
    float delay = 0.0f;
    bool claimed = false;
    bool shown = false;
    boot::Role role = boot::Role::Core;
    std::string title;
    dx::XMFLOAT3 center{};
    float reach = 0.0f;
};

enum class State { Off, Boot, Signal };

std::vector<Pane> g_panes;
State g_state = State::Off;
float g_clock = 0.0f;
float g_time = 0.0f;
bool g_cinematicDone = false;
int g_cinematic = 0;
int g_shot = -1;
std::vector<std::string> g_shots;
float g_cinematicClock = 0.0f;
std::string g_origin;

void Identify(const std::string& name, boot::Role& role, std::string& title) {
    const auto has = [&name](const char* part) { return name.find(part) != std::string::npos; };
    if (has("Refri") || has("Bomba")) {
        role = boot::Role::Cooling;
        title = "COOLING LOOP";
    } else if (has("Iny")) {
        role = boot::Role::Injector;
        title = has("Axial") ? "AXIAL INJECTOR" : "INJECTOR " + name.substr(name.find("Iny") + 3);
    } else if (has("Iman")) {
        role = boot::Role::Magnet;
        title = "MAGNET ARRAY";
    } else if (has("Potencia")) {
        role = boot::Role::Power;
        title = "POWER BUS";
    } else if (has("Colision")) {
        role = boot::Role::Core;
        title = "COLLISION CORE";
    } else {
        role = boot::Role::Core;
        title = "MASTER CONTROL";
    }
}

std::uint32_t Hash(std::uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return v;
}

int Frame15() { return static_cast<int>(g_clock * 15.0f); }

float BootEnd() {
    float end = 0.0f;
    for (const Pane& p : g_panes) end = std::max(end, p.delay);
    return end + kBootSeconds + kSettleSeconds;
}

float DelayFor(const std::string& name, int (&count)[4]) {
    int group = 3;
    if (name.rfind("Monitor_Refri", 0) == 0 || name.rfind("Pantalla_Bomba", 0) == 0) {
        group = 2;
    } else if (name.rfind("Monitor", 0) == 0) {
        group = 0;
    } else if (name.rfind("Pantalla_Iny", 0) == 0) {
        group = 1;
    }
    static const float kBase[4] = {0.0f, 0.4f, 1.1f, 0.5f};
    static const float kStep[4] = {0.1f, 0.1f, 0.1f, 0.1f};
    return kLookDelay + kBase[group] + kStep[group] * static_cast<float>(count[group]++);
}
bool Seen(const Pane& p) {
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    if (!camera || !camera->camera || p.reach <= 0.0f) return true;
    const dx::XMMATRIX world = ComputeWorldMatrix(*camera);
    const dx::XMVECTOR forward = dx::XMVector3Normalize(world.r[2]);
    const dx::XMVECTOR to = dx::XMVectorSubtract(dx::XMLoadFloat3(&p.center), world.r[3]);
    const float distance = dx::XMVectorGetX(dx::XMVector3Length(to));
    if (distance <= p.reach) return true;
    const float corner = std::atan(std::tan(dx::XMConvertToRadians(camera->camera->fovYDegrees) * 0.5f) * 2.05f);
    const float limit = corner + std::asin(std::min(p.reach / distance, 1.0f)) + 0.05f;
    return dx::XMVectorGetX(dx::XMVector3Dot(to, forward)) / distance >= std::cos(std::min(limit, 3.14f));
}

void PaintBoot(UiDrawList& ui, const Pane& p, float local) {
    boot::Draw(ui, p.width, p.height, local, p.role, p.title);
}

void PaintNoSignal(UiDrawList& ui, const Pane& p, float local) {
    const int w = p.width;
    const int h = p.height;
    const std::uint32_t frame = static_cast<std::uint32_t>(Frame15());
    const int cell = 6;
    for (int cy = 0; cy < h; cy += cell) {
        for (int cx = 0; cx < w; cx += cell) {
            const std::uint32_t r = Hash(static_cast<std::uint32_t>(cx * 73856093) ^ static_cast<std::uint32_t>(cy * 19349663) ^
                                         (frame * 83492791u) ^ static_cast<std::uint32_t>(p.width * 31));
            if ((r & 7u) > 2u) continue;
            const float v = 0.10f + 0.16f * static_cast<float>((r >> 8) & 15u) / 15.0f;
            ui.AddRect(UiRect{static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cell), static_cast<float>(cell)},
                       UiColor{v, v * 1.05f, v * 1.15f, 1.0f});
        }
    }
    const int scale = h >= 44 && w >= 120 ? 2 : 1;
    const std::string text = "NO SIGNAL";
    const int tw = MeasureTextWidth(text, scale);
    const float bx = std::floor((static_cast<float>(w) - static_cast<float>(tw)) * 0.5f);
    const float by = std::floor(static_cast<float>(h) * 0.5f - (scale == 2 ? 10.0f : 6.0f));
    const float bh = scale == 2 ? 24.0f : 13.0f;
    ui.AddRect(UiRect{bx - 5.0f, by - 3.0f, static_cast<float>(tw) + 10.0f, bh}, UiColor{0.0f, 0.0f, 0.0f, 0.88f});
    const bool blink = std::fmod(local, 1.2f) < 0.85f;
    ui.AddText(bx, by, text, blink ? UiColor{0.92f, 0.94f, 0.98f, 1.0f} : UiColor{0.5f, 0.55f, 0.62f, 1.0f}, scale);
    if (scale == 2) {
        const std::string sub = "WAITING FOR SOURCE";
        const int sw = MeasureTextWidth(sub, 1);
        ui.AddText(std::floor((static_cast<float>(w) - static_cast<float>(sw)) * 0.5f), by + 16.0f, sub,
                   UiColor{0.62f, 0.7f, 0.78f, 1.0f}, 1);
    }
}

void Black(const Pane& p) {
    Screens::Frame(p.id).AddRect(UiRect{0.0f, 0.0f, static_cast<float>(p.width), static_cast<float>(p.height)},
                                 UiColor{0.0f, 0.0f, 0.0f, 1.0f});
}

bool RegisterShot(const char* boxName, std::string& viewName) {
    GameObject* box = focusnav::FindBox(boxName);
    const GameObject* camera = FindActiveCamera(SceneService::Roots());
    if (!box || !camera || !camera->camera) return false;
    const dx::XMMATRIX m = ComputeWorldMatrix(*box);
    const float w = dx::XMVectorGetX(dx::XMVector3Length(m.r[0]));
    const float h = dx::XMVectorGetX(dx::XMVector3Length(m.r[1]));
    const float d = dx::XMVectorGetX(dx::XMVector3Length(m.r[2]));
    const dx::XMVECTOR look = dx::XMVector3Normalize(m.r[2]);
    float lx = dx::XMVectorGetX(look);
    float lz = dx::XMVectorGetZ(look);
    const float flat = std::sqrt(lx * lx + lz * lz);
    if (flat < 1e-4f || w < 1e-4f || h < 1e-4f) return false;
    lx /= flat;
    lz /= flat;
    const float tanV = std::tan(dx::XMConvertToRadians(camera->camera->fovYDegrees) * 0.5f);
    const float tanH = tanV * 1.6f;
    const float dist = std::max(w * 0.5f * 1.1f / tanH, h * 0.5f * 1.1f / tanV) + d * 0.5f;
    dx::XMFLOAT3 center{};
    dx::XMStoreFloat3(&center, dx::XMVector3TransformCoord(dx::XMVectorZero(), m));
    const dx::XMFLOAT3 eye{center.x - lx * dist, center.y, center.z - lz * dist};
    viewName = std::string("Cine_") + boxName;
    Views::Register(viewName, eye, center, std::string());
    return true;
}

void BeginCinematic() {
    if (g_cinematicDone || g_cinematic != 0 || !Views::Ready()) return;
    g_shots.clear();
    for (const char* box : kShots) {
        std::string view;
        if (RegisterShot(box, view)) g_shots.push_back(view);
    }
    if (g_shots.empty()) {
        g_cinematicDone = true;
        return;
    }
    g_origin = Views::Current();
    g_cinematic = 1;
    g_cinematicClock = 0.0f;
    g_shot = -1;
}

void UpdateCinematic(float dt) {
    if (g_cinematic == 0) return;

    if (fase4::Running() || finales::Running())
    {
        g_cinematic = 0;
        g_cinematicDone = true;
        return;
    }

    g_cinematicClock += dt;
    if (g_cinematic == 1) {
        if (g_cinematicClock < kLookDelay) return;
        Views::SetCinematic(true);
        g_cinematic = 2;
        g_cinematicClock = 0.0f;
        g_shot = -1;
    }
    const int shot = static_cast<int>(g_cinematicClock / kShot);
    if (shot >= static_cast<int>(g_shots.size())) {
        Views::SetCinematic(false);
        if (!g_origin.empty() && Views::Has(g_origin)) Views::GoTo(g_origin);
        g_cinematic = 0;
        g_cinematicDone = true;
        return;
    }
    if (shot != g_shot) {
        g_shot = shot;
        Views::GoTo(g_shots[static_cast<size_t>(shot)]);
        Views::Dolly({0.0f, 0.0f, -kPullBack}, kShot, true);
    }
}

}

namespace anomaly::pantallas {

void Init() {
    Shutdown();
    g_state = State::Off;
    g_clock = 0.0f;
    g_time = 0.0f;
    g_cinematicDone = false;
    g_cinematic = 0;
    g_shot = -1;
    g_origin.clear();
    GameObject* root = FindByPath(SceneService::MutableRoots(), "Pantallas");
    if (!root) return;
    int count[4] = {0, 0, 0, 0};
    for (const auto& child : root->children) {
        if (!child || child->meshPath.empty()) continue;
        Pane pane;
        pane.node = child.get();
        pane.submesh = ScreenQuadSubmesh(*child);
        if (pane.submesh < 0) continue;
        Identify(child->name, pane.role, pane.title);
        SurfacePlane glass;
        if (SubmeshPlaneWorld(*child, pane.submesh, glass)) {
            pane.center = glass.center;
            pane.reach = std::max(glass.width, glass.height) * 0.6f;
        }
        for (const Fixed& f : kFixed) {
            if (child->name == f.name) {
                pane.width = f.width;
                pane.height = f.height;
            }
        }
        if (pane.width == 0) {
            SurfacePlane plane;
            if (!SubmeshPlaneWorld(*child, pane.submesh, plane)) continue;
            pane.width = std::clamp(static_cast<int>(std::lround(plane.width * kPixelsPerMeter)), 24, 256);
            pane.height = std::clamp(static_cast<int>(std::lround(plane.height * kPixelsPerMeter)), 16, 256);
        }
        pane.delay = DelayFor(child->name, count);
        if (static_cast<size_t>(pane.submesh) < child->submeshMaterials.size()) {
            child->submeshMaterials[static_cast<size_t>(pane.submesh)].materialPath = kScreenMaterial;
        }
        pane.id = Screens::Create(std::string("P_") + child->name, pane.width, pane.height);
        if (pane.id == kNoScreen) continue;
        Screens::SetClearColor(pane.id, UiColor::Rgb(0.0f, 0.0f, 0.0f));
        g_panes.push_back(pane);
    }
    for (const Pane& p : g_panes) boot::Queue(p.width, p.height, p.role, p.title);
    Log::Info(L"[pantallas] " + std::to_wstring(g_panes.size()) + L" pantallas listas");
}

void Shutdown() {
    if (g_cinematic == 2) Views::SetCinematic(false);
    g_cinematic = 0;
    g_shots.clear();
    for (const Pane& p : g_panes) {
        if (p.node && p.shown) Screens::Hide(p.node);
    }
    g_panes.clear();
    boot::Forget();
}

UiDrawList* Claim(const char* name) {
    if (g_state != State::Signal) return nullptr;
    for (Pane& p : g_panes) {
        if (p.node && p.node->name == name) {
            p.claimed = true;
            return &Screens::Frame(p.id);
        }
    }
    return nullptr;
}
bool Size(const char* name, int& width, int& height) {
    for (const Pane& p : g_panes) {
        if (p.node && p.node->name == name) {
            width = p.width;
            height = p.height;
            return true;
        }
    }
    return false;
}

bool Busy() { return g_cinematic != 0; }

void Update(float dt, bool mains) {
    if (g_panes.empty()) return;
    const float step = GameFlow::Paused() ? 0.0f : dt;
    for (Pane& p : g_panes) {
        if (!p.shown) {
            Screens::Show(p.id, p.node, p.submesh);
            p.shown = true;
        }
    }
    g_clock += step;

    if (!mains) {
        boot::Bake(2.0f);
        if (g_cinematic == 2) Views::SetCinematic(false);
        g_cinematic = 0;
        g_state = State::Off;
        g_time = 0.0f;
        for (Pane& p : g_panes) {
            p.claimed = false;
            Black(p);
        }
        return;
    }

    if (g_state == State::Off) {
        g_state = State::Boot;
        g_time = 0.0f;
        BeginCinematic();
    }
    g_time += step;
    if (g_state == State::Boot && g_time >= BootEnd()) g_state = State::Signal;
    if (step > 0.0f) UpdateCinematic(step * CinematicSkip::Rate());

    for (Pane& p : g_panes) {
        if (p.claimed) {
            p.claimed = false;
            continue;
        }
        const float local = g_time - p.delay;
        if (local < 0.0f) {
            Black(p);
            continue;
        }
        UiDrawList& ui = Screens::Frame(p.id);
        Black(p);
        if (local < kBootSeconds + kSettleSeconds * 0.4f) {
            if (Seen(p)) PaintBoot(ui, p, local);
        } else {
            PaintNoSignal(ui, p, local);
        }
    }
}

}
