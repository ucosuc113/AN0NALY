#include "CoolantGrid.h"

#include <cstdlib>

namespace anomaly {

void CoolantGrid::Reset() {
    for (int c = 0; c < kCols; ++c) {
        m_selected[c] = 1;
        for (int r = 0; r < kRows; ++r) m_burned[c][r] = false;
    }
    m_active = false;
    // Sin emitir: Reset es "empezar de cero", no un cambio que alguien tenga
    // que oir. Con todo sano y el canal del medio en cada banco, hay camino.
    m_flow = PathOk();
}

void CoolantGrid::Start() {
    Reset();
    m_active = true;
    UpdateFlow();
}

void CoolantGrid::Stop() {
    m_active = false;
    UpdateFlow();
}

bool CoolantGrid::IsBurned(int col, int row) const {
    if (col < 0 || col >= kCols || row < 0 || row >= kRows) return false;
    return m_burned[col][row];
}

int CoolantGrid::Selected(int col) const {
    if (col < 0 || col >= kCols) return -1;
    return m_selected[col];
}

bool CoolantGrid::Select(int col, int row) {
    if (col < 0 || col >= kCols || row < 0 || row >= kRows) return false;
    if (m_burned[col][row] || m_selected[col] == row) return false;
    m_selected[col] = row;
    selected.Emit(Cell{col, row});
    UpdateFlow();
    return true;
}

unsigned int CoolantGrid::NextRandom() {
    // El mismo LCG que `CrisisWatch`. Los bits altos, que en un LCG son los que
    // tienen periodo largo.
    m_seed = m_seed * 1664525u + 1013904223u;
    return m_seed >> 8;
}

CoolantGrid::Cell CoolantGrid::BurnOne(bool force) {
    std::array<Cell, kCols * kRows> free{};
    int count = 0;
    for (int c = 0; c < kCols; ++c) {
        for (int r = 0; r < kRows; ++r) {
            if (!m_burned[c][r]) free[count++] = Cell{c, r};
        }
    }
    if (count == 0) return {};

    // Fisher-Yates, que es lo que hace `shuffle()` en el original. No alcanza
    // con elegir uno al azar e intentar: si ese no sirve hay que probar los
    // demas, y en un orden que tambien sea al azar o el tablero se quemaria
    // siempre por la misma esquina.
    for (int i = count - 1; i > 0; --i) {
        const int j = static_cast<int>(NextRandom() % static_cast<unsigned int>(i + 1));
        const Cell tmp = free[i];
        free[i] = free[j];
        free[j] = tmp;
    }

    for (int i = 0; i < count; ++i) {
        const Cell cell = free[i];
        m_burned[cell.col][cell.row] = true;
        if (force || Solvable()) {
            if (m_selected[cell.col] == cell.row) {
                for (int r = 0; r < kRows; ++r) {
                    if (!m_burned[cell.col][r]) {
                        m_selected[cell.col] = r;
                        break;
                    }
                }
                // Si no quedo ninguno sano, la eleccion se queda en el quemado
                // y el flujo se corta: es la verdad del tablero.
            }
            burned.Emit(cell);
            UpdateFlow();
            return cell;
        }
        // Este dejaba el circuito sin salida: se deshace y se prueba el siguiente.
        m_burned[cell.col][cell.row] = false;
    }
    return {};
}

int CoolantGrid::BurnedCount() const {
    int n = 0;
    for (int c = 0; c < kCols; ++c) {
        for (int r = 0; r < kRows; ++r) n += m_burned[c][r] ? 1 : 0;
    }
    return n;
}

void CoolantGrid::UpdateFlow() {
    const bool ok = PathOk();
    if (ok == m_flow) return;
    m_flow = ok;
    flowChanged.Emit(ok);
}

bool CoolantGrid::PathOk() const {
    for (int c = 0; c < kCols; ++c) {
        if (m_burned[c][m_selected[c]]) return false;
        if (c > 0 && std::abs(m_selected[c] - m_selected[c - 1]) > 1) return false;
    }
    return true;
}

// Programacion dinamica banco a banco: `reach[r]` = se puede llegar al canal r
// de este banco por canales sanos. Es la del original tal cual; con 5x3 un
// recorrido exhaustivo tambien cabria, pero esto es igual de corto y no crece.
bool CoolantGrid::Solvable() const {
    std::array<bool, kRows> reach{};
    for (int r = 0; r < kRows; ++r) reach[r] = !m_burned[0][r];
    for (int c = 1; c < kCols; ++c) {
        std::array<bool, kRows> next{};
        for (int r = 0; r < kRows; ++r) {
            if (m_burned[c][r]) continue;
            for (int p = r - 1; p <= r + 1; ++p) {
                if (p >= 0 && p < kRows && reach[p]) {
                    next[r] = true;
                    break;
                }
            }
        }
        reach = next;
    }
    for (int r = 0; r < kRows; ++r) {
        if (reach[r]) return true;
    }
    return false;
}

} // namespace anomaly
