#include "ControlPanel.h"

#include "../Data/PanelTuning.h"

#include <algorithm>

namespace anomaly {

namespace {

// Los nombres van en el MISMO orden que el enum. El static_assert de abajo no
// lo puede comprobar (son cadenas), asi que el indice se toma del enum y la
// tabla se declara con su tamano: agregar una palanca sin agregar su nombre no
// compila.
constexpr const char* kLeverNames[kLeverCount] = {"lateral", "diagonal", "fans", "shield"};

} // namespace

const char* LeverName(Lever lever) {
    const int index = static_cast<int>(lever);
    if (index < 0 || index >= kLeverCount) return "?";
    return kLeverNames[index];
}

bool LeverFromName(std::string_view name, Lever& out) {
    for (int i = 0; i < kLeverCount; ++i) {
        if (name == kLeverNames[i]) {
            out = static_cast<Lever>(i);
            return true;
        }
    }
    return false;
}

const char* ButtonStateName(ButtonState state) {
    switch (state) {
        case ButtonState::Locked: return "locked";
        case ButtonState::Ready: return "ready";
        case ButtonState::Running: return "running";
        case ButtonState::Done: return "done";
    }
    return "?";
}

void ControlPanel::Reset() {
    m_phase = 0;
    m_running = 0;
    m_readyUpto = 1;
    m_waitingCover = 0;
    m_unlocked = false;
    m_placeholderLeft = 0.0f;
    m_handled.clear();
    m_levels.fill(tuning::kLevelMin);
}

void ControlPanel::Tick(float deltaSeconds) {
    if (m_placeholderLeft <= 0.0f) return;
    m_placeholderLeft -= deltaSeconds;
    if (m_placeholderLeft > 0.0f) return;
    m_placeholderLeft = 0.0f;
    CompletePhase(m_running);
}

ButtonState ControlPanel::StateOf(int index) const {
    if (index <= m_phase) return ButtonState::Done;
    if (index == m_running) return ButtonState::Running;
    // `m_waitingCover == 0` ademas de `m_running == 0`: entre que una fase
    // termina y su tapa termina de deslizarse, el boton siguiente ya esta
    // destapandose y no se puede apretar todavia. En Godot eso salia gratis
    // porque `ready_upto` se subia DESPUES del await; aqui hay que decirlo.
    if (index == m_phase + 1 && index <= m_readyUpto && m_running == 0 && m_waitingCover == 0) {
        return ButtonState::Ready;
    }
    return ButtonState::Locked;
}

bool ControlPanel::PressPhase(int index) {
    if (StateOf(index) != ButtonState::Ready) return false;
    m_running = index;
    phaseStarted.Emit(index);

    // El placeholder se arma DESPUES de emitir: si la secuencia de esa fase se
    // registra al oir `phaseStarted` (que es como se engancha una cinematica),
    // tiene que llegar a tiempo de que no se le ponga un temporizador encima.
    const bool handled = std::find(m_handled.begin(), m_handled.end(), index) != m_handled.end();
    if (!handled && tuning::kPlaceholderPhaseSeconds > 0.0f) {
        m_placeholderLeft = tuning::kPlaceholderPhaseSeconds;
    }
    return true;
}

void ControlPanel::CompletePhase(int index) {
    if (m_running != index) return;
    m_running = 0;
    m_placeholderLeft = 0.0f;
    m_phase = index;
    phaseCompleted.Emit(index);

    // La tapa. Si nadie la anima -el dominio corriendo solo, en una prueba- se
    // sigue de largo, que es lo que hacia Godot con `cover == null`.
    if (coverOpening.Empty()) {
        AdvanceAfterCover(index);
        return;
    }
    m_waitingCover = index;
    coverOpening.Emit(index);
}

void ControlPanel::CoverOpened(int index) {
    if (m_waitingCover != index) return;
    m_waitingCover = 0;
    AdvanceAfterCover(index);
}

void ControlPanel::AdvanceAfterCover(int index) {
    if (index < tuning::kPhases) {
        m_readyUpto = index + 1;
        phaseReady.Emit(index + 1);
        return;
    }
    m_unlocked = true;
    leversUnlocked.Emit();
}

void ControlPanel::RegisterPhase(int index) {
    if (std::find(m_handled.begin(), m_handled.end(), index) == m_handled.end()) {
        m_handled.push_back(index);
    }
}

int ControlPanel::Level(Lever lever) const {
    const int index = static_cast<int>(lever);
    if (index < 0 || index >= kLeverCount) return tuning::kLevelMin;
    return m_levels[static_cast<size_t>(index)];
}

void ControlPanel::SetLevel(Lever lever, int level) {
    const int index = static_cast<int>(lever);
    if (LeversLocked() || index < 0 || index >= kLeverCount) return;
    level = std::clamp(level, tuning::kLevelMin, tuning::kLevelMax);
    if (m_levels[static_cast<size_t>(index)] == level) return;
    m_levels[static_cast<size_t>(index)] = level;
    levelChanged.Emit(lever, level);
}

} // namespace anomaly
