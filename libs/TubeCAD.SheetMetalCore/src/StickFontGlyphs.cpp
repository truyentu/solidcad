// libs/TubeCAD.SheetMetalCore/src/StickFontGlyphs.cpp
// Layer 2 Single-Stroke CNC Laser Etch Stick Font (ASCII A-Z, 0-9, punctuation — ZERO VTK/QtGui).
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>

#include <QChar>

#include <cmath>
#include <vector>

namespace TubeCAD::SheetMetalCore {

namespace {

struct StrokeSeg {
    double x0, y0, x1, y1;
};

std::vector<StrokeSeg> glyphStrokes(char ch) {
    switch (ch) {
    case '0': return {{0,0, 1,0}, {1,0, 1,1}, {1,1, 0,1}, {0,1, 0,0}, {0,0, 1,1}};
    case '1': return {{0.5,0, 0.5,1}, {0.2,0.8, 0.5,1}, {0.1,0, 0.9,0}};
    case '2': return {{0,0.8, 0.2,1}, {0.2,1, 0.8,1}, {0.8,1, 1,0.8}, {1,0.8, 0,0}, {0,0, 1,0}};
    case '3': return {{0,1, 1,1}, {1,1, 0.5,0.5}, {0.5,0.5, 1,0}, {1,0, 0,0}};
    case '4': return {{0.8,0, 0.8,1}, {0.8,1, 0,0.35}, {0,0.35, 1,0.35}};
    case '5': return {{1,1, 0,1}, {0,1, 0,0.55}, {0,0.55, 0.8,0.55}, {0.8,0.55, 1,0.35}, {1,0.35, 0.8,0}, {0.8,0, 0,0}};
    case '6': return {{1,1, 0,1}, {0,1, 0,0}, {0,0, 1,0}, {1,0, 1,0.5}, {1,0.5, 0,0.5}};
    case '7': return {{0,1, 1,1}, {1,1, 0.35,0}};
    case '8': return {{0,0, 1,0}, {1,0, 1,1}, {1,1, 0,1}, {0,1, 0,0}, {0,0.5, 1,0.5}};
    case '9': return {{0,0, 1,0}, {1,0, 1,1}, {1,1, 0,1}, {0,1, 0,0.5}, {0,0.5, 1,0.5}};
    case 'A': return {{0,0, 0.5,1}, {0.5,1, 1,0}, {0.2,0.4, 0.8,0.4}};
    case 'B': return {{0,0, 0,1}, {0,1, 0.8,1}, {0.8,1, 1,0.75}, {1,0.75, 0.8,0.5}, {0.8,0.5, 0,0.5},
                      {0.8,0.5, 1,0.25}, {1,0.25, 0.8,0}, {0.8,0, 0,0}};
    case 'C': return {{1,0.9, 0.2,1}, {0.2,1, 0,0.8}, {0,0.8, 0,0.2}, {0,0.2, 0.2,0}, {0.2,0, 1,0.1}};
    case 'D': return {{0,0, 0,1}, {0,1, 0.7,1}, {0.7,1, 1,0.7}, {1,0.7, 1,0.3}, {1,0.3, 0.7,0}, {0.7,0, 0,0}};
    case 'E': return {{1,1, 0,1}, {0,1, 0,0}, {0,0, 1,0}, {0,0.5, 0.75,0.5}};
    case 'F': return {{1,1, 0,1}, {0,1, 0,0}, {0,0.5, 0.75,0.5}};
    case 'G': return {{1,1, 0,1}, {0,1, 0,0}, {0,0, 1,0}, {1,0, 1,0.5}, {1,0.5, 0.5,0.5}};
    case 'H': return {{0,0, 0,1}, {1,0, 1,1}, {0,0.5, 1,0.5}};
    case 'I': return {{0.2,1, 0.8,1}, {0.5,1, 0.5,0}, {0.2,0, 0.8,0}};
    case 'J': return {{0.2,1, 1,1}, {0.7,1, 0.7,0.2}, {0.7,0.2, 0.4,0}, {0.4,0, 0,0.2}};
    case 'K': return {{0,0, 0,1}, {1,1, 0,0.45}, {0.3,0.6, 1,0}};
    case 'L': return {{0,1, 0,0}, {0,0, 1,0}};
    case 'M': return {{0,0, 0,1}, {0,1, 0.5,0.45}, {0.5,0.45, 1,1}, {1,1, 1,0}};
    case 'N': return {{0,0, 0,1}, {0,1, 1,0}, {1,0, 1,1}};
    case 'O': return {{0,0, 1,0}, {1,0, 1,1}, {1,1, 0,1}, {0,1, 0,0}};
    case 'P': return {{0,0, 0,1}, {0,1, 0.85,1}, {0.85,1, 1,0.75}, {1,0.75, 0.85,0.5}, {0.85,0.5, 0,0.5}};
    case 'Q': return {{0,0, 1,0}, {1,0, 1,1}, {1,1, 0,1}, {0,1, 0,0}, {0.6,0.35, 1.1,-0.1}};
    case 'R': return {{0,0, 0,1}, {0,1, 0.85,1}, {0.85,1, 1,0.75}, {1,0.75, 0.85,0.5}, {0.85,0.5, 0,0.5}, {0.4,0.5, 1,0}};
    case 'S': return {{1,1, 0,1}, {0,1, 0,0.5}, {0,0.5, 1,0.5}, {1,0.5, 1,0}, {1,0, 0,0}};
    case 'T': return {{0,1, 1,1}, {0.5,1, 0.5,0}};
    case 'U': return {{0,1, 0,0.15}, {0,0.15, 0.2,0}, {0.2,0, 0.8,0}, {0.8,0, 1,0.15}, {1,0.15, 1,1}};
    case 'V': return {{0,1, 0.5,0}, {0.5,0, 1,1}};
    case 'W': return {{0,1, 0.25,0}, {0.25,0, 0.5,0.55}, {0.5,0.55, 0.75,0}, {0.75,0, 1,1}};
    case 'X': return {{0,0, 1,1}, {0,1, 1,0}};
    case 'Y': return {{0,1, 0.5,0.5}, {1,1, 0.5,0.5}, {0.5,0.5, 0.5,0}};
    case 'Z': return {{0,1, 1,1}, {1,1, 0,0}, {0,0, 1,0}};
    case '-': return {{0.15,0.5, 0.85,0.5}};
    case '_': return {{0,0, 1,0}};
    case '/': return {{0.1,0, 0.9,1}};
    case '.': return {{0.45,0, 0.55,0}, {0.55,0, 0.55,0.1}, {0.55,0.1, 0.45,0.1}, {0.45,0.1, 0.45,0}};
    default:  return {};
    }
}

} // namespace

std::vector<std::vector<Vec2>> SheetCutEtchNotchOps::generateStickFontPolylines(const QString& text,
                                                                                Vec2 origin,
                                                                                double heightMm) {
    std::vector<std::vector<Vec2>> polylines;
    if (text.isEmpty() || !std::isfinite(heightMm) || heightMm <= 0.5) return polylines;

    const double charW = 0.62 * heightMm;
    const double advance = 0.85 * heightMm;
    double cursorX = origin.x;

    for (const QChar qc : text.toUpper()) {
        const char ch = qc.toLatin1();
        const auto segs = glyphStrokes(ch);
        for (const auto& s : segs) {
            polylines.push_back({
                {cursorX + s.x0 * charW, origin.y + s.y0 * heightMm},
                {cursorX + s.x1 * charW, origin.y + s.y1 * heightMm}
            });
        }
        cursorX += advance;
    }
    return polylines;
}

} // namespace TubeCAD::SheetMetalCore
