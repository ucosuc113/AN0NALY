#include "PanelIcons.h"

#include <algorithm>

using namespace strace;

namespace anomaly::icons {

namespace {

// Los cuatro simbolos, copiados fila por fila de panel_icons.gd.
const char* const kLateralEnergia[kIconHeight] = {
    "...............",
    "...............",
    "......###......",
    "#....#...#....#",
    "####.#.#.#.####",
    "#....#...#....#",
    "......###......",
    "...............",
    "...............",
};

const char* const kDiagonalesEnergia[kIconHeight] = {
    "##...........##",
    "##...........##",
    "..#...###...#..",
    "...#.#...#.#...",
    ".....#.#.#.....",
    "...#.#...#.#...",
    "..#...###...#..",
    "##...........##",
    "##...........##",
};

const char* const kVentiladoresRefri[kIconHeight] = {
    ".....#####.....",
    "....##..###....",
    "...##..##.##...",
    "...###.#...#...",
    "...#.#####.#...",
    "...#...#.###...",
    "...##.##..##...",
    "....###..##....",
    ".....#####.....",
};

const char* const kLasersRefri[kIconHeight] = {
    "...#...#...#...",
    "..#..#.#.#..#..",
    ".#....###....#.",
    ".#.#########.#.",
    ".#....###....#.",
    ".#...#.#.#...#.",
    ".#.....#.....#.",
    "..#.........#..",
    "...#.......#...",
};

const char* const kPadlock[kPadlockHeight] = {
    ".###.", "#...#", "#...#", "#####", "##.##", "##.##", "#####",
};

// Las corridas de '#' de una fila, como rectangulos. Es lo mismo que hace
// PixelFont con sus glifos: un simbolo son unos pocos rectangulos solidos y no
// una textura, asi que entra en el mismo lote de dibujo que el resto de la UI.
void DrawRows(UiDrawList& ui, const char* const* rows, int rowCount, int width, float x, float y,
              const UiColor& color) {
    for (int row = 0; row < rowCount; ++row) {
        const char* line = rows[row];
        int column = 0;
        while (column < width) {
            if (line[column] != '#') {
                ++column;
                continue;
            }
            const int start = column;
            while (column < width && line[column] == '#') ++column;
            ui.AddRect(UiRect{x + static_cast<float>(start), y + static_cast<float>(row),
                              static_cast<float>(column - start), 1.0f},
                       color);
        }
    }
}

} // namespace

PanelIcon IconFor(Lever lever) {
    switch (lever) {
        case Lever::Lateral: return PanelIcon::LateralEnergia;
        case Lever::Diagonal: return PanelIcon::DiagonalesEnergia;
        case Lever::Fans: return PanelIcon::VentiladoresRefri;
        case Lever::Shield: return PanelIcon::LasersRefri;
        default: return PanelIcon::LateralEnergia;
    }
}

UiColor IconColor(PanelIcon icon) {
    switch (icon) {
        case PanelIcon::LateralEnergia:
        case PanelIcon::DiagonalesEnergia: return UiColor::Rgb(1.0f, 0.52f, 0.14f);
        case PanelIcon::VentiladoresRefri:
        case PanelIcon::LasersRefri: return UiColor::Rgb(0.45f, 0.85f, 1.0f);
    }
    return UiColor::Rgb(1.0f, 0.52f, 0.14f);
}

UiColor LevelColor(int level) {
    // 00cdff, 45ff00, ffd000, ff8700, ff0000 - del cian al rojo, o sea de
    // "tranquilo" a "esto va a doler".
    static const UiColor kColors[5] = {
        UiColor::Bytes(0x00, 0xcd, 0xff), UiColor::Bytes(0x45, 0xff, 0x00), UiColor::Bytes(0xff, 0xd0, 0x00),
        UiColor::Bytes(0xff, 0x87, 0x00), UiColor::Bytes(0xff, 0x00, 0x00),
    };
    return kColors[std::clamp(level, 1, 5) - 1];
}

void DrawIcon(UiDrawList& ui, PanelIcon icon, float x, float y, const UiColor& color) {
    const char* const* rows = kLateralEnergia;
    switch (icon) {
        case PanelIcon::LateralEnergia: rows = kLateralEnergia; break;
        case PanelIcon::DiagonalesEnergia: rows = kDiagonalesEnergia; break;
        case PanelIcon::VentiladoresRefri: rows = kVentiladoresRefri; break;
        case PanelIcon::LasersRefri: rows = kLasersRefri; break;
    }
    DrawRows(ui, rows, kIconHeight, kIconWidth, x, y, color);
}

void DrawPadlock(UiDrawList& ui, float x, float y, const UiColor& color) {
    DrawRows(ui, kPadlock, kPadlockHeight, kPadlockWidth, x, y, color);
}

} // namespace anomaly::icons
