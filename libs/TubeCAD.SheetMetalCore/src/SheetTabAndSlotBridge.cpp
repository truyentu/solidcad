// libs/TubeCAD.SheetMetalCore/src/SheetTabAndSlotBridge.cpp
// Layer 2 Unified Tab & Slot Kernel: Sheet-to-Sheet & Sheet-to-Tube Round/SHS/RHS (UP-06, GB-SM-11).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepCheck_Analyzer.hxx>
#include <BRep_Tool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::SheetMetalCore {

namespace {

SheetTabAndSlotResult failTs(const QString& code, const QString& msg) {
    SheetTabAndSlotResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

std::vector<double> computeTabCenterStations(double edgeLen, const SheetTabAndSlotSpec& spec, QString* errOut) {
    std::vector<double> stations;
    const double usableStart = spec.startOffsetMm + 0.5 * spec.tabLengthMm;
    const double usableEnd = edgeLen - spec.endOffsetMm - 0.5 * spec.tabLengthMm;
    if (usableEnd + 1e-6 < usableStart) {
        if (errOut) *errOut = QStringLiteral("ERR_TAB_EDGE_TOO_SHORT");
        return stations;
    }

    if (spec.spacingMode == TabSpacingMode::CenterAlign) {
        stations.push_back(0.5 * edgeLen);
    } else if (spec.spacingMode == TabSpacingMode::SpacingLength) {
        if (spec.spacingLengthMm <= spec.tabLengthMm + 0.5) {
            if (errOut) *errOut = QStringLiteral("ERR_TAB_SPACING_OVERLAP");
            return stations;
        }
        for (double s = usableStart; s <= usableEnd + 1e-6; s += spec.spacingLengthMm) {
            stations.push_back(s);
        }
    } else {
        const int count = std::max(1, spec.instanceCount);
        if (count == 1) {
            stations.push_back(0.5 * (usableStart + usableEnd));
        } else {
            const double span = usableEnd - usableStart;
            const double step = span / static_cast<double>(count - 1);
            if (step < spec.tabLengthMm + 0.5) {
                if (errOut) *errOut = QStringLiteral("ERR_TAB_SPACING_OVERLAP");
                return stations;
            }
            for (int i = 0; i < count; ++i) {
                stations.push_back(usableStart + step * static_cast<double>(i));
            }
        }
    }

    // Apply 1-based skipInstances filter
    std::vector<double> filtered;
    for (size_t i = 0; i < stations.size(); ++i) {
        const int idx1 = static_cast<int>(i + 1U);
        if (std::find(spec.skipInstances.begin(), spec.skipInstances.end(), idx1) == spec.skipInstances.end()) {
            filtered.push_back(stations[i]);
        }
    }
    return filtered;
}

bool validateCommonTabSpec(const SheetMetalPart& tabPart,
                           const SheetTabAndSlotSpec& spec,
                           const FlangeFaceNode*& outFlange,
                           Vec2& outP0, Vec2& outP1, Vec2& outTan, Vec2& outOut, double& outEdgeLen,
                           QString& outErrCode, QString& outErrMsg) {
    if (tabPart.foldedShape.IsNull()) {
        outErrCode = QStringLiteral("ERR_SM_EMPTY_PART");
        outErrMsg = QStringLiteral("Tab sheet metal part has null B-Rep shape");
        return false;
    }
    if (!std::isfinite(spec.tabLengthMm) || spec.tabLengthMm <= 1.0 ||
        !std::isfinite(spec.tabHeightMm) || spec.tabHeightMm <= 0.5 ||
        !std::isfinite(spec.slotClearanceMm) || spec.slotClearanceMm < 0.0 || spec.slotClearanceMm > 0.5) {
        outErrCode = QStringLiteral("ERR_INVALID_TAB_PARAMS");
        outErrMsg = QStringLiteral("Tab length/height/clearance out of physical bounds");
        return false;
    }
    outFlange = tabPart.findFlangeById(spec.tabFlangeId);
    if (!outFlange || !detail::getPolygonEdgeFrame(outFlange->outerPolygon2D, spec.tabEdgeIndex,
                                                   outP0, outP1, outTan, outOut, outEdgeLen)) {
        outErrCode = QStringLiteral("ERR_INVALID_TAB_EDGE");
        outErrMsg = QStringLiteral("Selected tab flange or edge index is invalid");
        return false;
    }

    // Reject tab placement on a bend attachment edge (both child bend edge AND parent bend edge!)
    const Vec2 edgeMid = detail::vMul(0.5, detail::vAdd(outP0, outP1));
    for (const auto& b : tabPart.bendTree) {
        if (b.edgeState == BendEdgeState::Rip) continue;
        if (b.childFlangeId == outFlange->id) {
            if (std::abs(outP0.x) < 1e-3 && std::abs(outP1.x) < 1e-3) {
                outErrCode = QStringLiteral("ERR_TAB_IN_BEND_ZONE");
                outErrMsg = QStringLiteral("Tab cannot be placed directly on a child bend edge");
                return false;
            }
        }
        if (b.parentFlangeId == outFlange->id) {
            if (const FlangeFaceNode* cf = tabPart.findFlangeById(b.childFlangeId)) {
                const Vec2 bOut = detail::vNorm(cf->attachOutwardParent2D);
                const Vec2 bTan0 = detail::vSub(cf->attachStartParent2D, detail::vMul(cf->parentSetbackMm, bOut));
                const Vec2 bTan1 = detail::vSub(cf->attachEndParent2D, detail::vMul(cf->parentSetbackMm, bOut));
                if (detail::vDot(outOut, bOut) > 0.98 &&
                    detail::pointToSegmentDist2D(edgeMid, bTan0, bTan1) < 0.5) {
                    outErrCode = QStringLiteral("ERR_TAB_IN_BEND_ZONE");
                    outErrMsg = QStringLiteral("Tab cannot be placed on a parent edge occupied by a bend");
                    return false;
                }
            }
        }
    }
    return true;
}

double measureShapeSpanAlongDir(const TopoDS_Shape& shape, const Geometry::Vector3& dir) {
    if (shape.IsNull()) return 0.0;
    const Geometry::Vector3 u = dir.normalized();
    double lo = std::numeric_limits<double>::max();
    double hi = std::numeric_limits<double>::lowest();
    for (TopExp_Explorer ve(shape, TopAbs_VERTEX); ve.More(); ve.Next()) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(ve.Current()));
        const double v = p.X() * u.x() + p.Y() * u.y() + p.Z() * u.z();
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    return (lo <= hi) ? (hi - lo) : 0.0;
}

} // namespace

SheetTabAndSlotResult SheetTabAndSlotBridge::applySheetToTube(SheetMetalPart& tabPart,
                                                              TubeCore::TubeFrameAssembly& tubeAssembly,
                                                              int targetTubeMemberId,
                                                              const SheetTabAndSlotSpec& spec,
                                                              int sourceOpId) {
    const FlangeFaceNode* tabFlange = nullptr;
    Vec2 p0, p1, eTan, eOut;
    double edgeLen = 0.0;
    QString errCode, errMsg;
    if (!validateCommonTabSpec(tabPart, spec, tabFlange, p0, p1, eTan, eOut, edgeLen, errCode, errMsg)) {
        return failTs(errCode, errMsg);
    }

    TubeCore::TubeFrameMember* tube = tubeAssembly.member(targetTubeMemberId);
    if (!tube || tube->activeShape().IsNull()) {
        return failTs(QStringLiteral("ERR_UNKNOWN_TUBE_MEMBER"),
                      QStringLiteral("Target tube member not found or has null shape"));
    }

    QString stErr;
    const std::vector<double> stations = computeTabCenterStations(edgeLen, spec, &stErr);
    if (stations.empty()) {
        return failTs(stErr.isEmpty() ? QStringLiteral("ERR_NO_TABS") : stErr,
                      QStringLiteral("Failed generating tab placement stations"));
    }

    const SheetMetalPart tabBackup = tabPart;
    const double T = tabPart.activeRule.thicknessMm;
    const Geometry::Plane pl = tabFlange->localPlane;
    const Geometry::Vector3 nFlange = pl.normal().normalized();

    const Geometry::Point3 p0W = pl.toWorld3D(p0.x, p0.y);
    const Geometry::Point3 p1W = pl.toWorld3D(p1.x, p1.y);
    const Geometry::Vector3 tanW = (p1W - p0W).normalized();
    const Geometry::Vector3 outW = (pl.toWorld3D(p0.x + eOut.x, p0.y + eOut.y) - p0W).normalized();

    TopoDS_Shape curPlate = tabPart.foldedShape;
    TopoDS_Shape curTube = tube->activeShape();
    double minClr = std::numeric_limits<double>::infinity();
    double measTabLen = spec.tabLengthMm;
    double measTabHt = spec.tabHeightMm;
    double measSlotLen = spec.tabLengthMm + 2.0 * spec.slotClearanceMm;
    double measSlotWid = T + 2.0 * spec.slotClearanceMm;
    std::vector<int> slotCutIds;
    std::vector<TabProtrusion2D> addedTabs2D;

    for (size_t idx = 0; idx < stations.size(); ++idx) {
        const double s = stations[idx];
        const Vec2 c2D = detail::vAdd(p0, detail::vMul(s, eTan));
        const Geometry::Point3 cWorldMid = pl.toWorld3D(c2D.x, c2D.y) + nFlange * (0.5 * T);

        TubeCore::TabAndSlotRequest req;
        req.contactPoint = Eigen::Vector3d(cWorldMid.x(), cWorldMid.y(), cWorldMid.z());
        req.tabProtrudeDir = Eigen::Vector3d(outW.x(), outW.y(), outW.z());
        req.tabWidthDir = Eigen::Vector3d(tanW.x(), tanW.y(), tanW.z());
        req.tabWidthMm = spec.tabLengthMm;
        req.tabDepthMm = spec.tabHeightMm;
        req.plateThicknessMm = T;
        req.fitClearanceMm = spec.slotClearanceMm;

        const TubeCore::TabAndSlotResult tr = TubeCore::TabAndSlotBuilder::applyTabAndSlot(curPlate, curTube, req);
        if (!tr.success) {
            tabPart = tabBackup;
            return failTs(tr.errorCode, tr.message);
        }

        curPlate = tr.tabbedPlateShape;
        curTube = tr.slottedReceiverShape;
        minClr = std::min({minClr, tr.measuredClearanceWidthMm, tr.measuredClearanceThicknessMm});
        if (!tr.tabToolShape.IsNull()) {
            measTabLen = measureShapeSpanAlongDir(tr.tabToolShape, tanW);
            const double rawTabH = measureShapeSpanAlongDir(tr.tabToolShape, outW);
            if (rawTabH > 0.0) measTabHt = std::min(rawTabH, spec.tabHeightMm);
        }
        if (!tr.slotToolShape.IsNull()) {
            measSlotLen = measureShapeSpanAlongDir(tr.slotToolShape, tanW);
            measSlotWid = measureShapeSpanAlongDir(tr.slotToolShape, nFlange);
        }

        // Sync slot cutter into TubeFrameAssembly::slotCuts() for parametric replay & Laser STEP export!
        TubeCore::TubeSlotCutSpec sc;
        sc.targetMemberId = targetTubeMemberId;
        sc.label = QStringLiteral("SM_TabSlot_%1_%2").arg(tabPart.name).arg(idx + 1U);
        sc.slotToolShape = tr.slotToolShape;
        sc.valid = true;
        slotCutIds.push_back(tubeAssembly.addSlotCut(sc));

        // Record exact 2D flat tab protrusion on tabFlange for DXF CUT_OUTER
        TabProtrusion2D tab2d;
        tab2d.sourceOpId = sourceOpId;
        tab2d.hostFlangeId = tabFlange->id;
        tab2d.edgeIndex = spec.tabEdgeIndex;
        tab2d.edgeStartLocal2D = detail::vSub(c2D, detail::vMul(0.5 * spec.tabLengthMm, eTan));
        tab2d.edgeEndLocal2D = detail::vAdd(c2D, detail::vMul(0.5 * spec.tabLengthMm, eTan));
        tab2d.outwardDirLocal2D = eOut;
        tab2d.tabLengthMm = spec.tabLengthMm;
        tab2d.tabHeightMm = spec.tabHeightMm;
        tab2d.centerAlongEdgeMm = s;
        tab2d.tabPolyLocal2D = detail::ensureCCW({
            tab2d.edgeStartLocal2D,
            tab2d.edgeEndLocal2D,
            detail::vAdd(tab2d.edgeEndLocal2D, detail::vMul(spec.tabHeightMm, eOut)),
            detail::vAdd(tab2d.edgeStartLocal2D, detail::vMul(spec.tabHeightMm, eOut))
        });
        addedTabs2D.push_back(std::move(tab2d));
    }

    tabPart.foldedShape = curPlate;
    FlangeFaceNode* mutFlange = tabPart.findFlangeById(spec.tabFlangeId);
    for (auto& t2 : addedTabs2D) mutFlange->tabs2D.push_back(std::move(t2));
    tubeAssembly.setNotchedShape(targetTubeMemberId, curTube);

    SheetTabAndSlotResult res;
    res.valid = true;
    res.tabbedSheetShape = curPlate;
    res.slottedReceiverShape = curTube;
    res.createdTabCount = static_cast<int>(stations.size());
    res.measuredTabLengthMm = measTabLen;
    res.measuredTabHeightMm = measTabHt;
    res.measuredSlotLengthMm = measSlotLen;
    res.measuredSlotWidthMm = measSlotWid;
    res.minClearanceMm = std::isfinite(minClr) ? minClr : spec.slotClearanceMm;
    res.addedTubeSlotCutIds = std::move(slotCutIds);
    return res;
}

SheetTabAndSlotResult SheetTabAndSlotBridge::applySheetToSheet(SheetMetalPart& tabPart,
                                                               SheetMetalPart& slotPart,
                                                               int slotHostFlangeId,
                                                               const SheetTabAndSlotSpec& spec,
                                                               int sourceOpId) {
    const FlangeFaceNode* tabFlange = nullptr;
    Vec2 p0, p1, eTan, eOut;
    double edgeLen = 0.0;
    QString errCode, errMsg;
    if (!validateCommonTabSpec(tabPart, spec, tabFlange, p0, p1, eTan, eOut, edgeLen, errCode, errMsg)) {
        return failTs(errCode, errMsg);
    }

    FlangeFaceNode* slotFlange = slotPart.findFlangeById(slotHostFlangeId);
    if (!slotFlange || slotPart.foldedShape.IsNull()) {
        return failTs(QStringLiteral("ERR_INVALID_SLOT_FLANGE"),
                      QStringLiteral("Receiver sheet flange not found or null B-Rep"));
    }

    QString stErr;
    const std::vector<double> stations = computeTabCenterStations(edgeLen, spec, &stErr);
    if (stations.empty()) {
        return failTs(stErr.isEmpty() ? QStringLiteral("ERR_NO_TABS") : stErr,
                      QStringLiteral("Failed generating Sheet-to-Sheet tab stations"));
    }

    const SheetMetalPart tabBackup = tabPart;
    const SheetMetalPart slotBackup = slotPart;
    const double T = tabPart.activeRule.thicknessMm;
    const Geometry::Plane pl = tabFlange->localPlane;
    const Geometry::Vector3 nFlange = pl.normal().normalized();
    const Geometry::Point3 p0W = pl.toWorld3D(p0.x, p0.y);
    const Geometry::Vector3 tanW = (pl.toWorld3D(p1.x, p1.y) - p0W).normalized();
    const Geometry::Vector3 outW = (pl.toWorld3D(p0.x + eOut.x, p0.y + eOut.y) - p0W).normalized();

    TopoDS_Shape curPlate = tabPart.foldedShape;
    TopoDS_Shape curReceiver = slotPart.foldedShape;
    double minClr = std::numeric_limits<double>::infinity();
    double measTabLen = spec.tabLengthMm;
    double measTabHt = spec.tabHeightMm;
    double measSlotLen = spec.tabLengthMm + 2.0 * spec.slotClearanceMm;
    double measSlotWid = T + 2.0 * spec.slotClearanceMm;
    std::vector<TabProtrusion2D> addedTabs2D;
    std::vector<CutOpening2D> addedSlots2D;

    const double slotLen = spec.tabLengthMm + 2.0 * spec.slotClearanceMm;
    const double slotWid = T + 2.0 * spec.slotClearanceMm;

    for (double s : stations) {
        const Vec2 c2D = detail::vAdd(p0, detail::vMul(s, eTan));
        const Geometry::Point3 cWorldMid = pl.toWorld3D(c2D.x, c2D.y) + nFlange * (0.5 * T);

        TubeCore::TabAndSlotRequest req;
        req.contactPoint = Eigen::Vector3d(cWorldMid.x(), cWorldMid.y(), cWorldMid.z());
        req.tabProtrudeDir = Eigen::Vector3d(outW.x(), outW.y(), outW.z());
        req.tabWidthDir = Eigen::Vector3d(tanW.x(), tanW.y(), tanW.z());
        req.tabWidthMm = spec.tabLengthMm;
        req.tabDepthMm = spec.tabHeightMm;
        req.plateThicknessMm = T;
        req.fitClearanceMm = spec.slotClearanceMm;

        const TubeCore::TabAndSlotResult tr = TubeCore::TabAndSlotBuilder::applyTabAndSlot(curPlate, curReceiver, req);
        if (!tr.success) {
            tabPart = tabBackup;
            slotPart = slotBackup;
            return failTs(tr.errorCode, tr.message);
        }
        curPlate = tr.tabbedPlateShape;
        curReceiver = tr.slottedReceiverShape;
        minClr = std::min({minClr, tr.measuredClearanceWidthMm, tr.measuredClearanceThicknessMm});
        if (!tr.tabToolShape.IsNull()) {
            measTabLen = measureShapeSpanAlongDir(tr.tabToolShape, tanW);
            const double rawTabH = measureShapeSpanAlongDir(tr.tabToolShape, outW);
            if (rawTabH > 0.0) measTabHt = std::min(rawTabH, spec.tabHeightMm);
        }
        if (!tr.slotToolShape.IsNull()) {
            measSlotLen = measureShapeSpanAlongDir(tr.slotToolShape, tanW);
            measSlotWid = measureShapeSpanAlongDir(tr.slotToolShape, nFlange);
        }

        TabProtrusion2D tab2d;
        tab2d.sourceOpId = sourceOpId;
        tab2d.hostFlangeId = tabFlange->id;
        tab2d.edgeIndex = spec.tabEdgeIndex;
        tab2d.edgeStartLocal2D = detail::vSub(c2D, detail::vMul(0.5 * spec.tabLengthMm, eTan));
        tab2d.edgeEndLocal2D = detail::vAdd(c2D, detail::vMul(0.5 * spec.tabLengthMm, eTan));
        tab2d.outwardDirLocal2D = eOut;
        tab2d.tabLengthMm = spec.tabLengthMm;
        tab2d.tabHeightMm = spec.tabHeightMm;
        tab2d.centerAlongEdgeMm = s;
        tab2d.tabPolyLocal2D = detail::ensureCCW({
            tab2d.edgeStartLocal2D,
            tab2d.edgeEndLocal2D,
            detail::vAdd(tab2d.edgeEndLocal2D, detail::vMul(spec.tabHeightMm, eOut)),
            detail::vAdd(tab2d.edgeStartLocal2D, detail::vMul(spec.tabHeightMm, eOut))
        });
        addedTabs2D.push_back(std::move(tab2d));

        // Project slot rectangle onto slotFlange's local 2D plane for Flat DXF CUT_INNER
        const auto [su, sv] = slotFlange->localPlane.toLocal2D(cWorldMid);
        const auto [su1, sv1] = slotFlange->localPlane.toLocal2D(cWorldMid + tanW);
        const double angRad = std::atan2(sv1 - sv, su1 - su);
        const Vec2 dirL{std::cos(angRad), std::sin(angRad)};
        const Vec2 dirW{-dirL.y, dirL.x};
        const Vec2 sc2D{su, sv};

        CutOpening2D slotOp;
        slotOp.id = static_cast<int>(slotFlange->openings2D.size() + addedSlots2D.size() + 1U);
        slotOp.sourceOpId = sourceOpId;
        slotOp.kind = CutOpeningKind::Slot;
        slotOp.center = sc2D;
        slotOp.lengthMm = slotLen;
        slotOp.widthMm = slotWid;
        slotOp.angleRad = angRad;
        slotOp.contourCW = detail::ensureCW({
            detail::vAdd(sc2D, detail::vAdd(detail::vMul(-0.5 * slotLen, dirL), detail::vMul(-0.5 * slotWid, dirW))),
            detail::vAdd(sc2D, detail::vAdd(detail::vMul(0.5 * slotLen, dirL), detail::vMul(-0.5 * slotWid, dirW))),
            detail::vAdd(sc2D, detail::vAdd(detail::vMul(0.5 * slotLen, dirL), detail::vMul(0.5 * slotWid, dirW))),
            detail::vAdd(sc2D, detail::vAdd(detail::vMul(-0.5 * slotLen, dirL), detail::vMul(0.5 * slotWid, dirW)))
        });
        addedSlots2D.push_back(std::move(slotOp));
    }

    tabPart.foldedShape = curPlate;
    slotPart.foldedShape = curReceiver;
    FlangeFaceNode* mutTabF = tabPart.findFlangeById(spec.tabFlangeId);
    for (auto& t2 : addedTabs2D) mutTabF->tabs2D.push_back(std::move(t2));
    for (auto& s2 : addedSlots2D) slotFlange->openings2D.push_back(std::move(s2));

    SheetTabAndSlotResult res;
    res.valid = true;
    res.tabbedSheetShape = curPlate;
    res.slottedReceiverShape = curReceiver;
    res.createdTabCount = static_cast<int>(stations.size());
    res.measuredTabLengthMm = measTabLen;
    res.measuredTabHeightMm = measTabHt;
    res.measuredSlotLengthMm = measSlotLen;
    res.measuredSlotWidthMm = measSlotWid;
    res.minClearanceMm = std::isfinite(minClr) ? minClr : spec.slotClearanceMm;
    return res;
}

} // namespace TubeCAD::SheetMetalCore
