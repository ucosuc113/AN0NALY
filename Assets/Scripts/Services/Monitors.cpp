#include "Monitors.h"

#include <unordered_map>

using namespace strace;

namespace anomaly {

namespace {

std::unordered_map<const GameObject*, Powerable*>& Registry() {
    static std::unordered_map<const GameObject*, Powerable*> registry;
    return registry;
}

} // namespace

void Monitors::Register(const GameObject* node, Powerable* screen) {
    if (!node || !screen) return;
    Registry()[node] = screen;
}

void Monitors::Unregister(const GameObject* node) {
    if (!node) return;
    Registry().erase(node);
}

Powerable* Monitors::Find(const GameObject* node) {
    if (!node) return nullptr;
    const auto it = Registry().find(node);
    return it == Registry().end() ? nullptr : it->second;
}

int Monitors::Count() { return static_cast<int>(Registry().size()); }

void Monitors::GlitchAll(float amount) {
    for (auto& [node, screen] : Registry()) {
        (void)node;
        if (screen) screen->Glitch(amount);
    }
}

std::vector<Powerable*> Monitors::All() {
    std::vector<Powerable*> out;
    for (auto& [node, screen] : Registry()) {
        (void)node;
        if (screen) out.push_back(screen);
    }
    return out;
}

void Monitors::AllOff() {
    // Sobre el registro tal cual: cada pantalla se borra sola en su OnDestroy,
    // asi que aqui solo hay pantallas vivas.
    for (auto& [node, screen] : Registry()) {
        (void)node;
        if (screen) screen->PowerOff();
    }
}

} // namespace anomaly
