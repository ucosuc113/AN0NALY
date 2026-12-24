#include "Techos.h"

#include "PiezasDeEscena.h"
#include "Polvo.h"

#include "../../../Services/SfxFile.h"
#include "../../../Services/Views.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/IO/FileSystem.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

using namespace strace;
using namespace DirectX;

namespace anomaly::techos
{

namespace
{

constexpr float kFloor = -0.775f;
constexpr float kNoFloor = -1000.0f;
constexpr float kDegrees = 57.2957795f;
constexpr float kQuatScale = 1.0f / 32767.0f;
constexpr float kCrackLead = 0.10f;

struct Header
{
    char mark[4];
    uint32_t pieces;
    uint32_t frames;
    uint32_t hits;
    float rate;
};

struct Hit
{
    float time;
    XMFLOAT3 at;
    float force;
};

struct Turn
{
    int16_t x;
    int16_t y;
    int16_t z;
    int16_t w;
};

struct Bay
{
    GameObject* whole = nullptr;
    GameObject* broken = nullptr;
    XMFLOAT3 center{};
    float opensAt = 1000.0f;
};

struct Room
{
    std::string name;
    GameObject* node = nullptr;
    std::vector<Bay> bays;
    std::vector<GameObject*> pieces;
    GameObject* gravel = nullptr;
    std::vector<XMFLOAT3> places;
    std::vector<Turn> turns;
    std::vector<Hit> hits;
    uint32_t frames = 0;
    float rate = 30.0f;
    float time = -1.0f;
    size_t nextHit = 0;
    bool done = false;
    VoiceId voice{};

    float Length() const
    {
        return static_cast<float>(frames - 1) / rate;
    }
};

struct Table
{
    XMFLOAT3 center{};
    XMFLOAT3 half{};
};

std::vector<Room> g_rooms;
std::vector<Table> g_tables;

std::string TrackOf(const std::string& room, const std::string& ending)
{
    return "Finales/derrumbe_" + room + "_" + ending;
}

Room* Find(const std::string& name)
{
    for (Room& room : g_rooms)
    {
        if (room.name == name)
        {
            return &room;
        }
    }

    return nullptr;
}

void ShowOnly(const Room* shown)
{
    for (Room& room : g_rooms)
    {
        room.node->active = &room == shown;
    }
}

template <typename T>
bool Take(const std::string& bytes, size_t& at, std::vector<T>& out, size_t count)
{
    const size_t size = count * sizeof(T);

    if (at + size > bytes.size())
    {
        return false;
    }

    out.resize(count);
    std::memcpy(out.data(), bytes.data() + at, size);
    at += size;
    return true;
}

bool Load(Room& room)
{
    std::wstring path = SceneService::ProjectRoot();

    if (!path.empty() && path.back() != L'/' && path.back() != L'\\')
    {
        path += L'/';
    }

    path += L"Assets/Animaciones/derrumbe_" + std::wstring(room.name.begin(), room.name.end()) + L".bin";
    std::string bytes;
    Header header{};

    if (!FileSystem::ReadAll(path, bytes) || bytes.size() < sizeof(Header))
    {
        return false;
    }

    std::memcpy(&header, bytes.data(), sizeof(Header));

    if (std::memcmp(header.mark, "DERR", 4) != 0 || header.pieces != room.pieces.size() || header.frames < 2)
    {
        return false;
    }

    const size_t total = static_cast<size_t>(header.pieces) * header.frames;
    size_t at = sizeof(Header);
    room.frames = header.frames;
    room.rate = header.rate;
    return Take(bytes, at, room.places, total) && Take(bytes, at, room.turns, total) && Take(bytes, at, room.hits, header.hits);
}

float FirstMove(const Room& room, size_t piece)
{
    const XMFLOAT3& rest = room.places[piece];

    for (uint32_t frame = 1; frame < room.frames; ++frame)
    {
        const XMFLOAT3& now = room.places[frame * room.pieces.size() + piece];

        if (std::abs(now.y - rest.y) > 0.0008f)
        {
            return static_cast<float>(frame) / room.rate;
        }
    }

    return 1000.0f;
}

void AddRoom(GameObject& node)
{
    Room room;
    room.name = node.name;
    room.node = &node;
    room.gravel = escena::Child(&node, "Grava");
    std::vector<size_t> owner;

    for (const auto& child : node.children)
    {
        Bay bay;
        bay.whole = escena::Child(child.get(), "Entero");
        bay.broken = escena::Child(child.get(), "Roto");

        if (!bay.whole || !bay.broken)
        {
            continue;
        }

        for (const auto& piece : bay.broken->children)
        {
            if (piece->name != "Hueco")
            {
                room.pieces.push_back(piece.get());
                owner.push_back(room.bays.size());
                bay.center = {piece->transform.position[0], piece->transform.position[1], piece->transform.position[2]};
            }
        }

        room.bays.push_back(bay);
    }

    if (room.gravel)
    {
        for (const auto& stone : room.gravel->children)
        {
            room.pieces.push_back(stone.get());
        }
    }

    if (!Load(room))
    {
        return;
    }

    for (size_t piece = 0; piece < owner.size(); ++piece)
    {
        Bay& bay = room.bays[owner[piece]];
        bay.opensAt = std::min(bay.opensAt, FirstMove(room, piece) - kCrackLead);
    }

    sfxfile::Load(TrackOf(room.name, "domino").c_str());
    sfxfile::Load(TrackOf(room.name, "aire").c_str());
    g_rooms.push_back(std::move(room));
}

XMFLOAT3 ToDegrees(const std::array<float, 4>& q)
{
    const float x = q[0];
    const float y = q[1];
    const float z = q[2];
    const float w = q[3];
    const float up = std::clamp(2.0f * (x * w - y * z), -1.0f, 1.0f);
    const float pitch = std::asin(up);
    const float yaw = std::atan2(2.0f * (x * z + y * w), 1.0f - 2.0f * (x * x + y * y));
    const float roll = std::atan2(2.0f * (x * y + z * w), 1.0f - 2.0f * (x * x + z * z));
    return {pitch * kDegrees, yaw * kDegrees, roll * kDegrees};
}

void Place(Room& room, float time)
{
    const float frame = std::clamp(time * room.rate, 0.0f, static_cast<float>(room.frames - 1));
    const uint32_t first = std::min(static_cast<uint32_t>(frame), room.frames - 2);
    const float part = frame - static_cast<float>(first);
    const size_t count = room.pieces.size();

    for (size_t i = 0; i < count; ++i)
    {
        const XMFLOAT3& a = room.places[first * count + i];
        const XMFLOAT3& b = room.places[(first + 1) * count + i];
        const Turn& from = room.turns[first * count + i];
        const Turn& to = room.turns[(first + 1) * count + i];
        std::array<float, 4> q =
        {
            (from.x + (to.x - from.x) * part) * kQuatScale,
            (from.y + (to.y - from.y) * part) * kQuatScale,
            (from.z + (to.z - from.z) * part) * kQuatScale,
            (from.w + (to.w - from.w) * part) * kQuatScale
        };
        const float length = std::max(0.0001f, std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]));

        for (float& value : q)
        {
            value /= length;
        }

        const XMFLOAT3 turn = ToDegrees(q);
        float* position = room.pieces[i]->transform.position;
        float* rotation = room.pieces[i]->transform.rotation;
        position[0] = a.x + (b.x - a.x) * part;
        position[1] = a.y + (b.y - a.y) * part;
        position[2] = a.z + (b.z - a.z) * part;
        rotation[0] = turn.x;
        rotation[1] = turn.y;
        rotation[2] = turn.z;
    }
}

void Open(Room& room, float time, bool dust)
{
    for (Bay& bay : room.bays)
    {
        if (bay.broken->active || time < bay.opensAt)
        {
            continue;
        }

        bay.whole->active = false;
        bay.broken->active = true;

        if (dust)
        {
            polvo::Puff({bay.center.x, bay.center.y - 0.05f, bay.center.z}, 0.9f, 0.40f, 1.8f);
        }
    }

    if (room.gravel)
    {
        room.gravel->active = true;
    }
}

void Strike(const Hit& hit)
{
    if (hit.force > 9.0f)
    {
        const float heavy = std::min(1.0f, hit.force / 60.0f);
        polvo::Puff({hit.at.x, hit.at.y + 0.05f, hit.at.z}, 0.45f + 0.75f * heavy, 0.42f + 0.45f * heavy, 2.4f + 2.8f * heavy);
    }

    const GameObject* camera = FindActiveCamera(SceneService::Roots());

    if (!camera || hit.force < 22.0f)
    {
        return;
    }

    const float x = hit.at.x - camera->transform.position[0];
    const float z = hit.at.z - camera->transform.position[2];
    const float near = 1.0f / (1.0f + 0.35f * (x * x + z * z));
    const float amount = std::min(0.030f, 0.0011f * hit.force * near);

    if (amount > 0.004f)
    {
        Views::Shake(amount, 0.28f);
    }
}

}

void Arm()
{
    if (!g_rooms.empty())
    {
        return;
    }

    GameObject* root = FindByPath(SceneService::MutableRoots(), "Techos");

    if (!root)
    {
        return;
    }

    for (const auto& node : root->children)
    {
        if (node->name != "Apoyos")
        {
            AddRoom(*node);
            continue;
        }

        for (const auto& child : node->children)
        {
            const float* position = child->transform.position;
            const float* scale = child->transform.scale;
            Table table;
            table.center = {position[0], position[1], position[2]};
            table.half = {scale[0] * 0.5f, scale[1] * 0.5f, scale[2] * 0.5f};
            g_tables.push_back(table);
        }
    }

    Log::Info(L"[finales] derrumbes listos: " + std::to_wstring(g_rooms.size()));
}

void Forget()
{
    g_rooms.clear();
    g_tables.clear();
}

void Update(float deltaSeconds)
{
    for (Room& room : g_rooms)
    {
        if (room.time < 0.0f || room.done)
        {
            continue;
        }

        room.time += deltaSeconds;
        Open(room, room.time, true);
        Place(room, room.time);

        while (room.nextHit < room.hits.size() && room.hits[room.nextHit].time <= room.time)
        {
            Strike(room.hits[room.nextHit]);
            ++room.nextHit;
        }

        room.done = room.time >= room.Length();
    }
}

void Collapse(const std::string& name, const std::string& ending)
{
    Room* room = Find(name);

    if (room && room->time < 0.0f)
    {
        room->time = 0.0f;
        room->voice = sfxfile::Start(TrackOf(name, ending).c_str(), -2.0f);
    }
}

void Rest(const std::string& name)
{
    Room* room = Find(name);

    if (!room)
    {
        return;
    }

    room->time = room->Length();
    room->nextHit = room->hits.size();
    room->done = true;
    ShowOnly(room);
    Open(*room, room->time, false);
    Place(*room, room->time);
}

void Focus(const std::string& name)
{
    ShowOnly(Find(name));
}

void Hide()
{
    ShowOnly(nullptr);
}

void Hush()
{
    for (Room& room : g_rooms)
    {
        sfxfile::Stop(room.voice, 0.4f);
        room.voice = {};
    }
}

float Ground(float x, float y, float z)
{
    if (z > -2.0f && x < 40.0f)
    {
        return kNoFloor;
    }

    float ground = kFloor;

    for (const Table& table : g_tables)
    {
        const float top = table.center.y + table.half.y;
        const bool over = std::abs(x - table.center.x) < table.half.x && std::abs(z - table.center.z) < table.half.z;

        if (over && y >= top)
        {
            ground = std::max(ground, top);
        }
    }

    return ground;
}

}
