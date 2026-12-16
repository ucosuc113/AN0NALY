#include "MeshPoints.h"

#include "Engine/Rendering/MeshCache.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/UI/Screens.h"

#include <algorithm>
#include <array>
#include <vector>

using namespace strace;

namespace anomaly {

namespace {

const MeshData* MeshOf(const GameObject& node) {
    MeshCache* meshes = SceneService::Meshes();
    if (!meshes || node.meshPath.empty()) return nullptr;
    return meshes->Resolve(SceneService::ProjectRoot(), node.meshPath).mesh;
}

DirectX::XMFLOAT3 ToWorld(const DirectX::XMMATRIX& world, const DirectX::XMFLOAT3& local) {
    DirectX::XMFLOAT3 out{};
    DirectX::XMStoreFloat3(&out, DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&local), world));
    return out;
}

// La caja de los vertices que una submalla referencia, en espacio de malla.
bool SubmeshBounds(const MeshData& mesh, const SubMesh& submesh, DirectX::XMFLOAT3& lo,
                   DirectX::XMFLOAT3& hi) {
    bool first = true;
    for (uint32_t i = 0; i < submesh.indexCount; ++i) {
        const size_t at = static_cast<size_t>(submesh.firstIndex) + i;
        if (at >= mesh.indices.size()) break;
        const uint32_t index = mesh.indices[at];
        if (index >= mesh.vertices.size()) continue;
        const DirectX::XMFLOAT3& p = mesh.vertices[index].position;
        if (first) {
            lo = hi = p;
            first = false;
            continue;
        }
        lo.x = std::min(lo.x, p.x);
        lo.y = std::min(lo.y, p.y);
        lo.z = std::min(lo.z, p.z);
        hi.x = std::max(hi.x, p.x);
        hi.y = std::max(hi.y, p.y);
        hi.z = std::max(hi.z, p.z);
    }
    return !first;
}

DirectX::XMFLOAT3 Center(const DirectX::XMFLOAT3& lo, const DirectX::XMFLOAT3& hi) {
    return {(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
}

bool IsLevelName(std::string_view name) {
    return name.size() == 1 && name[0] >= '1' && name[0] <= '5';
}

// La caja de la malla de un nodo, en el mundo. `any` se queda en true en
// cuanto algun nodo del recorrido aporto geometria.
void AccumulateBounds(const GameObject& node, DirectX::XMFLOAT3& lo, DirectX::XMFLOAT3& hi, bool& any) {
    if (const MeshData* mesh = MeshOf(node)) {
        const DirectX::XMMATRIX world = ComputeWorldMatrix(node);
        // Las ocho esquinas, no solo min y max: con el nodo rotado, transformar
        // dos puntos opuestos no da la caja del mundo sino dos puntos sueltos
        // de ella, y el centro saldria corrido.
        const std::array<DirectX::XMFLOAT3, 8> corners = {
            DirectX::XMFLOAT3{mesh->boundsMin.x, mesh->boundsMin.y, mesh->boundsMin.z},
            DirectX::XMFLOAT3{mesh->boundsMax.x, mesh->boundsMin.y, mesh->boundsMin.z},
            DirectX::XMFLOAT3{mesh->boundsMin.x, mesh->boundsMax.y, mesh->boundsMin.z},
            DirectX::XMFLOAT3{mesh->boundsMax.x, mesh->boundsMax.y, mesh->boundsMin.z},
            DirectX::XMFLOAT3{mesh->boundsMin.x, mesh->boundsMin.y, mesh->boundsMax.z},
            DirectX::XMFLOAT3{mesh->boundsMax.x, mesh->boundsMin.y, mesh->boundsMax.z},
            DirectX::XMFLOAT3{mesh->boundsMin.x, mesh->boundsMax.y, mesh->boundsMax.z},
            DirectX::XMFLOAT3{mesh->boundsMax.x, mesh->boundsMax.y, mesh->boundsMax.z}};
        for (const DirectX::XMFLOAT3& corner : corners) {
            const DirectX::XMFLOAT3 p = ToWorld(world, corner);
            if (!any) {
                lo = hi = p;
                any = true;
                continue;
            }
            lo.x = std::min(lo.x, p.x);
            lo.y = std::min(lo.y, p.y);
            lo.z = std::min(lo.z, p.z);
            hi.x = std::max(hi.x, p.x);
            hi.y = std::max(hi.y, p.y);
            hi.z = std::max(hi.z, p.z);
        }
    }
}

} // namespace

bool SubmeshCenterWorld(const GameObject& node, std::string_view materialName, DirectX::XMFLOAT3& out) {
    const MeshData* mesh = MeshOf(node);
    if (!mesh) return false;
    for (const SubMesh& submesh : mesh->submeshes) {
        if (submesh.materialName != materialName) continue;
        DirectX::XMFLOAT3 lo{}, hi{};
        if (!SubmeshBounds(*mesh, submesh, lo, hi)) return false;
        out = ToWorld(ComputeWorldMatrix(node), Center(lo, hi));
        return true;
    }
    return false;
}

bool SubmeshBoundsLocal(const GameObject& node, std::string_view materialName, DirectX::XMFLOAT3& lo,
                        DirectX::XMFLOAT3& hi) {
    const MeshData* mesh = MeshOf(node);
    if (!mesh) return false;
    for (const SubMesh& submesh : mesh->submeshes) {
        if (submesh.materialName == materialName) return SubmeshBounds(*mesh, submesh, lo, hi);
    }
    return false;
}

bool IconQuadCenterWorld(const GameObject& node, DirectX::XMFLOAT3& out) {
    const MeshData* mesh = MeshOf(node);
    if (!mesh) return false;
    for (const SubMesh& submesh : mesh->submeshes) {
        // Dos triangulos y un nombre que no es un numero de nivel: eso es el
        // simbolo. Si algun dia una placa trae dos quads mas, esto agarra el
        // primero - y entonces lo que hay que hacer es darle un nombre de
        // material de verdad al del simbolo, no adivinar mejor aqui.
        if (submesh.indexCount != 6) continue;
        if (IsLevelName(submesh.materialName)) continue;
        DirectX::XMFLOAT3 lo{}, hi{};
        if (!SubmeshBounds(*mesh, submesh, lo, hi)) continue;
        out = ToWorld(ComputeWorldMatrix(node), Center(lo, hi));
        return true;
    }
    return false;
}

int ScreenQuadSubmesh(const GameObject& node) {
    const MeshData* mesh = MeshOf(node);
    if (!mesh) return -1;

    // Por nombre, que es como lo hace el original.
    for (size_t i = 0; i < mesh->submeshes.size(); ++i) {
        if (mesh->submeshes[i].materialName == "Material.022") return static_cast<int>(i);
    }

    // Por forma, si esa malla no lo trae.
    int found = -1;
    for (size_t i = 0; i < mesh->submeshes.size(); ++i) {
        if (mesh->submeshes[i].indexCount != 6) continue;
        if (found >= 0) return -1; // mas de un quad: no hay forma de elegir
        found = static_cast<int>(i);
    }
    return found;
}

bool MeshCenterWorld(const GameObject& node, DirectX::XMFLOAT3& out) {
    DirectX::XMFLOAT3 lo{}, hi{};
    bool any = false;
    AccumulateBounds(node, lo, hi, any);
    if (!any) return false;
    out = Center(lo, hi);
    return true;
}

bool SubtreeCenterWorld(const GameObject& node, DirectX::XMFLOAT3& out) {
    DirectX::XMFLOAT3 lo{}, hi{};
    bool any = false;

    // Iterativo y no recursivo por costumbre de este proyecto; el arbol de un
    // boton son dos nodos, pero el de la sala de emergencia son veinte.
    std::vector<const GameObject*> pending{&node};
    while (!pending.empty()) {
        const GameObject* current = pending.back();
        pending.pop_back();
        AccumulateBounds(*current, lo, hi, any);
        for (const auto& child : current->children) {
            if (child) pending.push_back(child.get());
        }
    }
    if (!any) return false;
    out = Center(lo, hi);
    return true;
}

bool SubtreeBoundsWorld(const GameObject& node, DirectX::XMFLOAT3& lo, DirectX::XMFLOAT3& hi) {
    bool any = false;
    std::vector<const GameObject*> pending{&node};
    while (!pending.empty()) {
        const GameObject* current = pending.back();
        pending.pop_back();
        AccumulateBounds(*current, lo, hi, any);
        for (const auto& child : current->children) {
            if (child) pending.push_back(child.get());
        }
    }
    return any;
}

int SubmeshNamed(const GameObject& node, std::string_view materialName) {
    const MeshData* mesh = MeshOf(node);
    if (!mesh) return -1;
    for (size_t i = 0; i < mesh->submeshes.size(); ++i) {
        if (mesh->submeshes[i].materialName == materialName) return static_cast<int>(i);
    }
    return -1;
}

bool SubmeshPlaneWorld(const GameObject& node, int submesh, SurfacePlane& out) {
    const MeshData* mesh = MeshOf(node);
    if (!mesh || submesh < 0 || submesh >= static_cast<int>(mesh->submeshes.size())) return false;
    const SubMesh& sub = mesh->submeshes[static_cast<size_t>(submesh)];
    if (sub.indexCount < 3) return false;

    const DirectX::XMMATRIX world = ComputeWorldMatrix(node);
    auto vertex = [&](uint32_t i) -> DirectX::XMVECTOR {
        const uint32_t index = mesh->indices[sub.firstIndex + i];
        return DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh->vertices[index].position), world);
    };
    const DirectX::XMVECTOR p0 = vertex(0), p1 = vertex(1), p2 = vertex(2);
    const DirectX::XMVECTOR n =
        DirectX::XMVector3Normalize(DirectX::XMVector3Cross(DirectX::XMVectorSubtract(p1, p0),
                                                            DirectX::XMVectorSubtract(p2, p0)));
    const DirectX::XMVECTOR worldUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    const DirectX::XMVECTOR up = DirectX::XMVector3Normalize(DirectX::XMVectorSubtract(
        worldUp, DirectX::XMVectorScale(n, DirectX::XMVectorGetX(DirectX::XMVector3Dot(worldUp, n)))));
    // `normal x up`, el orden de este motor zurdo (ver el comentario de
    // `MeasureUvMap` en Engine/src/UI/Screens.cpp).
    const DirectX::XMVECTOR right = DirectX::XMVector3Cross(n, up);

    float minX = 0.0f, maxX = 0.0f, minY = 0.0f, maxY = 0.0f;
    DirectX::XMVECTOR sum = DirectX::XMVectorZero();
    for (uint32_t i = 0; i < sub.indexCount; ++i) {
        const DirectX::XMVECTOR p = vertex(i);
        sum = DirectX::XMVectorAdd(sum, p);
        const float x = DirectX::XMVectorGetX(DirectX::XMVector3Dot(p, right));
        const float y = DirectX::XMVectorGetX(DirectX::XMVector3Dot(p, up));
        if (i == 0) {
            minX = maxX = x;
            minY = maxY = y;
            continue;
        }
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
    }
    // El centro de la CAJA en el plano, no el promedio de los vertices: una
    // pantalla de dieciseis triangulos tiene vertices repetidos de mas en algun
    // borde, y el promedio se corre hacia ese lado.
    const DirectX::XMVECTOR mean = DirectX::XMVectorScale(sum, 1.0f / static_cast<float>(sub.indexCount));
    const float depth = DirectX::XMVectorGetX(DirectX::XMVector3Dot(mean, n));
    const DirectX::XMVECTOR center = DirectX::XMVectorAdd(
        DirectX::XMVectorAdd(DirectX::XMVectorScale(right, (minX + maxX) * 0.5f),
                             DirectX::XMVectorScale(up, (minY + maxY) * 0.5f)),
        DirectX::XMVectorScale(n, depth));

    DirectX::XMStoreFloat3(&out.center, center);
    DirectX::XMStoreFloat3(&out.normal, n);
    DirectX::XMStoreFloat3(&out.up, up);
    out.width = maxX - minX;
    out.height = maxY - minY;
    return out.width > 1e-5f && out.height > 1e-5f;
}

bool WorldToScreen(const DirectX::XMMATRIX& viewProj, const DirectX::XMFLOAT3& point, float viewportWidth,
                   float viewportHeight, DirectX::XMFLOAT2& out) {
    if (viewportWidth <= 0.0f || viewportHeight <= 0.0f) return false;

    const DirectX::XMVECTOR clip =
        DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&point), viewProj);
    const float w = DirectX::XMVectorGetW(clip);
    // Detras de la camara (o justo en el plano): la division por w daria un
    // punto espejado al otro lado de la pantalla, que es mucho peor que no
    // dibujar nada - una etiqueta apareceria flotando donde no hay nada.
    if (w <= 0.0001f) return false;

    const float ndcX = DirectX::XMVectorGetX(clip) / w;
    const float ndcY = DirectX::XMVectorGetY(clip) / w;

    // De NDC (-1..1, con la Y hacia arriba) a pixeles (0..w, con la Y hacia
    // abajo). El redondeo se deja a quien dibuje: aqui un medio pixel todavia
    // significa algo, y en la UI no.
    out.x = (ndcX * 0.5f + 0.5f) * viewportWidth;
    out.y = (0.5f - ndcY * 0.5f) * viewportHeight;
    return true;
}

bool ScreenTexelAt(const GameObject& node, const DirectX::XMFLOAT2& meshUv, int screenWidth,
                   int screenHeight, int& outX, int& outY) {
    if (screenWidth <= 0 || screenHeight <= 0) return false;

    const ScreenBinding binding = Screens::Bindings().For(node);
    if (binding.texture == TextureHandle::None) return false;

    // st = A * uv + b, con A = (m.x m.y / m.z m.w). Es la misma cuenta que
    // `StraceScreenUv` hace en el shader; si una de las dos cambia, la otra
    // tiene que cambiar con ella.
    const float s = binding.uvMatrix.x * meshUv.x + binding.uvMatrix.y * meshUv.y + binding.uvOffset.x;
    const float t = binding.uvMatrix.z * meshUv.x + binding.uvMatrix.w * meshUv.y + binding.uvOffset.y;

    // Fuera del cristal. Pasa de verdad: el rayo puede pegar en la carcasa de
    // la misma malla, y ahi la uv del modelo esta fuera del parche de la
    // pantalla. Devolver un texel recortado al borde seria peor que decir que
    // no: el boton de la esquina respondria a clics en el marco.
    if (s < 0.0f || s >= 1.0f || t < 0.0f || t >= 1.0f) return false;

    outX = static_cast<int>(s * static_cast<float>(screenWidth));
    outY = static_cast<int>(t * static_cast<float>(screenHeight));
    // El redondeo hacia abajo de un valor justo por debajo de 1 todavia puede
    // dar el ancho entero en coma flotante; se recorta por si acaso, porque un
    // texel fuera de rango es un desbordamiento en quien lo use de indice.
    if (outX >= screenWidth) outX = screenWidth - 1;
    if (outY >= screenHeight) outY = screenHeight - 1;
    return true;
}

} // namespace anomaly
