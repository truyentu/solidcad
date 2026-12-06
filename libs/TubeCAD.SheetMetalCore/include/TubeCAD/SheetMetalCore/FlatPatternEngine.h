// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/FlatPatternEngine.h
// Layer 2 Live DFS Flat Pattern Unfolding (Fixed Face -> 2D Contour, Bend Lines, Etch, Tabs, Bend Notches,
// Grain Direction) & Inline Bend Table Editing (< 40 ms recompute).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>

#include <optional>
#include <vector>

namespace TubeCAD::SheetMetalCore {

struct FlatPatternOptions {
    int fixedFlangeId = -1; // -1 = root flange (flangeTree[0])
    double grainDirectionDeg = 0.0;
    bool includeBendNotches = true;
    bool includeTabProtrusions = true;
    bool buildMergedOuterContour = true;
};

struct InlineBendEditSpec {
    int bendId = -1;
    std::optional<double> insideRadiusMm;
    std::optional<double> kFactor;
    std::optional<int> sequenceOrder;
    std::optional<BendEdgeState> edgeState;
    bool swapSequenceWithExisting = true;
};

struct InlineBendEditResult {
    bool ok = false;
    QString errorCode;
    QString errorMessage;
    double totalRecomputeMs = 0.0;
    double updatedAllowanceMm = 0.0;
    double updatedDeductionMm = 0.0;
    FlatPatternProjection2D flatPattern;
};

class FlatPatternEngine {
public:
    static FlatPatternProjection2D computeFlatPattern(
        const SheetMetalPart& part,
        const FlatPatternOptions& opts = {});

    static InlineBendEditResult editBendInline(
        SheetMetalPart& part,
        const InlineBendEditSpec& edit,
        const FlatPatternOptions& flatOpts = {});
};

} // namespace TubeCAD::SheetMetalCore
