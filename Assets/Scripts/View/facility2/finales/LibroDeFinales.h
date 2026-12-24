#pragma once

#include <array>
#include <string>
#include <string_view>

namespace anomaly
{

struct FinalInfo
{
    const char* id;
    const char* title;
    const char* hint;
    const char* music;
};

class LibroDeFinales
{
public:
    static constexpr int kCount = 12;

    static LibroDeFinales& Get();
    static const std::array<FinalInfo, kCount>& All();
    static const FinalInfo* Find(std::string_view id);

    bool Unlock(std::string_view id);
    bool IsUnlocked(std::string_view id) const;
    int Count() const;
    void Reset();

private:
    void Load();
    void Save() const;

    std::array<bool, kCount> m_seen{};
    bool m_loaded = false;
};

}