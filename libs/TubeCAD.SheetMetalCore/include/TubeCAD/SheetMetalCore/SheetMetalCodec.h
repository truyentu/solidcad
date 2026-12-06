// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetMetalCodec.h
// Layer 2 .tcproj v3 JSON serialization for SheetMetalAssembly (ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QJsonObject>
#include <QString>

namespace TubeCAD::SheetMetalCore {

class SheetMetalCodec {
public:
    static constexpr int kSheetMetalSchemaVersion = 1;

    static QJsonObject serializeRule(const ShopRuleSpec& rule);
    static bool deserializeRule(const QJsonObject& obj, ShopRuleSpec& outRule, QString* errorOut = nullptr);

    static QJsonObject serializeAssembly(const SheetMetalAssembly& assembly);
    static bool deserializeAssembly(const QJsonObject& obj,
                                    SheetMetalAssembly& outAssembly,
                                    bool rebuildGeometry = true,
                                    QString* errorOut = nullptr);
};

} // namespace TubeCAD::SheetMetalCore
