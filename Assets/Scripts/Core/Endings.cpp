#include "Endings.h"

#include <sstream>

namespace anomaly {

const std::array<EndingInfo, Endings::kCount>& Endings::All() {
    static const std::array<EndingInfo, kCount> all = {{
        {"freeze", "CRYOGENIC COLLAPSE", "COLD IS ALSO A WEAPON"},
        {"meltdown", "EVENT HORIZON BREACH", "LET IT BURN"},
        {"detonation", "CORE DETONATION", "THERE IS A SECOND CONSOLE"},
        {"failed_freeze", "FLASH FREEZE FAILURE", "TOO LATE FOR THE RESERVES"},
        {"shutdown", "EMERGENCY SHUTDOWN", "PULL THE PLUG IN TIME"},
        {"averted", "CATASTROPHE AVERTED", "COOL IT BEFORE IT ENDS"},
    }};
    return all;
}

const EndingInfo* Endings::Find(std::string_view id) {
    for (const EndingInfo& e : All()) {
        if (id == e.id) return &e;
    }
    return nullptr;
}

namespace {
int IndexOf(std::string_view id) {
    const auto& all = Endings::All();
    for (int i = 0; i < Endings::kCount; ++i) {
        if (id == all[static_cast<size_t>(i)].id) return i;
    }
    return -1;
}
} // namespace

bool Endings::IsUnlocked(std::string_view id) const {
    const int i = IndexOf(id);
    return i >= 0 && m_unlocked[static_cast<size_t>(i)];
}

int Endings::Count() const {
    int n = 0;
    for (bool b : m_unlocked) n += b ? 1 : 0;
    return n;
}

bool Endings::Unlock(std::string_view id) {
    const int i = IndexOf(id);
    if (i < 0 || m_unlocked[static_cast<size_t>(i)]) return false;
    m_unlocked[static_cast<size_t>(i)] = true;
    unlocked.Emit(std::string(id));
    return true;
}

void Endings::Reset() { m_unlocked.fill(false); }

std::string Endings::Serialize() const {
    std::string out = "[endings]\n";
    const auto& all = All();
    for (int i = 0; i < kCount; ++i) {
        out += all[static_cast<size_t>(i)].id;
        out += m_unlocked[static_cast<size_t>(i)] ? "=true\n" : "=false\n";
    }
    return out;
}

void Endings::Deserialize(const std::string& text) {
    Reset();
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        const int i = IndexOf(key);
        if (i >= 0) m_unlocked[static_cast<size_t>(i)] = value == "true" || value == "1";
    }
}

} // namespace anomaly
