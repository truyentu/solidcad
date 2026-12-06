// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeFrameCodec.h
// Layer 2 pure headless JSON + inline B-Rep codec for TubeFrameAssembly (ZERO VTK/QtWidgets/QtGui).
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QJsonObject>
#include <QString>

#include <vector>

namespace TubeCAD::TubeCore {

class TubeFrameCodec {
public:
    static constexpr int kSchemaVersion = 1;

    static QJsonObject serializeAssembly(
        const TubeFrameAssembly& assembly,
        const std::vector<int>& hiddenMemberIds = {});

    static bool deserializeAssembly(
        const QJsonObject& obj,
        TubeFrameAssembly& outAssembly,
        std::vector<int>* outHiddenMemberIds = nullptr,
        QString* errorOut = nullptr);
};

} // namespace TubeCAD::TubeCore
