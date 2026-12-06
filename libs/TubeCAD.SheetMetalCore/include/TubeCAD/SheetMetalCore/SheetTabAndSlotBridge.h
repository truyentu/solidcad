// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h
// Layer 2 Unified Tab & Slot Kernel: Sheet-to-Sheet (SW) & Sheet-to-Tube Round/SHS/RHS (UP-06).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class TabSpacingMode {
    EqualSpacing = 0,
    SpacingLength = 1,
    CenterAlign = 2
};

struct SheetTabAndSlotSpec {
    int tabFlangeId = 0;
    int tabEdgeIndex = -1; // Edge index on tabFlangeId's outerPolygon2D
    TabSpacingMode spacingMode = TabSpacingMode::EqualSpacing;
    int instanceCount = 3;
    double spacingLengthMm = 25.0;
    double startOffsetMm = 15.0;
    double endOffsetMm = 15.0;
    double tabLengthMm = 15.0;
    double tabHeightMm = 3.0;
    double slotClearanceMm = 0.10;
    double tabChamferMm = 0.0;
    double slotFilletMm = 0.0;
    std::vector<int> skipInstances; // 1-based instance indices to skip
};

struct SheetTabAndSlotResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    TopoDS_Shape tabbedSheetShape;
    TopoDS_Shape slottedReceiverShape;
    int createdTabCount = 0;
    double measuredTabLengthMm = 0.0;
    double measuredTabHeightMm = 0.0;
    double measuredSlotLengthMm = 0.0;
    double measuredSlotWidthMm = 0.0;
    double minClearanceMm = 0.0;
    std::vector<int> addedTubeSlotCutIds;
};

class SheetTabAndSlotBridge {
public:
    static SheetTabAndSlotResult applySheetToSheet(SheetMetalPart& tabPart,
                                                   SheetMetalPart& slotPart,
                                                   int slotHostFlangeId,
                                                   const SheetTabAndSlotSpec& spec,
                                                   int sourceOpId = 0);

    static SheetTabAndSlotResult applySheetToTube(SheetMetalPart& tabPart,
                                                  TubeCore::TubeFrameAssembly& tubeAssembly,
                                                  int targetTubeMemberId,
                                                  const SheetTabAndSlotSpec& spec,
                                                  int sourceOpId = 0);
};

} // namespace TubeCAD::SheetMetalCore
