// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/FoldSimulationEngine.h
// Layer 2 Non-Mutating Fold Simulation (0%..100%) & Press-Brake Punch Collision Advisory Pre-Check (Q5).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <map>
#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class PunchProfileType {
    Gooseneck = 0,
    Straight = 1
};

struct FoldSimFrameState {
    bool valid = false;
    bool advisoryOnly = true;
    QString advisoryLabel = QStringLiteral("Advisory Pre-Check");
    double progress01 = 1.0;
    std::map<int, double> bendAngleDegById;
    std::map<int, Geometry::Plane> flangePlaneById;
    double bboxHeightZMm = 0.0;
    double minX = 0.0, maxX = 0.0;
    double minY = 0.0, maxY = 0.0;
    double minZ = 0.0, maxZ = 0.0;
    TopoDS_Shape previewShape;
};

struct FoldSimStepCheck {
    int sequenceOrder = 1;
    int bendId = -1;
    double collisionProgress01 = 1.0;
    double collisionBendAngleDeg = 0.0;
    double minClearanceMm = 0.0;
    bool hasCollision = false;
    QString warningCode;
    QString message;
};

struct FoldSimCollisionReport {
    bool valid = false;
    bool advisoryOnly = true;
    QString advisoryLabel = QStringLiteral("Advisory Pre-Check");
    PunchProfileType punchType = PunchProfileType::Gooseneck;
    bool hasCollision = false;
    double globalMinClearanceMm = 1e9;
    QString warningCode;
    std::vector<FoldSimStepCheck> steps;
};

class FoldSimulationEngine {
public:
    // Global simultaneous progress t in [0..1] (0% = completely flat Z=T, 65% = 0.65*angle, 100% = folded 3D).
    static FoldSimFrameState simulateGlobalProgress(
        const SheetMetalPart& part,
        double progress01,
        bool buildPreviewShape = true);

    // Sequential press-brake collision check across Seq #1..#N with Straight or Gooseneck punch.
    static FoldSimCollisionReport checkSequentialPunchCollisions(
        const SheetMetalPart& part,
        PunchProfileType punchType = PunchProfileType::Gooseneck);

    // Measures max 3D vertex deviation between a simulated frame and the part's stored folded flange poses.
    static double measureMaxFlangeDeviationMm(
        const SheetMetalPart& part,
        const FoldSimFrameState& frame);
};

} // namespace TubeCAD::SheetMetalCore
