// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/BendGraphUnfolder.h
// Layer 2 Geometry-First Recognize & Unfold STEP (UP-04), Convert to Sheet Metal, Rip & Insert Bends.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore {

struct StepUnfoldOptions {
    ShopRuleSpec fallbackRule;
    double thicknessTolMm = 0.05;
    double maxSheetThicknessMm = 25.0;
    int preferredFixedFaceIndex = -1; // 1-based OCCT face map index; -1 = auto largest planar pair
    std::vector<int> excludedFaceIndices; // 1-based OCCT face map indices to ignore (e.g. embossed boss)
    double ripGapMm = 0.50;
    bool keepOriginalBody = false;
};

struct StepUnfoldResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    double detectedThicknessMm = 0.0;
    int planarWallPairCount = 0;
    int cylindricalBendCount = 0;
    int proposedRipCount = 0;
    std::vector<int> violatingFaceIndices;
    SheetMetalPart recognizedPart;
    double blankLengthMm = 0.0;
    double blankWidthMm = 0.0;
};

class BendGraphUnfolder {
public:
    static StepUnfoldResult recognizeAndUnfoldShape(const TopoDS_Shape& shape,
                                                    const StepUnfoldOptions& opts = {});

    static StepUnfoldResult recognizeAndUnfoldStepFile(const QString& stepFilePath,
                                                       const StepUnfoldOptions& opts = {});

    static StepUnfoldResult convertSolidToSheetMetal(const TopoDS_Shape& solid,
                                                     double thicknessMm,
                                                     double insideRadiusMm,
                                                     const StepUnfoldOptions& opts = {});

    static StepUnfoldResult insertBends(const TopoDS_Shape& thinShellSolid,
                                        const StepUnfoldOptions& opts = {});

    static TopoDS_Shape exportAndReloadStepRoundTrip(const TopoDS_Shape& shape,
                                                     const QString& tempStepPath,
                                                     QString* errorOut = nullptr);
};

} // namespace TubeCAD::SheetMetalCore
