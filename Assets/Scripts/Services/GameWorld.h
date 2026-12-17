#pragma once
#include "../Core/ControlPanel.h"
#include "../Core/CoolantGrid.h"
#include "../Core/CrisisWatch.h"
#include "../Core/EmergencyConsole.h"
#include "../Core/Endings.h"
#include "../Core/ReactorSim.h"

#include "Engine/Scene/Raycast.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace anomaly {
class Interactable {
public:
    virtual ~Interactable() = default;
    virtual bool InteractEnabled() const { return true; }

    virtual void OnPointerEnter() {}
    virtual void OnPointerExit() {}
    virtual void OnPointerOver(const strace::RaycastHit& hit) { (void)hit; }
    virtual void OnClicked(const strace::RaycastHit& hit) { (void)hit; }
    virtual bool OnDragStart(const strace::RaycastHit& hit) {
        (void)hit;
        return false;
    }
    virtual void OnDrag(const strace::Ray& ray) { (void)ray; }
    virtual void OnDragEnd() {}
    virtual void OnWheel(int direction) { (void)direction; }
};

class GameWorld {
public:
    static ControlPanel& Panel();
    static ReactorSim& Sim();
    static CoolantGrid& Routing();
    static CrisisWatch& Crisis();
    static EmergencyConsole& Emergency();
    static Endings& EndingsLedger();
    static bool UnlockEnding(const std::string& id);
    static void SetEndingsSandbox(bool sandbox);
    static void ResetEndings();
    static EmergencyInputs EmergencyNow();
    static void Reset();
    static void Register(const strace::GameObject* node, Interactable* target);
    static void Unregister(const strace::GameObject* node);
    static Interactable* Find(const strace::GameObject* node);
    static int RegisteredCount();
    static const std::vector<std::string>& InteractableScripts();

private:
    GameWorld() = delete;
};

}
