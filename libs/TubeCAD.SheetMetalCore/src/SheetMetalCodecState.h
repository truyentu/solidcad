// libs/TubeCAD.SheetMetalCore/src/SheetMetalCodecState.h
// Internal JSON codec helpers for full FlangeTree, BendTree, Etch, BendNotch & CornerRelief round-trip.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QJsonObject>

namespace TubeCAD::SheetMetalCore::detail {

void serializePartExtendedState(const SheetMetalPart& part, QJsonObject& inoutPartObj);
bool deserializePartExtendedState(const QJsonObject& partObj, SheetMetalPart& inoutPart, bool rebuildGeometry);

} // namespace TubeCAD::SheetMetalCore::detail
