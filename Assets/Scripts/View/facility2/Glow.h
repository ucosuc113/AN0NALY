#pragma once

#include "../../Services/MeshPoints.h"

#include "Engine/Rendering/Material.h"
#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneService.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <string>
#include <vector>

namespace anomaly::glow {

struct Entry {
    int group;
    strace::GameObject* node;
    size_t sub;
    std::wstring path;
    bool restored;
    float height = 0.0f;
    std::wstring off;
};

inline std::vector<Entry>& All() {
    static std::vector<Entry> list;
    return list;
}

inline const wchar_t* Off() { return L"Assets/Materials/mapa2/apagado.strmat"; }

inline const wchar_t* HexMaterial() { return L"Assets/Materials/mapa2/panel_luz_hex.strmat"; }

inline float& HexLow() {
    static float v = 1e9f;
    return v;
}

inline float& HexHigh() {
    static float v = -1e9f;
    return v;
}

inline void NoteHexBounds(float low, float high) {
    HexLow() = std::min(HexLow(), low);
    HexHigh() = std::max(HexHigh(), high);
}

inline void SetHexProgress(float progress) {
    strace::MaterialCache* materials = strace::SceneService::Materials();
    strace::Material* material = materials ? materials->GetMutable(HexMaterial()) : nullptr;
    if (!material) return;
    const float low = HexLow() < HexHigh() ? HexLow() : -35.0f;
    const float high = HexLow() < HexHigh() ? HexHigh() : 35.0f;
    material->userParams[0] = {progress, low, high, 0.3f};
}

inline void Clear() {
    All().clear();
    HexLow() = 1e9f;
    HexHigh() = -1e9f;
}

inline void Remember(int group, strace::GameObject* node, size_t sub, const std::wstring& path,
                     const std::wstring& off = std::wstring()) {
    float height = 0.0f;
    DirectX::XMFLOAT3 lo{}, hi{};
    if (SubtreeBoundsWorld(*node, lo, hi)) {
        const float x = 0.5f * (lo.x + hi.x);
        height = 0.5f * (lo.y + hi.y) + 0.01f * std::fabs(x);
    }
    All().push_back(Entry{group, node, sub, path, false, height, off});
}
inline void Restore(int group, float from, float to) {
    std::vector<size_t> rows;
    for (size_t i = 0; i < All().size(); ++i) {
        if (All()[i].group == group) rows.push_back(i);
    }
    if (rows.empty()) return;
    std::stable_sort(rows.begin(), rows.end(), [](size_t a, size_t b) { return All()[a].height < All()[b].height; });
    const float total = static_cast<float>(rows.size());
    for (size_t rank = 0; rank < rows.size(); ++rank) {
        Entry& e = All()[rows[rank]];
        const float f = (static_cast<float>(rank) + 0.5f) / total;
        if (f < from || f >= to || e.restored) continue;
        if (e.node && e.sub < e.node->submeshMaterials.size()) e.node->submeshMaterials[e.sub].materialPath = e.path;
        e.restored = true;
    }
}

inline void Dim(int group) {
    for (Entry& e : All()) {
        if (e.group != group || !e.restored) continue;
        if (e.node && e.sub < e.node->submeshMaterials.size()) {
            e.node->submeshMaterials[e.sub].materialPath = e.off.empty() ? std::wstring(Off()) : e.off;
        }
        e.restored = false;
    }
}

}
