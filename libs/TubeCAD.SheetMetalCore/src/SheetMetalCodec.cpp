// libs/TubeCAD.SheetMetalCore/src/SheetMetalCodec.cpp
// Layer 2 .tcproj v3 JSON serialization for SheetMetalAssembly (ZERO VTK/QtGui/QtWidgets).
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>
#include "SheetMetalCodecState.h"

#include <QJsonArray>

namespace TubeCAD::SheetMetalCore {

namespace {

QJsonArray vec3ToJson(double x, double y, double z) {
    QJsonArray a;
    a.append(x);
    a.append(y);
    a.append(z);
    return a;
}

bool jsonToVec3(const QJsonValue& val, double& x, double& y, double& z) {
    if (!val.isArray()) return false;
    const QJsonArray a = val.toArray();
    if (a.size() != 3) return false;
    x = a[0].toDouble();
    y = a[1].toDouble();
    z = a[2].toDouble();
    return true;
}

QJsonObject planeToJson(const Geometry::Plane& plane) {
    QJsonObject o;
    const auto org = plane.origin();
    const auto n = plane.normal();
    const auto x = plane.xAxis();
    o[QStringLiteral("origin")] = vec3ToJson(org.x(), org.y(), org.z());
    o[QStringLiteral("normal")] = vec3ToJson(n.x(), n.y(), n.z());
    o[QStringLiteral("xAxis")] = vec3ToJson(x.x(), x.y(), x.z());
    return o;
}

bool jsonToPlane(const QJsonObject& obj, Geometry::Plane& outPlane) {
    double ox = 0.0, oy = 0.0, oz = 0.0;
    double nx = 0.0, ny = 0.0, nz = 1.0;
    double xx = 1.0, xy = 0.0, xz = 0.0;
    if (!jsonToVec3(obj.value(QStringLiteral("origin")), ox, oy, oz) ||
        !jsonToVec3(obj.value(QStringLiteral("normal")), nx, ny, nz) ||
        !jsonToVec3(obj.value(QStringLiteral("xAxis")), xx, xy, xz)) {
        return false;
    }
    outPlane = Geometry::Plane(Geometry::Point3(ox, oy, oz),
                               Geometry::Vector3(nx, ny, nz),
                               Geometry::Vector3(xx, xy, xz));
    return true;
}

QJsonObject overrideToJson(const BendLocalOverride& ov) {
    QJsonObject o;
    if (ov.insideRadiusMm.has_value()) o[QStringLiteral("insideRadiusMm")] = *ov.insideRadiusMm;
    if (ov.kFactor.has_value()) o[QStringLiteral("kFactor")] = *ov.kFactor;
    if (ov.reliefShape.has_value()) {
        o[QStringLiteral("reliefShape")] = ShopRuleCatalog::reliefShapeToString(*ov.reliefShape);
    }
    if (ov.reliefRatio.has_value()) o[QStringLiteral("reliefRatio")] = *ov.reliefRatio;
    return o;
}

BendLocalOverride jsonToOverride(const QJsonObject& obj) {
    BendLocalOverride ov;
    if (obj.contains(QStringLiteral("insideRadiusMm"))) {
        ov.insideRadiusMm = obj.value(QStringLiteral("insideRadiusMm")).toDouble();
    }
    if (obj.contains(QStringLiteral("kFactor"))) {
        ov.kFactor = obj.value(QStringLiteral("kFactor")).toDouble();
    }
    if (obj.contains(QStringLiteral("reliefShape"))) {
        bool ok = false;
        const auto s = ShopRuleCatalog::reliefShapeFromString(
            obj.value(QStringLiteral("reliefShape")).toString(), &ok);
        if (ok) ov.reliefShape = s;
    }
    if (obj.contains(QStringLiteral("reliefRatio"))) {
        ov.reliefRatio = obj.value(QStringLiteral("reliefRatio")).toDouble();
    }
    return ov;
}

QJsonArray points2DToJson(const std::vector<std::pair<double, double>>& pts) {
    QJsonArray arr;
    for (const auto& p : pts) {
        QJsonArray pair;
        pair.append(p.first);
        pair.append(p.second);
        arr.append(pair);
    }
    return arr;
}

std::vector<std::pair<double, double>> jsonToPoints2D(const QJsonArray& arr) {
    std::vector<std::pair<double, double>> out;
    out.reserve(static_cast<size_t>(arr.size()));
    for (const auto& v : arr) {
        const QJsonArray pair = v.toArray();
        if (pair.size() == 2) {
            out.emplace_back(pair[0].toDouble(), pair[1].toDouble());
        }
    }
    return out;
}

QJsonObject baseFlangeToJson(const BaseFlangeSpec& bf) {
    QJsonObject o;
    o[QStringLiteral("isOpenContour")] = bf.isOpenContour;
    o[QStringLiteral("openPolyline2D")] = points2DToJson(bf.openPolyline2D);
    QJsonArray loops;
    for (const auto& lp : bf.closedLoops2D) {
        loops.append(points2DToJson(lp));
    }
    o[QStringLiteral("closedLoops2D")] = loops;
    o[QStringLiteral("hostPlane")] = planeToJson(bf.hostPlane);
    o[QStringLiteral("hostReferenceName")] = bf.hostReferenceName;
    o[QStringLiteral("midPlane")] = bf.midPlane;
    o[QStringLiteral("extrudeDepth1Mm")] = bf.extrudeDepth1Mm;
    o[QStringLiteral("extrudeDepth2Mm")] = bf.extrudeDepth2Mm;
    o[QStringLiteral("reverseThicknessSide")] = bf.reverseThicknessSide;
    o[QStringLiteral("symmetricThickness")] = bf.symmetricThickness;
    o[QStringLiteral("mergeWithExistingBody")] = bf.mergeWithExistingBody;
    if (bf.localOverride.hasAny()) {
        o[QStringLiteral("localOverride")] = overrideToJson(bf.localOverride);
    }
    return o;
}

bool jsonToBaseFlange(const QJsonObject& obj, BaseFlangeSpec& out) {
    out = BaseFlangeSpec{};
    out.isOpenContour = obj.value(QStringLiteral("isOpenContour")).toBool(false);
    out.openPolyline2D = jsonToPoints2D(obj.value(QStringLiteral("openPolyline2D")).toArray());
    for (const auto& v : obj.value(QStringLiteral("closedLoops2D")).toArray()) {
        out.closedLoops2D.push_back(jsonToPoints2D(v.toArray()));
    }
    if (!jsonToPlane(obj.value(QStringLiteral("hostPlane")).toObject(), out.hostPlane)) {
        return false;
    }
    out.hostReferenceName = obj.value(QStringLiteral("hostReferenceName")).toString(QStringLiteral("Front Plane"));
    out.midPlane = obj.value(QStringLiteral("midPlane")).toBool(true);
    out.extrudeDepth1Mm = obj.value(QStringLiteral("extrudeDepth1Mm")).toDouble(80.0);
    out.extrudeDepth2Mm = obj.value(QStringLiteral("extrudeDepth2Mm")).toDouble(0.0);
    out.reverseThicknessSide = obj.value(QStringLiteral("reverseThicknessSide")).toBool(false);
    out.symmetricThickness = obj.value(QStringLiteral("symmetricThickness")).toBool(false);
    out.mergeWithExistingBody = obj.value(QStringLiteral("mergeWithExistingBody")).toBool(false);
    if (obj.contains(QStringLiteral("localOverride"))) {
        out.localOverride = jsonToOverride(obj.value(QStringLiteral("localOverride")).toObject());
    }
    return true;
}

} // namespace

QJsonObject SheetMetalCodec::serializeRule(const ShopRuleSpec& rule) {
    QJsonObject o;
    o[QStringLiteral("id")] = rule.id;
    o[QStringLiteral("name")] = rule.name;
    o[QStringLiteral("material")] = rule.material;
    o[QStringLiteral("thicknessMm")] = rule.thicknessMm;
    o[QStringLiteral("insideRadiusMm")] = rule.insideRadiusMm;
    o[QStringLiteral("vDieWidthMm")] = rule.vDieWidthMm;
    o[QStringLiteral("allowanceMethod")] = ShopRuleCatalog::allowanceMethodToString(rule.allowanceMethod);
    o[QStringLiteral("kFactor")] = rule.kFactor;
    o[QStringLiteral("fixedBendAllowanceMm")] = rule.fixedBendAllowanceMm;
    o[QStringLiteral("fixedBendDeductionMm")] = rule.fixedBendDeductionMm;
    o[QStringLiteral("reliefShape")] = ShopRuleCatalog::reliefShapeToString(rule.reliefShape);
    o[QStringLiteral("reliefRatio")] = rule.reliefRatio;
    o[QStringLiteral("defaultCornerGapMm")] = rule.defaultCornerGapMm;
    o[QStringLiteral("syncAllBendsKeepOverrides")] = rule.syncAllBendsKeepOverrides;
    return o;
}

bool SheetMetalCodec::deserializeRule(const QJsonObject& obj, ShopRuleSpec& outRule, QString* errorOut) {
    ShopRuleSpec r;
    r.id = obj.value(QStringLiteral("id")).toString();
    r.name = obj.value(QStringLiteral("name")).toString(r.id);
    r.material = obj.value(QStringLiteral("material")).toString();
    r.thicknessMm = obj.value(QStringLiteral("thicknessMm")).toDouble(0.0);
    r.insideRadiusMm = obj.value(QStringLiteral("insideRadiusMm")).toDouble(0.0);
    r.vDieWidthMm = obj.value(QStringLiteral("vDieWidthMm")).toDouble(0.0);
    r.allowanceMethod = ShopRuleCatalog::allowanceMethodFromString(
        obj.value(QStringLiteral("allowanceMethod")).toString(QStringLiteral("KFactor")));
    r.kFactor = obj.value(QStringLiteral("kFactor")).toDouble(0.0);
    r.fixedBendAllowanceMm = obj.value(QStringLiteral("fixedBendAllowanceMm")).toDouble(0.0);
    r.fixedBendDeductionMm = obj.value(QStringLiteral("fixedBendDeductionMm")).toDouble(0.0);
    r.reliefShape = ShopRuleCatalog::reliefShapeFromString(
        obj.value(QStringLiteral("reliefShape")).toString(QStringLiteral("Obround")));
    r.reliefRatio = obj.value(QStringLiteral("reliefRatio")).toDouble(0.5);
    r.defaultCornerGapMm = obj.value(QStringLiteral("defaultCornerGapMm")).toDouble(0.5);
    r.syncAllBendsKeepOverrides = obj.value(QStringLiteral("syncAllBendsKeepOverrides")).toBool(true);

    const RuleValidationResult val = ShopRuleCatalog::validateRule(r);
    if (!val.valid) {
        if (errorOut) *errorOut = val.errorCode + QStringLiteral(": ") + val.message;
        return false;
    }
    outRule = std::move(r);
    return true;
}

QJsonObject SheetMetalCodec::serializeAssembly(const SheetMetalAssembly& assembly) {
    QJsonObject root;
    root[QStringLiteral("schemaVersion")] = kSheetMetalSchemaVersion;
    root[QStringLiteral("nextPartId")] = assembly.nextPartId();
    root[QStringLiteral("nextOpId")] = assembly.nextOpId();
    root[QStringLiteral("activeRuleId")] = assembly.ruleCatalog().activeRuleId();

    QJsonArray rulesArr;
    for (const auto& rule : assembly.ruleCatalog().rules()) {
        rulesArr.append(serializeRule(rule));
    }
    root[QStringLiteral("rules")] = rulesArr;

    QJsonArray partsArr;
    for (const auto& part : assembly.parts()) {
        QJsonObject po;
        po[QStringLiteral("id")] = part.id;
        po[QStringLiteral("name")] = part.name;
        po[QStringLiteral("activeRule")] = serializeRule(part.activeRule);
        po[QStringLiteral("rollbackAfterOpId")] = part.rollbackAfterOpId;

        QJsonArray opsArr;
        for (const auto& op : part.operations) {
            QJsonObject oo;
            oo[QStringLiteral("id")] = op.id;
            oo[QStringLiteral("kind")] = static_cast<int>(op.kind);
            oo[QStringLiteral("name")] = op.name;
            oo[QStringLiteral("suppressed")] = op.suppressed;
            if (op.baseFlange.has_value()) {
                oo[QStringLiteral("baseFlange")] = baseFlangeToJson(*op.baseFlange);
            }
            if (!op.extraParams.isEmpty()) {
                oo[QStringLiteral("extraParams")] = op.extraParams;
            }
            opsArr.append(oo);
        }
        po[QStringLiteral("operations")] = opsArr;

        QJsonArray bendsArr;
        for (const auto& b : part.bendTree) {
            QJsonObject bo;
            bo[QStringLiteral("id")] = b.id;
            bo[QStringLiteral("sequenceOrder")] = b.sequenceOrder;
            bo[QStringLiteral("edgeState")] = static_cast<int>(b.edgeState);
            if (b.localOverride.hasAny()) {
                bo[QStringLiteral("localOverride")] = overrideToJson(b.localOverride);
            }
            bendsArr.append(bo);
        }
        po[QStringLiteral("bendOverrides")] = bendsArr;
        detail::serializePartExtendedState(part, po);
        partsArr.append(po);
    }
    root[QStringLiteral("parts")] = partsArr;
    return root;
}

bool SheetMetalCodec::deserializeAssembly(const QJsonObject& obj,
                                          SheetMetalAssembly& outAssembly,
                                          bool rebuildGeometry,
                                          QString* errorOut) {
    SheetMetalAssembly staged;
    staged.clear();

    const QJsonArray rulesArr = obj.value(QStringLiteral("rules")).toArray();
    for (const auto& rv : rulesArr) {
        ShopRuleSpec rule;
        if (!deserializeRule(rv.toObject(), rule, errorOut)) {
            return false;
        }
        RuleValidationResult val;
        if (!staged.ruleCatalog().addOrUpdateRule(rule, &val)) {
            if (errorOut) *errorOut = val.errorCode + QStringLiteral(": ") + val.message;
            return false;
        }
    }
    const QString activeRuleId = obj.value(QStringLiteral("activeRuleId")).toString();
    if (!activeRuleId.isEmpty() && staged.ruleCatalog().findById(activeRuleId) != nullptr) {
        staged.ruleCatalog().setActiveRuleId(activeRuleId);
    }

    const QJsonArray partsArr = obj.value(QStringLiteral("parts")).toArray();
    for (const auto& pv : partsArr) {
        const QJsonObject po = pv.toObject();
        SheetMetalPart part;
        part.id = po.value(QStringLiteral("id")).toInt(0);
        part.name = po.value(QStringLiteral("name")).toString(QStringLiteral("SheetMetal1"));
        part.rollbackAfterOpId = po.value(QStringLiteral("rollbackAfterOpId")).toInt(-1);
        if (!deserializeRule(po.value(QStringLiteral("activeRule")).toObject(), part.activeRule, errorOut)) {
            return false;
        }

        for (const auto& ov : po.value(QStringLiteral("operations")).toArray()) {
            const QJsonObject oo = ov.toObject();
            SheetOpRecord op;
            op.id = oo.value(QStringLiteral("id")).toInt(0);
            op.kind = static_cast<SheetOpKind>(oo.value(QStringLiteral("kind")).toInt(0));
            op.name = oo.value(QStringLiteral("name")).toString();
            op.suppressed = oo.value(QStringLiteral("suppressed")).toBool(false);
            if (oo.contains(QStringLiteral("baseFlange"))) {
                BaseFlangeSpec bf;
                if (!jsonToBaseFlange(oo.value(QStringLiteral("baseFlange")).toObject(), bf)) {
                    if (errorOut) *errorOut = QStringLiteral("ERR_SM_CODEC_BASEFLANGE");
                    return false;
                }
                op.baseFlange = std::move(bf);
            }
            if (oo.contains(QStringLiteral("extraParams"))) {
                op.extraParams = oo.value(QStringLiteral("extraParams")).toObject();
            }
            part.operations.push_back(std::move(op));
        }

        for (const auto& bv : po.value(QStringLiteral("bendOverrides")).toArray()) {
            const QJsonObject bo = bv.toObject();
            BendNode b;
            b.id = bo.value(QStringLiteral("id")).toInt(0);
            b.sequenceOrder = bo.value(QStringLiteral("sequenceOrder")).toInt(1);
            b.edgeState = static_cast<BendEdgeState>(bo.value(QStringLiteral("edgeState")).toInt(0));
            if (bo.contains(QStringLiteral("localOverride"))) {
                b.localOverride = jsonToOverride(bo.value(QStringLiteral("localOverride")).toObject());
            }
            part.bendTree.push_back(std::move(b));
        }

        if (!detail::deserializePartExtendedState(po, part, rebuildGeometry)) {
            if (rebuildGeometry && !part.rebuild(errorOut)) {
                return false;
            }
        }
        staged.addPart(std::move(part));
    }

    staged.setNextIds(obj.value(QStringLiteral("nextPartId")).toInt(staged.nextPartId()),
                      obj.value(QStringLiteral("nextOpId")).toInt(staged.nextOpId()));
    outAssembly = std::move(staged);
    return true;
}

} // namespace TubeCAD::SheetMetalCore
