#include "../../Services/GameWorld.h"
#include "../../Services/Views.h"
#include "Mapa2.h"

#include "Engine/Scene/GameObject.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"

using namespace strace;
using namespace anomaly;

class MapaBoton : public IScript, public Interactable {
public:
    void OnStart() override { GameWorld::Register(gameObject, this); }

    void OnDestroy() override { GameWorld::Unregister(gameObject); }

    bool InteractEnabled() const override {
        return mapa2::CanOpen() && mapa2::IsPlace(Views::Current());
    }

    void OnClicked(const RaycastHit&) override { mapa2::Show(); }
};

STRACE_REGISTER_SCRIPT(MapaBoton)