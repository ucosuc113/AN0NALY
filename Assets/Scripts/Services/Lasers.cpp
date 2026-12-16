#include "Lasers.h"

#include <algorithm>

namespace anomaly {

namespace {

std::vector<Laser*>& LateralList() {
    static std::vector<Laser*> list;
    return list;
}

std::vector<Laser*>& DiagonalList() {
    static std::vector<Laser*> list;
    return list;
}

// La lista de los siete. Se mantiene al registrar y no se arma al preguntar:
// las cinematicas la piden varias veces por compas, y devolver una referencia a
// algo que se acaba de construir es la forma corta de devolver un puntero a
// nada.
std::vector<Laser*>& AllList() {
    static std::vector<Laser*> list;
    return list;
}

// Laterales y despues diagonales, que es el orden en que las dos cinematicas
// los recorren.
void RebuildAll() {
    std::vector<Laser*>& all = AllList();
    all.clear();
    all.insert(all.end(), LateralList().begin(), LateralList().end());
    all.insert(all.end(), DiagonalList().begin(), DiagonalList().end());
}

} // namespace

const char* LaserStageName(LaserStage stage) {
    switch (stage) {
        case LaserStage::Hidden: return "hidden";
        case LaserStage::Rising: return "rising";
        case LaserStage::Ready: return "ready";
        case LaserStage::Online: return "online";
    }
    return "?";
}

void Lasers::Register(Laser* laser, LaserKind kind) {
    if (!laser) return;
    std::vector<Laser*>& list = kind == LaserKind::Diagonal ? DiagonalList() : LateralList();
    if (std::find(list.begin(), list.end(), laser) == list.end()) list.push_back(laser);
    RebuildAll();
}

void Lasers::Unregister(Laser* laser) {
    for (std::vector<Laser*>* list : {&LateralList(), &DiagonalList()}) {
        list->erase(std::remove(list->begin(), list->end(), laser), list->end());
    }
    RebuildAll();
}

const std::vector<Laser*>& Lasers::Lateral() { return LateralList(); }
const std::vector<Laser*>& Lasers::Diagonal() { return DiagonalList(); }
const std::vector<Laser*>& Lasers::All() { return AllList(); }
int Lasers::Count() { return static_cast<int>(LateralList().size() + DiagonalList().size()); }

void Lasers::AllHidden() {
    for (Laser* laser : AllList()) laser->HideRetracted();
}

void Lasers::SetOverloadAll(float value) {
    for (Laser* laser : AllList()) laser->SetOverload(value);
}

} // namespace anomaly
