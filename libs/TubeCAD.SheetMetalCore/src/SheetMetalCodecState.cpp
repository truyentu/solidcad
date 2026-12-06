// libs/TubeCAD.SheetMetalCore/src/SheetMetalCodecState.cpp
// Internal JSON codec helpers for full FlangeTree, BendTree, Etch, BendNotch & CornerRelief round-trip.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include "SheetMetalCodecState.h"
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/SheetCornerReliefOps.h>
#include "SheetMetalOcctHelpers.h"

#include <QJsonArray>

namespace TubeCAD::SheetMetalCore::detail {

namespace {

QJsonArray v2Json(Vec2 v) {
    QJsonArray a; a.append(v.x); a.append(v.y); return a;
}

Vec2 jsonV2(const QJsonValue& val) {
    const QJsonArray a = val.toArray();
    return (a.size() == 2) ? Vec2{a[0].toDouble(), a[1].toDouble()} : Vec2{};
}

QJsonArray polyJson(const Poly2D& poly) {
    QJsonArray arr;
    for (const Vec2& p : poly) arr.append(v2Json(p));
    return arr;
}

Poly2D jsonPoly(const QJsonArray& arr) {
    Poly2D out;
    out.reserve(static_cast<size_t>(arr.size()));
    for (const auto& v : arr) out.push_back(jsonV2(v));
    return out;
}

QJsonArray p3Json(double x, double y, double z) {
    QJsonArray a; a.append(x); a.append(y); a.append(z); return a;
}

QJsonObject planeJson(const Geometry::Plane& pl) {
    const auto o = pl.origin();
    const auto n = pl.normal();
    const auto x = pl.xAxis();
    return QJsonObject{
        {QStringLiteral("o"), p3Json(o.x(), o.y(), o.z())},
        {QStringLiteral("n"), p3Json(n.x(), n.y(), n.z())},
        {QStringLiteral("x"), p3Json(x.x(), x.y(), x.z())}
    };
}

Geometry::Plane jsonPlane(const QJsonObject& obj) {
    const auto o = obj.value(QStringLiteral("o")).toArray();
    const auto n = obj.value(QStringLiteral("n")).toArray();
    const auto x = obj.value(QStringLiteral("x")).toArray();
    if (o.size() != 3 || n.size() != 3 || x.size() != 3) return Geometry::Plane();
    return Geometry::Plane(
        Geometry::Point3(o[0].toDouble(), o[1].toDouble(), o[2].toDouble()),
        Geometry::Vector3(n[0].toDouble(), n[1].toDouble(), n[2].toDouble()),
        Geometry::Vector3(x[0].toDouble(), x[1].toDouble(), x[2].toDouble()));
}

QJsonObject ovJson(const BendLocalOverride& ov) {
    QJsonObject o;
    if (ov.insideRadiusMm.has_value()) o[QStringLiteral("r")] = *ov.insideRadiusMm;
    if (ov.kFactor.has_value()) o[QStringLiteral("k")] = *ov.kFactor;
    if (ov.reliefShape.has_value()) o[QStringLiteral("rs")] = static_cast<int>(*ov.reliefShape);
    if (ov.reliefRatio.has_value()) o[QStringLiteral("rr")] = *ov.reliefRatio;
    return o;
}

BendLocalOverride jsonOv(const QJsonObject& o) {
    BendLocalOverride ov;
    if (o.contains(QStringLiteral("r"))) ov.insideRadiusMm = o.value(QStringLiteral("r")).toDouble();
    if (o.contains(QStringLiteral("k"))) ov.kFactor = o.value(QStringLiteral("k")).toDouble();
    if (o.contains(QStringLiteral("rs"))) ov.reliefShape = static_cast<AutoReliefShape>(o.value(QStringLiteral("rs")).toInt());
    if (o.contains(QStringLiteral("rr"))) ov.reliefRatio = o.value(QStringLiteral("rr")).toDouble();
    return ov;
}

} // namespace

void serializePartExtendedState(const SheetMetalPart& part, QJsonObject& po) {
    po[QStringLiteral("noBendsActive")] = part.noBendsActive;

    QJsonArray fArr;
    for (const auto& fn : part.flangeTree) {
        QJsonObject fo;
        fo[QStringLiteral("id")] = fn.id;
        fo[QStringLiteral("parentId")] = fn.parentId;
        fo[QStringLiteral("parentBendId")] = fn.parentBendId;
        fo[QStringLiteral("sourceOpId")] = fn.sourceOpId;
        fo[QStringLiteral("plane")] = planeJson(fn.localPlane);
        fo[QStringLiteral("outer")] = polyJson(fn.outerPolygon2D);
        fo[QStringLiteral("a0")] = v2Json(fn.attachStartParent2D);
        fo[QStringLiteral("a1")] = v2Json(fn.attachEndParent2D);
        fo[QStringLiteral("aOut")] = v2Json(fn.attachOutwardParent2D);
        fo[QStringLiteral("pSetback")] = fn.parentSetbackMm;
        fo[QStringLiteral("cSetback")] = fn.childSetbackMm;
        fo[QStringLiteral("ovsLen")] = fn.ovsFlangeLengthMm;
        fo[QStringLiteral("bendW")] = fn.bendWidthMm;
        fo[QStringLiteral("isHem")] = fn.isHemReturn;
        fo[QStringLiteral("isRolled")] = fn.isRolledArcOnly;
        fo[QStringLiteral("reqRel")] = fn.requiresRelief;
        fo[QStringLiteral("hasRel")] = fn.hasReliefCut;
        fo[QStringLiteral("relDepth")] = fn.reliefDepthMm;
        fo[QStringLiteral("relWidth")] = fn.reliefWidthMm;
        fo[QStringLiteral("relShape")] = static_cast<int>(fn.reliefShape);
        fo[QStringLiteral("relStart")] = fn.reliefAtStart;
        fo[QStringLiteral("relEnd")] = fn.reliefAtEnd;
        fo[QStringLiteral("aStartOff")] = fn.attachStartOffsetMm;
        fo[QStringLiteral("aEndOff")] = fn.attachEndOffsetMm;
        if (!fn.stlProfileHeightsMm.empty()) {
            QJsonArray profArr;
            for (double h : fn.stlProfileHeightsMm) profArr.append(h);
            fo[QStringLiteral("stlProf")] = profArr;
        }

        QJsonArray opArr;
        for (const auto& op : fn.openings2D) {
            opArr.append(QJsonObject{
                {QStringLiteral("id"), op.id},
                {QStringLiteral("op"), op.sourceOpId},
                {QStringLiteral("kind"), static_cast<int>(op.kind)},
                {QStringLiteral("c"), v2Json(op.center)},
                {QStringLiteral("r"), op.radiusMm},
                {QStringLiteral("l"), op.lengthMm},
                {QStringLiteral("w"), op.widthMm},
                {QStringLiteral("ang"), op.angleRad},
                {QStringLiteral("spans"), op.spansBend},
                {QStringLiteral("sBend"), op.spannedBendId},
                {QStringLiteral("hFlange"), op.hostFlangeId},
                {QStringLiteral("norm"), op.isNormalCut},
                {QStringLiteral("cw"), polyJson(op.contourCW)}
            });
        }
        fo[QStringLiteral("openings")] = opArr;

        QJsonArray tabArr;
        for (const auto& t : fn.tabs2D) {
            tabArr.append(QJsonObject{
                {QStringLiteral("op"), t.sourceOpId},
                {QStringLiteral("e"), t.edgeIndex},
                {QStringLiteral("e0"), v2Json(t.edgeStartLocal2D)},
                {QStringLiteral("e1"), v2Json(t.edgeEndLocal2D)},
                {QStringLiteral("out"), v2Json(t.outwardDirLocal2D)},
                {QStringLiteral("l"), t.tabLengthMm},
                {QStringLiteral("h"), t.tabHeightMm},
                {QStringLiteral("s"), t.centerAlongEdgeMm},
                {QStringLiteral("poly"), polyJson(t.tabPolyLocal2D)}
            });
        }
        fo[QStringLiteral("tabs")] = tabArr;
        fArr.append(fo);
    }
    po[QStringLiteral("flangeTree")] = fArr;

    QJsonArray bArr;
    for (const auto& b : part.bendTree) {
        QJsonObject bo;
        bo[QStringLiteral("id")] = b.id;
        bo[QStringLiteral("seq")] = b.sequenceOrder;
        bo[QStringLiteral("op")] = b.sourceOpId;
        bo[QStringLiteral("pf")] = b.parentFlangeId;
        bo[QStringLiteral("cf")] = b.childFlangeId;
        bo[QStringLiteral("dir")] = static_cast<int>(b.direction);
        bo[QStringLiteral("state")] = static_cast<int>(b.edgeState);
        bo[QStringLiteral("ang")] = b.bendAngleDeg;
        bo[QStringLiteral("len")] = b.bendLineLengthMm;
        bo[QStringLiteral("org")] = p3Json(b.bendAxisOrigin.x(), b.bendAxisOrigin.y(), b.bendAxisOrigin.z());
        bo[QStringLiteral("ax")] = p3Json(b.bendAxisDir.x(), b.bendAxisDir.y(), b.bendAxisDir.z());
        bo[QStringLiteral("ba")] = b.computedAllowanceMm;
        bo[QStringLiteral("bd")] = b.computedDeductionMm;
        bo[QStringLiteral("ossb")] = b.computedOssbMm;
        bo[QStringLiteral("hem")] = b.isHem;
        bo[QStringLiteral("hemGap")] = b.hemGapMm;
        bo[QStringLiteral("unf")] = b.unfoldedInHistory;
        if (b.localOverride.hasAny()) bo[QStringLiteral("ov")] = ovJson(b.localOverride);
        bArr.append(bo);
    }
    po[QStringLiteral("bendTreeFull")] = bArr;

    QJsonArray eArr;
    for (const auto& et : part.etchStrokes) {
        eArr.append(QJsonObject{
            {QStringLiteral("id"), et.id},
            {QStringLiteral("op"), et.sourceOpId},
            {QStringLiteral("f"), et.hostFlangeId},
            {QStringLiteral("lbl"), et.label},
            {QStringLiteral("pts"), polyJson(et.pointsLocal2D)}
        });
    }
    po[QStringLiteral("etchStrokes")] = eArr;

    QJsonArray nArr;
    for (const auto& bn : part.bendNotches) {
        nArr.append(QJsonObject{
            {QStringLiteral("op"), bn.sourceOpId},
            {QStringLiteral("b"), bn.bendId},
            {QStringLiteral("sh"), static_cast<int>(bn.shape)},
            {QStringLiteral("w"), bn.widthMm},
            {QStringLiteral("d"), bn.depthMm},
            {QStringLiteral("r"), bn.radiusMm}
        });
    }
    po[QStringLiteral("bendNotches")] = nArr;

    QJsonArray crArr;
    for (const auto& cr : part.cornerReliefs) {
        crArr.append(QJsonObject{
            {QStringLiteral("op"), cr.sourceOpId},
            {QStringLiteral("f"), cr.flangeId},
            {QStringLiteral("b"), cr.bendId},
            {QStringLiteral("k"), static_cast<int>(cr.kind)},
            {QStringLiteral("c"), v2Json(cr.centerLocal2D)},
            {QStringLiteral("dw"), cr.diameterOrWidthMm},
            {QStringLiteral("d"), cr.depthMm},
            {QStringLiteral("t3"), cr.isThreeBend}
        });
    }
    po[QStringLiteral("cornerReliefs")] = crArr;

    QJsonArray wcArr;
    for (const auto& wc : part.weldedCorners) {
        wcArr.append(QJsonObject{
            {QStringLiteral("op"), wc.sourceOpId},
            {QStringLiteral("fA"), wc.flangeAId},
            {QStringLiteral("fB"), wc.flangeBId},
            {QStringLiteral("r"), wc.weldRadiusMm},
            {QStringLiteral("stop"), wc.stopAtBend},
            {QStringLiteral("excl"), wc.excludeFromFlatPattern}
        });
    }
    po[QStringLiteral("weldedCorners")] = wcArr;
}

bool deserializePartExtendedState(const QJsonObject& po, SheetMetalPart& part, bool rebuildGeometry) {
    if (!po.contains(QStringLiteral("flangeTree")) || !po.value(QStringLiteral("flangeTree")).isArray()) {
        return false; // Legacy SM-S1 payload -> let caller use part.rebuild()
    }
    const QJsonArray fArr = po.value(QStringLiteral("flangeTree")).toArray();
    if (fArr.isEmpty()) return false;

    part.noBendsActive = po.value(QStringLiteral("noBendsActive")).toBool(false);
    part.flangeTree.clear();
    part.bendTree.clear();
    part.etchStrokes.clear();
    part.bendNotches.clear();
    part.cornerReliefs.clear();
    part.weldedCorners.clear();

    for (const auto& fv : fArr) {
        const QJsonObject fo = fv.toObject();
        FlangeFaceNode fn;
        fn.id = fo.value(QStringLiteral("id")).toInt(0);
        fn.parentId = fo.value(QStringLiteral("parentId")).toInt(-1);
        fn.parentBendId = fo.value(QStringLiteral("parentBendId")).toInt(-1);
        fn.sourceOpId = fo.value(QStringLiteral("sourceOpId")).toInt(0);
        fn.localPlane = jsonPlane(fo.value(QStringLiteral("plane")).toObject());
        fn.outerPolygon2D = jsonPoly(fo.value(QStringLiteral("outer")).toArray());
        fn.attachStartParent2D = jsonV2(fo.value(QStringLiteral("a0")));
        fn.attachEndParent2D = jsonV2(fo.value(QStringLiteral("a1")));
        fn.attachOutwardParent2D = jsonV2(fo.value(QStringLiteral("aOut")));
        fn.parentSetbackMm = fo.value(QStringLiteral("pSetback")).toDouble(0.0);
        fn.childSetbackMm = fo.value(QStringLiteral("cSetback")).toDouble(0.0);
        fn.ovsFlangeLengthMm = fo.value(QStringLiteral("ovsLen")).toDouble(0.0);
        fn.bendWidthMm = fo.value(QStringLiteral("bendW")).toDouble(0.0);
        fn.isHemReturn = fo.value(QStringLiteral("isHem")).toBool(false);
        fn.isRolledArcOnly = fo.value(QStringLiteral("isRolled")).toBool(false);
        fn.requiresRelief = fo.value(QStringLiteral("reqRel")).toBool(false);
        fn.hasReliefCut = fo.value(QStringLiteral("hasRel")).toBool(false);
        fn.reliefDepthMm = fo.value(QStringLiteral("relDepth")).toDouble(0.0);
        fn.reliefWidthMm = fo.value(QStringLiteral("relWidth")).toDouble(0.0);
        fn.reliefShape = static_cast<AutoReliefShape>(fo.value(QStringLiteral("relShape")).toInt(static_cast<int>(AutoReliefShape::Obround)));
        fn.reliefAtStart = fo.value(QStringLiteral("relStart")).toBool(false);
        fn.reliefAtEnd = fo.value(QStringLiteral("relEnd")).toBool(false);
        fn.attachStartOffsetMm = fo.value(QStringLiteral("aStartOff")).toDouble(0.0);
        fn.attachEndOffsetMm = fo.value(QStringLiteral("aEndOff")).toDouble(0.0);
        for (const auto& hv : fo.value(QStringLiteral("stlProf")).toArray()) {
            fn.stlProfileHeightsMm.push_back(hv.toDouble());
        }

        for (const auto& ov : fo.value(QStringLiteral("openings")).toArray()) {
            const QJsonObject oo = ov.toObject();
            CutOpening2D op;
            op.id = oo.value(QStringLiteral("id")).toInt(0);
            op.sourceOpId = oo.value(QStringLiteral("op")).toInt(0);
            op.kind = static_cast<CutOpeningKind>(oo.value(QStringLiteral("kind")).toInt(2));
            op.center = jsonV2(oo.value(QStringLiteral("c")));
            op.radiusMm = oo.value(QStringLiteral("r")).toDouble(0.0);
            op.lengthMm = oo.value(QStringLiteral("l")).toDouble(0.0);
            op.widthMm = oo.value(QStringLiteral("w")).toDouble(0.0);
            op.angleRad = oo.value(QStringLiteral("ang")).toDouble(0.0);
            op.spansBend = oo.value(QStringLiteral("spans")).toBool(false);
            op.spannedBendId = oo.value(QStringLiteral("sBend")).toInt(-1);
            op.hostFlangeId = oo.value(QStringLiteral("hFlange")).toInt(fn.id);
            op.isNormalCut = oo.value(QStringLiteral("norm")).toBool(true);
            op.contourCW = jsonPoly(oo.value(QStringLiteral("cw")).toArray());
            fn.openings2D.push_back(std::move(op));
        }

        for (const auto& tv : fo.value(QStringLiteral("tabs")).toArray()) {
            const QJsonObject to = tv.toObject();
            TabProtrusion2D tab;
            tab.sourceOpId = to.value(QStringLiteral("op")).toInt(0);
            tab.hostFlangeId = fn.id;
            tab.edgeIndex = to.value(QStringLiteral("e")).toInt(-1);
            tab.edgeStartLocal2D = jsonV2(to.value(QStringLiteral("e0")));
            tab.edgeEndLocal2D = jsonV2(to.value(QStringLiteral("e1")));
            tab.outwardDirLocal2D = jsonV2(to.value(QStringLiteral("out")));
            tab.tabLengthMm = to.value(QStringLiteral("l")).toDouble(15.0);
            tab.tabHeightMm = to.value(QStringLiteral("h")).toDouble(3.0);
            tab.centerAlongEdgeMm = to.value(QStringLiteral("s")).toDouble(0.0);
            tab.tabPolyLocal2D = jsonPoly(to.value(QStringLiteral("poly")).toArray());
            fn.tabs2D.push_back(std::move(tab));
        }
        part.flangeTree.push_back(std::move(fn));
    }

    for (const auto& bv : po.value(QStringLiteral("bendTreeFull")).toArray()) {
        const QJsonObject bo = bv.toObject();
        BendNode b;
        b.id = bo.value(QStringLiteral("id")).toInt(0);
        b.sequenceOrder = bo.value(QStringLiteral("seq")).toInt(1);
        b.sourceOpId = bo.value(QStringLiteral("op")).toInt(0);
        b.parentFlangeId = bo.value(QStringLiteral("pf")).toInt(0);
        b.childFlangeId = bo.value(QStringLiteral("cf")).toInt(-1);
        b.direction = static_cast<BendDirection>(bo.value(QStringLiteral("dir")).toInt(0));
        b.edgeState = static_cast<BendEdgeState>(bo.value(QStringLiteral("state")).toInt(0));
        b.bendAngleDeg = bo.value(QStringLiteral("ang")).toDouble(90.0);
        b.bendLineLengthMm = bo.value(QStringLiteral("len")).toDouble(0.0);
        const auto org = bo.value(QStringLiteral("org")).toArray();
        const auto ax = bo.value(QStringLiteral("ax")).toArray();
        if (org.size() == 3) b.bendAxisOrigin = Geometry::Point3(org[0].toDouble(), org[1].toDouble(), org[2].toDouble());
        if (ax.size() == 3) b.bendAxisDir = Geometry::Vector3(ax[0].toDouble(), ax[1].toDouble(), ax[2].toDouble());
        b.computedAllowanceMm = bo.value(QStringLiteral("ba")).toDouble(0.0);
        b.computedDeductionMm = bo.value(QStringLiteral("bd")).toDouble(0.0);
        b.computedOssbMm = bo.value(QStringLiteral("ossb")).toDouble(0.0);
        b.isHem = bo.value(QStringLiteral("hem")).toBool(false);
        b.hemGapMm = bo.value(QStringLiteral("hemGap")).toDouble(0.0);
        b.unfoldedInHistory = bo.value(QStringLiteral("unf")).toBool(false);
        if (bo.contains(QStringLiteral("ov"))) b.localOverride = jsonOv(bo.value(QStringLiteral("ov")).toObject());
        part.bendTree.push_back(std::move(b));
    }

    for (const auto& ev : po.value(QStringLiteral("etchStrokes")).toArray()) {
        const QJsonObject eo = ev.toObject();
        EtchPolyline2D et;
        et.id = eo.value(QStringLiteral("id")).toInt(0);
        et.sourceOpId = eo.value(QStringLiteral("op")).toInt(0);
        et.hostFlangeId = eo.value(QStringLiteral("f")).toInt(0);
        et.label = eo.value(QStringLiteral("lbl")).toString();
        et.pointsLocal2D = jsonPoly(eo.value(QStringLiteral("pts")).toArray());
        if (const FlangeFaceNode* host = part.findFlangeById(et.hostFlangeId)) {
            const Geometry::Vector3 n = host->localPlane.normal().normalized();
            for (const Vec2& lp : et.pointsLocal2D) {
                et.points3D.push_back(host->localPlane.toWorld3D(lp.x, lp.y) + n * part.activeRule.thicknessMm);
            }
        }
        part.etchStrokes.push_back(std::move(et));
    }

    for (const auto& nv : po.value(QStringLiteral("bendNotches")).toArray()) {
        const QJsonObject no = nv.toObject();
        BendNotchRecord bn;
        bn.sourceOpId = no.value(QStringLiteral("op")).toInt(0);
        bn.bendId = no.value(QStringLiteral("b")).toInt(-1);
        bn.shape = static_cast<BendNotchShape>(no.value(QStringLiteral("sh")).toInt(0));
        bn.widthMm = no.value(QStringLiteral("w")).toDouble(3.0);
        bn.depthMm = no.value(QStringLiteral("d")).toDouble(2.0);
        bn.radiusMm = no.value(QStringLiteral("r")).toDouble(1.5);
        part.bendNotches.push_back(bn);
    }

    for (const auto& cv : po.value(QStringLiteral("cornerReliefs")).toArray()) {
        const QJsonObject co = cv.toObject();
        CornerReliefRecord cr;
        cr.sourceOpId = co.value(QStringLiteral("op")).toInt(0);
        cr.flangeId = co.value(QStringLiteral("f")).toInt(-1);
        cr.bendId = co.value(QStringLiteral("b")).toInt(-1);
        cr.kind = static_cast<CornerReliefKind>(co.value(QStringLiteral("k")).toInt(1));
        cr.centerLocal2D = jsonV2(co.value(QStringLiteral("c")));
        cr.diameterOrWidthMm = co.value(QStringLiteral("dw")).toDouble(4.0);
        cr.depthMm = co.value(QStringLiteral("d")).toDouble(4.0);
        cr.isThreeBend = co.value(QStringLiteral("t3")).toBool(false);
        part.cornerReliefs.push_back(cr);
    }

    std::vector<WeldedCornerRecord> pendingWelds;
    for (const auto& wv : po.value(QStringLiteral("weldedCorners")).toArray()) {
        const QJsonObject wo = wv.toObject();
        WeldedCornerRecord wc;
        wc.sourceOpId = wo.value(QStringLiteral("op")).toInt(0);
        wc.flangeAId = wo.value(QStringLiteral("fA")).toInt(-1);
        wc.flangeBId = wo.value(QStringLiteral("fB")).toInt(-1);
        wc.weldRadiusMm = wo.value(QStringLiteral("r")).toDouble(2.0);
        wc.stopAtBend = wo.value(QStringLiteral("stop")).toBool(true);
        wc.excludeFromFlatPattern = wo.value(QStringLiteral("excl")).toBool(true);
        pendingWelds.push_back(std::move(wc));
    }

    if (!rebuildGeometry) {
        part.weldedCorners = std::move(pendingWelds);
        return true;
    }

    if (rebuildGeometry) {
        const bool isPureOpenBaseFlange =
            (part.operations.size() == 1U &&
             part.operations[0].kind == SheetOpKind::BaseFlange &&
             part.operations[0].baseFlange.has_value() &&
             part.operations[0].baseFlange->isOpenContour &&
             part.operations[0].baseFlange->openPolyline2D.size() >= 2U &&
             part.flangeTree.size() == part.operations[0].baseFlange->openPolyline2D.size() - 1U &&
             part.etchStrokes.empty() &&
             part.bendNotches.empty() &&
             part.cornerReliefs.empty() &&
             pendingWelds.empty());
        bool hasAnyFlangeExtras = false;
        for (const auto& fn : part.flangeTree) {
            if (!fn.openings2D.empty() || !fn.tabs2D.empty()) {
                hasAnyFlangeExtras = true;
                break;
            }
        }
        if (isPureOpenBaseFlange && !hasAnyFlangeExtras) {
            if (part.rebuild()) return true;
        }

        part.foldedShape = rebuildPartBRepFromFlanges(part);
        for (const auto& wc : pendingWelds) {
            WeldedCornerSpec ws;
            ws.flangeAId = wc.flangeAId;
            ws.flangeBId = wc.flangeBId;
            ws.weldRadiusMm = wc.weldRadiusMm;
            ws.stopAtBend = wc.stopAtBend;
            const CornerOpResult wr = SheetCornerReliefOps::applyWeldedCorner(part, ws, wc.sourceOpId);
            if (!wr.valid) part.weldedCorners.push_back(wc);
        }
        FlatPatternOptions fOpts;
        fOpts.buildMergedOuterContour = false;
        const FlatPatternProjection2D fp = FlatPatternEngine::computeFlatPattern(part, fOpts);
        if (fp.valid) {
            part.flatMetrics.valid = true;
            part.flatMetrics.developedLengthMm = fp.blankLengthMm;
            part.flatMetrics.developedWidthMm = fp.blankWidthMm;
            part.flatMetrics.bendCount = static_cast<int>(part.bendTree.size());
        } else {
            part.flatMetrics = computeFlatMetricsQuick(part);
        }
    }
    return true;
}

} // namespace TubeCAD::SheetMetalCore::detail
