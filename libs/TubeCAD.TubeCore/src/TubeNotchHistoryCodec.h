// libs/TubeCAD.TubeCore/src/TubeNotchHistoryCodec.h
// Internal JSON codec helpers for persistent NotchJointSpec and TubeSlotCutSpec arrays (Stage B-4).
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QJsonObject>
#include <QString>

namespace TubeCAD::TubeCore::detail {

void serializeNotchHistory(const TubeFrameAssembly& assembly, QJsonObject& root);
bool deserializeNotchHistory(const QJsonObject& root, TubeFrameAssembly& staged, QString* errorOut);

} // namespace TubeCAD::TubeCore::detail
