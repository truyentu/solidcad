// libs/TubeCAD.Workspace/src/WorkspaceSheetMetalDomainOps.cpp
// Internal Layer 2 reversible Sheet Metal WorkspaceDomainOp executor & geometric digest (ZERO VTK/QtGui).
#include "WorkspaceSheetMetalDomainOps.h"

#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/BendGraphUnfolder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/HemBuilder.h>
#include <TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h>
#include <TubeCAD/SheetMetalCore/MiterFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/SheetCornerReliefOps.h>
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>
#include <TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h>
#include <TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Workspace::detail {

namespace {

using namespace SheetMetalCore;

FlangePosition parseFlangePos(const QString& s) {
    if (s.compare(QLatin1String("MaterialOutside"), Qt::CaseInsensitive) == 0) return FlangePosition::MaterialOutside;
    if (s.compare(QLatin1String("BendOutside"), Qt::CaseInsensitive) == 0) return FlangePosition::BendOutside;
    if (s.compare(QLatin1String("BendFromVirtualSharp"), Qt::CaseInsensitive) == 0) return FlangePosition::BendFromVirtualSharp;
    if (s.compare(QLatin1String("TangentToBend"), Qt::CaseInsensitive) == 0) return FlangePosition::TangentToBend;
    return FlangePosition::MaterialInside;
}

FlangeLengthDatum parseLengthDatum(const QString& s) {
    if (s.compare(QLatin1String("InnerVirtualSharp"), Qt::CaseInsensitive) == 0) return FlangeLengthDatum::InnerVirtualSharp;
    if (s.compare(QLatin1String("TangentBend"), Qt::CaseInsensitive) == 0) return FlangeLengthDatum::TangentBend;
    return FlangeLengthDatum::OuterVirtualSharp;
}

BendDirection parseBendDir(const QString& s) {
    return (s.compare(QLatin1String("Down"), Qt::CaseInsensitive) == 0)
        ? BendDirection::Down : BendDirection::Up;
}

std::vector<int> parseEdgeIndices(const Model::ParamBag& bag) {
    std::vector<int> list = bag.objectListOr(QStringLiteral("edgeIndices"));
    if (!list.empty()) return list;
    return {bag.intOr(QStringLiteral("edgeIndex"), 0)};
}

int parsePrefixedRefId(const Model::ParamBag& bag, const QString& key, const char* prefix, int fallback = -1) {
    const auto* pv = bag.find(key);
    if (!pv) return fallback;
    if ((pv->kind == Model::ParamKind::ObjectIdRef || pv->kind == Model::ParamKind::Integer) && pv->intVal > 0) {
        return pv->intVal;
    }
    QString s = pv->stringVal.trimmed();
    const QLatin1String pfx(prefix);
    if (s.startsWith(pfx, Qt::CaseInsensitive)) s = s.mid(pfx.size());
    bool ok = false;
    const int parsed = s.toInt(&ok);
    return ok ? parsed : fallback;
}

SheetMetalPart* resolveTargetPart(SheetMetalAssembly& asmSm, const Model::ParamBag& bag, QString* err) {
    const int pid = parsePrefixedRefId(bag, QStringLiteral("partId"), "SM", -1);
    if (pid > 0) {
        if (auto* p = asmSm.findPartById(pid)) return p;
    }
    if (!asmSm.parts().empty()) return &asmSm.parts().back();
    if (err) *err = QStringLiteral("ERR_SM_PART_NOT_FOUND: no target SheetMetalPart in workspace");
    return nullptr;
}

} // namespace

void appendSheetMetalDomainDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws) {
    const auto& sm = ws.sheetMetalAssembly();
    if (sm.empty()) return;

    auto addD = [&](double v, int prec = 3) {
        const double c = (!std::isfinite(v) || std::abs(v) < 1e-6) ? 0.0 : v;
        sha.addData(QByteArray::number(c, 'f', prec));
    };

    sha.addData("|sm:");
    sha.addData(QByteArray::number(static_cast<int>(sm.parts().size())));
    for (const auto& p : sm.parts()) {
        sha.addData("|P");
        sha.addData(QByteArray::number(p.id));
        sha.addData(":"); sha.addData(p.activeRule.id.toUtf8());
        sha.addData(":T"); addD(p.activeRule.thicknessMm, 3);
        sha.addData(":R"); addD(p.activeRule.insideRadiusMm, 3);
        sha.addData(":K"); addD(p.activeRule.kFactor, 3);
        sha.addData(":F"); sha.addData(QByteArray::number(static_cast<int>(p.flangeTree.size())));
        sha.addData(":B"); sha.addData(QByteArray::number(static_cast<int>(p.bendTree.size())));
        for (const auto& b : p.bendTree) {
            sha.addData(";");
            sha.addData(QByteArray::number(b.id));
            sha.addData(":"); sha.addData(QByteArray::number(b.sequenceOrder));
            sha.addData(":"); sha.addData(QByteArray::number(static_cast<int>(b.direction)));
            sha.addData(":"); sha.addData(QByteArray::number(static_cast<int>(b.edgeState)));
            sha.addData(":"); addD(b.bendAngleDeg, 2);
            sha.addData(":"); addD(b.computedAllowanceMm, 3);
        }
        sha.addData(":E"); sha.addData(QByteArray::number(static_cast<int>(p.etchStrokes.size())));
        sha.addData(":N"); sha.addData(QByteArray::number(static_cast<int>(p.bendNotches.size())));
        sha.addData(":CR"); sha.addData(QByteArray::number(static_cast<int>(p.cornerReliefs.size())));
        sha.addData(":WC"); sha.addData(QByteArray::number(static_cast<int>(p.weldedCorners.size())));
        int totalOpenings = 0, totalTabs = 0;
        for (const auto& fn : p.flangeTree) {
            totalOpenings += static_cast<int>(fn.openings2D.size());
            totalTabs += static_cast<int>(fn.tabs2D.size());
            sha.addData("|FN"); sha.addData(QByteArray::number(fn.id));
            sha.addData(":"); sha.addData(QByteArray::number(static_cast<int>(fn.outerPolygon2D.size())));
            for (const auto& pt : fn.outerPolygon2D) {
                sha.addData(","); addD(pt.x, 2); sha.addData(","); addD(pt.y, 2);
            }
        }
        sha.addData(":OP"); sha.addData(QByteArray::number(totalOpenings));
        sha.addData(":TB"); sha.addData(QByteArray::number(totalTabs));
        if (!p.foldedShape.IsNull()) {
            try {
                GProp_GProps vp;
                BRepGProp::VolumeProperties(p.foldedShape, vp);
                sha.addData(":V"); addD(std::abs(vp.Mass()), 2);
            } catch (const Standard_Failure&) {
            }
        }
    }
}

bool executeSheetMetalDomainOp(CadWorkspaceDocument& ws,
                               const QString& domainTypeId,
                               const QString& name,
                               Model::ParamBag& bag,
                               QString* errorOut) {
    auto& sm = ws.sheetMetalAssembly();

    if (domainTypeId == QLatin1String("sheet.set_rule")) {
        const QString ruleId = bag.stringOr(QStringLiteral("ruleId"));
        const ShopRuleSpec* found = sm.ruleCatalog().findById(ruleId);
        ShopRuleSpec spec = found ? *found : sm.ruleCatalog().activeRule();
        if (!ruleId.isEmpty() && !found) spec.id = ruleId;
        if (bag.contains(QStringLiteral("thicknessMm"))) spec.thicknessMm = bag.lengthOr(QStringLiteral("thicknessMm"), spec.thicknessMm);
        if (bag.contains(QStringLiteral("insideRadiusMm"))) spec.insideRadiusMm = bag.lengthOr(QStringLiteral("insideRadiusMm"), spec.insideRadiusMm);
        if (bag.contains(QStringLiteral("vDieWidthMm"))) spec.vDieWidthMm = bag.lengthOr(QStringLiteral("vDieWidthMm"), spec.vDieWidthMm);
        if (bag.contains(QStringLiteral("kFactor"))) spec.kFactor = bag.lengthOr(QStringLiteral("kFactor"), spec.kFactor);

        RuleValidationResult val;
        if (!sm.ruleCatalog().addOrUpdateRule(spec, &val)) {
            if (errorOut) *errorOut = val.errorCode + QStringLiteral(": ") + val.message;
            return false;
        }
        sm.ruleCatalog().setActiveRuleId(spec.id);
        const bool keepOv = bag.boolOr(QStringLiteral("keepLocalOverrides"), true);
        if (bag.contains(QStringLiteral("partId"))) {
            const int pid = parsePrefixedRefId(bag, QStringLiteral("partId"), "SM", -1);
            if (auto* p = sm.findPartById(pid)) {
                if (!p->applyShopRule(spec, keepOv, &val)) {
                    if (errorOut) *errorOut = val.errorCode + QStringLiteral(": ") + val.message;
                    return false;
                }
            }
        }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.base_flange")) {
        const QString ruleId = bag.stringOr(QStringLiteral("ruleId"), sm.ruleCatalog().activeRuleId());
        const ShopRuleSpec* rulePtr = sm.ruleCatalog().findById(ruleId);
        const ShopRuleSpec activeRule = rulePtr ? *rulePtr : sm.ruleCatalog().activeRule();

        SheetMetalPart part;
        part.id = sm.allocatePartId();
        part.name = name.isEmpty() ? bag.stringOr(QStringLiteral("name"), QStringLiteral("SheetMetal_%1").arg(part.id)) : name;
        part.activeRule = activeRule;

        BaseFlangeSpec bf;
        bf.isOpenContour = bag.boolOr(QStringLiteral("isOpenContour"), false);
        if (bag.contains(QStringLiteral("hostPlane"))) {
            bf.hostPlane = bag.planeOr(QStringLiteral("hostPlane"), Geometry::Plane::XY());
        }
        if (bf.isOpenContour) {
            bf.extrudeDepth1Mm = bag.lengthOr(QStringLiteral("extrudeDepth1Mm"), 80.0);
            bf.midPlane = bag.boolOr(QStringLiteral("midPlane"), true);
            const auto pts3 = bag.vec3ListOr(QStringLiteral("openPolyline"));
            for (const auto& v : pts3) bf.openPolyline2D.emplace_back(v.x(), v.y());
        } else {
            const auto pts3 = bag.vec3ListOr(QStringLiteral("outerLoop"));
            if (pts3.size() >= 3U) {
                std::vector<std::pair<double, double>> lp;
                for (const auto& v : pts3) lp.emplace_back(v.x(), v.y());
                bf.closedLoops2D.push_back(std::move(lp));
            } else {
                const double w = bag.lengthOr(QStringLiteral("widthMm"), 100.0);
                const double h = bag.lengthOr(QStringLiteral("heightMm"), 60.0);
                bf.closedLoops2D = {{{0.0, 0.0}, {w, 0.0}, {w, h}, {0.0, h}}};
            }
        }

        SheetOpRecord op;
        op.id = sm.allocateOpId();
        op.kind = SheetOpKind::BaseFlange;
        op.name = part.name;
        op.baseFlange = bf;
        part.operations.push_back(std::move(op));
        if (!part.rebuild(errorOut)) return false;

        sm.addPart(std::move(part));
        bag.setInt(QStringLiteral("assignedPartId"), sm.parts().back().id);
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.edge_flange")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        EdgeFlangeSpec ef;
        ef.parentFlangeId = bag.intOr(QStringLiteral("parentFlangeId"), 0);
        ef.edgeIndices = parseEdgeIndices(bag);
        ef.angleDeg = bag.angleOr(QStringLiteral("angleDeg"), 90.0);
        ef.lengthMm = bag.lengthOr(QStringLiteral("lengthMm"), 30.0);
        ef.lengthDatum = parseLengthDatum(bag.stringOr(QStringLiteral("lengthDatum"), QStringLiteral("OuterVirtualSharp")));
        ef.flangePosition = parseFlangePos(bag.stringOr(QStringLiteral("flangePosition"), QStringLiteral("MaterialInside")));
        ef.direction = parseBendDir(bag.stringOr(QStringLiteral("direction"), QStringLiteral("Up")));
        ef.autoMiter = bag.boolOr(QStringLiteral("autoMiter"), true);
        ef.miterGapMm = bag.lengthOr(QStringLiteral("miterGapMm"), part->activeRule.defaultCornerGapMm);
        ef.autoReliefEnabled = bag.boolOr(QStringLiteral("autoReliefEnabled"), true);
        if (bag.contains(QStringLiteral("startInsetMm")) || bag.contains(QStringLiteral("endInsetMm"))) {
            ef.profileEdits.push_back({
                ef.edgeIndices[0],
                bag.lengthOr(QStringLiteral("startInsetMm"), 0.0),
                bag.lengthOr(QStringLiteral("endInsetMm"), 0.0),
                0.0, 0.0
            });
        }
        if (bag.contains(QStringLiteral("forcedReliefDepthMm"))) {
            ef.forcedReliefDepthMm = bag.lengthOr(QStringLiteral("forcedReliefDepthMm"), 0.0);
        }
        EdgeFlangeScanTarget scanTarget;
        const EdgeFlangeScanTarget* scanPtr = nullptr;
        const QString endCond = bag.stringOr(QStringLiteral("endCondition"), QStringLiteral("Blind"));
        if (endCond.compare(QLatin1String("UpToStl"), Qt::CaseInsensitive) == 0) {
            ef.endCondition = EdgeFlangeEndCondition::UpToStl;
            ef.weldGapMm = bag.lengthOr(QStringLiteral("weldGapMm"), 1.0);
            scanTarget.rawMesh = ws.rawScanMesh();
            scanTarget.bvh = ws.scanBvh();
            scanPtr = &scanTarget;
        }

        const EdgeFlangeResult res = EdgeFlangeBuilder::apply(*part, ef, scanPtr, sm.allocateOpId());
        if (!res.valid) { if (errorOut) *errorOut = res.errorCode + QStringLiteral(": ") + res.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.miter_flange")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        MiterFlangeSpec mf;
        mf.parentFlangeId = bag.intOr(QStringLiteral("parentFlangeId"), 0);
        mf.edgeIndices = parseEdgeIndices(bag);
        mf.flangePosition = parseFlangePos(bag.stringOr(QStringLiteral("flangePosition"), QStringLiteral("MaterialInside")));
        mf.direction = parseBendDir(bag.stringOr(QStringLiteral("direction"), QStringLiteral("Up")));
        mf.gapDistanceMm = bag.lengthOr(QStringLiteral("gapDistanceMm"), part->activeRule.defaultCornerGapMm);
        mf.startOffsetMm = bag.lengthOr(QStringLiteral("startOffsetMm"), 0.0);
        mf.endOffsetMm = bag.lengthOr(QStringLiteral("endOffsetMm"), 0.0);
        const auto pts3 = bag.vec3ListOr(QStringLiteral("profilePolyline"));
        for (const auto& v : pts3) mf.profilePolyline2D.push_back({v.x(), v.y()});
        if (mf.profilePolyline2D.size() < 2U) {
            mf.profilePolyline2D = {{0.0, 0.0}, {0.0, bag.lengthOr(QStringLiteral("heightMm"), 25.0)}};
        }
        const MiterFlangeResult r = MiterFlangeBuilder::apply(*part, mf, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.hem")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        HemSpec hs;
        hs.parentFlangeId = bag.intOr(QStringLiteral("parentFlangeId"), 0);
        hs.edgeIndices = parseEdgeIndices(bag);
        hs.lengthMm = bag.lengthOr(QStringLiteral("lengthMm"), 10.0);
        hs.gapMm = bag.lengthOr(QStringLiteral("gapMm"), 1.5);
        hs.angleDeg = bag.angleOr(QStringLiteral("angleDeg"), 180.0);
        hs.radiusMm = bag.lengthOr(QStringLiteral("radiusMm"), 1.5);
        hs.direction = parseBendDir(bag.stringOr(QStringLiteral("direction"), QStringLiteral("Up")));
        hs.miterGapMm = bag.lengthOr(QStringLiteral("miterGapMm"), 0.50);
        const QString hp = bag.stringOr(QStringLiteral("flangePosition"), QStringLiteral("MaterialInside"));
        hs.position = (hp.compare(QLatin1String("BendOutside"), Qt::CaseInsensitive) == 0)
            ? HemPosition::BendOutside : HemPosition::MaterialInside;
        const QString ht = bag.stringOr(QStringLiteral("hemType"), QStringLiteral("Open"));
        if (ht.compare(QLatin1String("Closed"), Qt::CaseInsensitive) == 0) hs.type = HemType::Closed;
        else if (ht.compare(QLatin1String("TearDrop"), Qt::CaseInsensitive) == 0) hs.type = HemType::TearDrop;
        else if (ht.compare(QLatin1String("Rolled"), Qt::CaseInsensitive) == 0) hs.type = HemType::Rolled;
        else hs.type = HemType::Open;
        const HemResult r = HemBuilder::apply(*part, hs, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.jog")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        JogSpec js;
        js.hostFlangeId = bag.intOr(QStringLiteral("hostFlangeId"), 0);
        const double xLine = bag.lengthOr(QStringLiteral("jogLineXLocalMm"), 50.0);
        const double ySpan = bag.lengthOr(QStringLiteral("lineSpanMm"), 60.0);
        js.lineStartLocal2D = {xLine, 0.0};
        js.lineEndLocal2D = {xLine, ySpan};
        js.fixedSidePointLocal2D = {0.5 * xLine, 0.5 * ySpan};
        js.offsetDistanceMm = bag.lengthOr(QStringLiteral("offsetHeightMm"), 12.0);
        js.jogAngleDeg = bag.angleOr(QStringLiteral("angleDeg"), 90.0);
        js.fixProjectedLength = bag.boolOr(QStringLiteral("fixProjectedLength"), true);
        js.direction = parseBendDir(bag.stringOr(QStringLiteral("direction"), QStringLiteral("Up")));
        const QString dm = bag.stringOr(QStringLiteral("dimensionMode"), QStringLiteral("OutsideOffset"));
        if (dm.compare(QLatin1String("InsideOffset"), Qt::CaseInsensitive) == 0) js.dimensionMode = JogOffsetDimension::InsideOffset;
        else if (dm.compare(QLatin1String("OverallDimension"), Qt::CaseInsensitive) == 0) js.dimensionMode = JogOffsetDimension::OverallDimension;
        else js.dimensionMode = JogOffsetDimension::OutsideOffset;
        const JogOrSketchedBendResult r = JogAndSketchedBendBuilder::applyJog(*part, js, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.sketched_bend")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        SketchedBendSpec sb;
        sb.hostFlangeId = bag.intOr(QStringLiteral("hostFlangeId"), 0);
        const double xLine = bag.lengthOr(QStringLiteral("bendLineXLocalMm"), 50.0);
        const double ySpan = bag.lengthOr(QStringLiteral("lineSpanMm"), 60.0);
        sb.fixedSidePointLocal2D = {0.5 * xLine, 0.5 * ySpan};
        SketchedBendLine ln;
        ln.startLocal2D = {xLine, 0.0};
        ln.endLocal2D = {xLine, ySpan};
        ln.bendAngleDeg = bag.angleOr(QStringLiteral("angleDeg"), 45.0);
        ln.direction = parseBendDir(bag.stringOr(QStringLiteral("direction"), QStringLiteral("Up")));
        sb.bendLines.push_back(ln);
        const JogOrSketchedBendResult r = JogAndSketchedBendBuilder::applySketchedBend(*part, sb, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.normal_cut")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        NormalCutSpec ncs;
        ncs.targetBendId = bag.intOr(QStringLiteral("targetBendId"), -1);
        ncs.hostFlangeId = bag.intOr(QStringLiteral("hostFlangeId"), 0);
        ncs.center2D = {bag.lengthOr(QStringLiteral("centerX"), 40.0), bag.lengthOr(QStringLiteral("centerY"), 30.0)};
        ncs.lengthMm = bag.lengthOr(QStringLiteral("lengthMm"), 10.0);
        ncs.widthMm = bag.lengthOr(QStringLiteral("widthMm"), 10.0);
        ncs.circleRadiusMm = bag.lengthOr(QStringLiteral("radiusMm"), 5.0);
        if (bag.boolOr(QStringLiteral("isCircle"), false)) ncs.kind = CutOpeningKind::Circle;
        else if (bag.boolOr(QStringLiteral("isSlot"), false)) ncs.kind = CutOpeningKind::Slot;
        else ncs.kind = CutOpeningKind::Polygon;
        const NormalCutResult r = SheetCutEtchNotchOps::applyNormalCut(*part, ncs, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.bend_notch")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        BendNotchSpec bns;
        const int bid = bag.intOr(QStringLiteral("bendId"), -1);
        bns.collectAllBends = (bid < 0);
        if (bid >= 0) bns.bendIds = {bid};
        const QString nt = bag.stringOr(QStringLiteral("notchType"), QStringLiteral("Triangular"));
        if (nt.compare(QLatin1String("Circular"), Qt::CaseInsensitive) == 0 ||
            nt.compare(QLatin1String("Semicircular"), Qt::CaseInsensitive) == 0) {
            bns.shape = BendNotchShape::Circular;
        } else if (nt.compare(QLatin1String("Rectangular"), Qt::CaseInsensitive) == 0) {
            bns.shape = BendNotchShape::Rectangular;
        } else {
            bns.shape = BendNotchShape::Triangular;
        }
        bns.widthMm = bag.lengthOr(QStringLiteral("widthMm"), 3.0);
        bns.depthMm = bag.lengthOr(QStringLiteral("depthMm"), 2.0);
        const CutEtchOpResult r = SheetCutEtchNotchOps::applyBendNotch(*part, bns, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.laser_etch")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        LaserEtchSpec les;
        les.hostFlangeId = bag.intOr(QStringLiteral("hostFlangeId"), 0);
        les.text = bag.stringOr(QStringLiteral("text"), QStringLiteral("BRK-01"));
        les.originLocal2D = {bag.lengthOr(QStringLiteral("originX"), 20.0), bag.lengthOr(QStringLiteral("originY"), 20.0)};
        les.textHeightMm = bag.lengthOr(QStringLiteral("textHeightMm"), 6.0);
        const CutEtchOpResult r = SheetCutEtchNotchOps::applyLaserEtch(*part, les, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.break_corner")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        BreakCornerSpec bcs;
        bcs.flangeId = bag.intOr(QStringLiteral("flangeId"), 0);
        if (bag.contains(QStringLiteral("vertexIndex"))) bcs.vertexIndices = {bag.intOr(QStringLiteral("vertexIndex"), 0)};
        bcs.distanceOrRadiusMm = bag.lengthOr(QStringLiteral("distanceMm"), 5.0);
        bcs.mode = bag.boolOr(QStringLiteral("isFillet"), false) ? BreakCornerMode::Fillet : BreakCornerMode::Chamfer;
        const CornerOpResult r = SheetCornerReliefOps::applyBreakCorner(*part, bcs, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.closed_corner")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        ClosedCornerSpec ccs;
        ccs.flangeAId = bag.intOr(QStringLiteral("flangeAId"), 1);
        ccs.flangeBId = bag.intOr(QStringLiteral("flangeBId"), 2);
        ccs.gapDistanceMm = bag.lengthOr(QStringLiteral("gapDistanceMm"), 0.50);
        ccs.overlapRatio = bag.lengthOr(QStringLiteral("overlapRatio"), 1.0);
        const QString mStr = bag.stringOr(QStringLiteral("mode"), QStringLiteral("Butt"));
        if (mStr.compare(QLatin1String("Overlap"), Qt::CaseInsensitive) == 0) ccs.mode = ClosedCornerMode::Overlap;
        else if (mStr.compare(QLatin1String("Underlap"), Qt::CaseInsensitive) == 0) ccs.mode = ClosedCornerMode::Underlap;
        else ccs.mode = ClosedCornerMode::Butt;
        const CornerOpResult r = SheetCornerReliefOps::applyClosedCorner(*part, ccs, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.welded_corner")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        WeldedCornerSpec wcs;
        wcs.flangeAId = bag.intOr(QStringLiteral("flangeAId"), 1);
        wcs.flangeBId = bag.intOr(QStringLiteral("flangeBId"), 2);
        wcs.weldRadiusMm = bag.lengthOr(QStringLiteral("weldRadiusMm"), 2.0);
        wcs.stopAtBend = bag.boolOr(QStringLiteral("stopAtBend"), true);
        const CornerOpResult r = SheetCornerReliefOps::applyWeldedCorner(*part, wcs, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.corner_relief")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        CornerReliefSpec crs;
        crs.flangeAId = bag.intOr(QStringLiteral("flangeAId"), 1);
        crs.flangeBId = bag.intOr(QStringLiteral("flangeBId"), 2);
        crs.diameterOrWidthMm = bag.lengthOr(QStringLiteral("diameterOrWidthMm"), 4.5);
        crs.depthMm = bag.lengthOr(QStringLiteral("depthMm"), 4.5);
        const QString kStr = bag.stringOr(QStringLiteral("kind"), QStringLiteral("BendBulgeRelief"));
        if (kStr.compare(QLatin1String("Rectangular"), Qt::CaseInsensitive) == 0) crs.kind = CornerReliefKind::Rectangular;
        else if (kStr.compare(QLatin1String("Circular"), Qt::CaseInsensitive) == 0) crs.kind = CornerReliefKind::Circular;
        else if (kStr.compare(QLatin1String("Obround"), Qt::CaseInsensitive) == 0) crs.kind = CornerReliefKind::Obround;
        else crs.kind = CornerReliefKind::BendBulgeRelief;
        const CornerOpResult r = SheetCornerReliefOps::applyCornerRelief(*part, crs, sm.allocateOpId());
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.tab_and_slot")) {
        SheetMetalPart* tabPart = resolveTargetPart(sm, bag, errorOut);
        if (!tabPart) return false;
        SheetTabAndSlotSpec ts;
        ts.tabFlangeId = bag.intOr(QStringLiteral("tabFlangeId"), 0);
        ts.tabEdgeIndex = bag.intOr(QStringLiteral("tabEdgeIndex"), 0);
        ts.instanceCount = bag.intOr(QStringLiteral("instanceCount"), 3);
        ts.startOffsetMm = bag.lengthOr(QStringLiteral("startOffsetMm"), 10.0);
        ts.endOffsetMm = bag.lengthOr(QStringLiteral("endOffsetMm"), 10.0);
        ts.tabLengthMm = bag.lengthOr(QStringLiteral("tabLengthMm"), 15.0);
        ts.tabHeightMm = bag.lengthOr(QStringLiteral("tabHeightMm"), 3.0);
        ts.slotClearanceMm = bag.lengthOr(QStringLiteral("slotClearanceMm"), 0.10);
        const int tubeMemberId = parsePrefixedRefId(bag, QStringLiteral("targetTubeMemberId"), "T", -1);
        SheetTabAndSlotResult r;
        if (tubeMemberId > 0) {
            r = SheetTabAndSlotBridge::applySheetToTube(*tabPart, ws.tubeAssembly(), tubeMemberId, ts, sm.allocateOpId());
        } else {
            const int slotPartId = parsePrefixedRefId(bag, QStringLiteral("slotPartId"), "SM", -1);
            SheetMetalPart* slotPart = sm.findPartById(slotPartId);
            if (!slotPart) { if (errorOut) *errorOut = QStringLiteral("ERR_SM_SLOT_PART_NOT_FOUND"); return false; }
            r = SheetTabAndSlotBridge::applySheetToSheet(
                *tabPart, *slotPart, bag.intOr(QStringLiteral("slotHostFlangeId"), 0), ts, sm.allocateOpId());
        }
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.edit_bend")) {
        SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        InlineBendEditSpec ed;
        ed.bendId = bag.intOr(QStringLiteral("bendId"), 1);
        if (bag.contains(QStringLiteral("insideRadiusMm"))) ed.insideRadiusMm = bag.lengthOr(QStringLiteral("insideRadiusMm"), 2.0);
        if (bag.contains(QStringLiteral("kFactor"))) ed.kFactor = bag.lengthOr(QStringLiteral("kFactor"), 0.42);
        if (bag.contains(QStringLiteral("sequenceOrder"))) ed.sequenceOrder = bag.intOr(QStringLiteral("sequenceOrder"), 1);
        const InlineBendEditResult r = FlatPatternEngine::editBendInline(*part, ed);
        if (!r.ok) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.unfold_step")) {
        const QString stepPath = bag.stringOr(QStringLiteral("stepFilePath"));
        StepUnfoldOptions uo;
        uo.fallbackRule = sm.ruleCatalog().activeRule();
        const StepUnfoldResult r = BendGraphUnfolder::recognizeAndUnfoldStepFile(stepPath, uo);
        if (!r.valid) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        SheetMetalPart rec = r.recognizedPart;
        rec.id = sm.allocatePartId();
        sm.addPart(std::move(rec));
        bag.setInt(QStringLiteral("assignedPartId"), sm.parts().back().id);
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.export_dxf")) {
        const SheetMetalPart* part = resolveTargetPart(sm, bag, errorOut);
        if (!part) return false;
        SheetMetalDxfOptions dOpts;
        dOpts.forceExportOnSelfIntersection = bag.boolOr(QStringLiteral("forceExport"), false);
        const QString outPath = bag.stringOr(QStringLiteral("outputPath")).trimmed();
#if defined(__EMSCRIPTEN__)
        const SheetMetalDxfResult r = SheetMetalDxfExporter::exportPartToDxfBytes(*part, dOpts);
#else
        const SheetMetalDxfResult r = outPath.isEmpty()
            ? SheetMetalDxfExporter::exportPartToDxfBytes(*part, dOpts)
            : SheetMetalDxfExporter::exportPartToDxfFile(*part, outPath, dOpts);
#endif
        if (!r.ok) { if (errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage; return false; }
        return true;
    }

    if (errorOut) *errorOut = QStringLiteral("Unsupported sheet metal domain op '%1'").arg(domainTypeId);
    return false;
}

} // namespace TubeCAD::Workspace::detail
