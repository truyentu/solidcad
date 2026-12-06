// libs/TubeCAD.TubeCore/src/TabAndSlotAutoFrame.cpp
#include <TubeCAD/TubeCore/TabAndSlotAutoFrame.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include "TubeFabGeomHelpers.h"

#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::TubeCore {

namespace {

constexpr double kBoolFuzzy = 1e-4;

Eigen::Vector3d shapeCentroid(const TopoDS_Shape& shape)
{
    try {
        GProp_GProps props;
        BRepGProp::VolumeProperties(shape, props);
        const gp_Pnt c = props.CentreOfMass();
        return Eigen::Vector3d(c.X(), c.Y(), c.Z());
    } catch (...) {
        return Eigen::Vector3d::Zero();
    }
}

bool largestPlanarFaceNormal(const TopoDS_Shape& shape, Eigen::Vector3d& outNormal)
{
    double bestArea = -1.0;
    try {
        for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
            const TopoDS_Face f = TopoDS::Face(exp.Current());
            BRepAdaptor_Surface surf(f);
            if (surf.GetType() != GeomAbs_Plane) continue;
            GProp_GProps props;
            BRepGProp::SurfaceProperties(f, props);
            const double area = std::abs(props.Mass());
            if (area > bestArea) {
                bestArea = area;
                const gp_Dir d = surf.Plane().Axis().Direction();
                outNormal = Eigen::Vector3d(d.X(), d.Y(), d.Z()).normalized();
            }
        }
    } catch (...) {}
    return bestArea > 1e-4;
}

} // namespace

TabAndSlotMultiResult TabAndSlotAutoFrame::buildAutoTabAndSlots(
    const TopoDS_Shape& plateShape,
    const TopoDS_Shape& receiverShape,
    const TabAndSlotAutoSpec& spec,
    const Eigen::Vector3d* optHintPoint)
{
    TabAndSlotMultiResult res;
    auto fail = [&](const QString& code, const QString& msg) {
        res.success = false; res.errorCode = code; res.message = msg;
        return res;
    };

    if (plateShape.IsNull() || receiverShape.IsNull()) {
        return fail(QStringLiteral("ERR_NULL_SHAPE"), QStringLiteral("Both Tab Plate and Slot Receiver solids are required."));
    }
    if (spec.tabCount < 1 || spec.tabCount > 6 || spec.tabWidthMm <= 2.0 ||
        spec.tabDepthMm <= 0.5 || spec.fitClearanceMm < 0.0 || spec.fitClearanceMm > 0.5) {
        return fail(QStringLiteral("ERR_INVALID_PARAMS"), QStringLiteral("Tab count (1..6), width, depth, or clearance out of range."));
    }

    // 1. Infer plate thickness & normal
    double plateThick = 4.0;
    Model::FlatPlateMetrics pm;
    if (Model::FlatPlateDxfExporter::analyzeFlatPlateShape(plateShape, pm) && pm.isFlatPlate && pm.thicknessMm > 0.4) {
        plateThick = pm.thicknessMm;
    } else {
        Bnd_Box bb;
        BRepBndLib::Add(plateShape, bb);
        if (!bb.IsVoid()) {
            double x0, y0, z0, x1, y1, z1;
            bb.Get(x0, y0, z0, x1, y1, z1);
            plateThick = std::max(1.0, std::min({x1 - x0, y1 - y0, z1 - z0}));
        }
    }
    res.plateThicknessMm = plateThick;

    Eigen::Vector3d plateNormal = Eigen::Vector3d::UnitZ();
    largestPlanarFaceNormal(plateShape, plateNormal);

    // 2. Find closest contact between plate and receiver via BRepExtrema
    Eigen::Vector3d pPlate = Eigen::Vector3d::Zero(), pRecv = Eigen::Vector3d::Zero();
    double minDist = std::numeric_limits<double>::infinity();
    try {
        BRepExtrema_DistShapeShape ext(plateShape, receiverShape);
        if (!ext.IsDone() || ext.NbSolution() <= 0) {
            return fail(QStringLiteral("ERR_NO_CONTACT"), QStringLiteral("Could not determine contact zone between plate and receiver."));
        }
        minDist = ext.Value();
        int bestSol = 1;
        if (optHintPoint && optHintPoint->allFinite() && ext.NbSolution() > 1) {
            double bestH = std::numeric_limits<double>::infinity();
            for (int k = 1; k <= ext.NbSolution(); ++k) {
                const gp_Pnt gp = ext.PointOnShape1(k);
                const double dh = (Eigen::Vector3d(gp.X(), gp.Y(), gp.Z()) - *optHintPoint).norm();
                if (dh < bestH) { bestH = dh; bestSol = k; }
            }
        }
        const gp_Pnt g1 = ext.PointOnShape1(bestSol);
        const gp_Pnt g2 = ext.PointOnShape2(bestSol);
        pPlate = Eigen::Vector3d(g1.X(), g1.Y(), g1.Z());
        pRecv = Eigen::Vector3d(g2.X(), g2.Y(), g2.Z());
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("ERR_OCCT_EXTREMA"), QString::fromLatin1(ex.GetMessageString()));
    }
    if (minDist > 25.0) {
        return fail(QStringLiteral("ERR_TOO_FAR"),
                    QStringLiteral("Tab Plate and Slot Receiver are %1 mm apart (max 25 mm).").arg(minDist, 0, 'f', 1));
    }

    // 3. Build orthonormal contact frame (protrudeDir into receiver, widthDir along plate edge, tHat = plateNormal)
    Eigen::Vector3d pDir = pRecv - pPlate;
    if (pDir.norm() < 1e-3) {
        pDir = shapeCentroid(receiverShape) - shapeCentroid(plateShape);
    }
    pDir = pDir - pDir.dot(plateNormal) * plateNormal;
    if (pDir.norm() < 1e-4) {
        const Eigen::Vector3d ref = (std::abs(plateNormal.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
        pDir = (ref - ref.dot(plateNormal) * plateNormal);
    }
    pDir.normalize();
    const Eigen::Vector3d wDir = plateNormal.cross(pDir).normalized();
    const Eigen::Vector3d tHat = pDir.cross(wDir).normalized();

    // 4. Measure available contact edge span along wDir from plate vertices near contact line
    double minW = std::numeric_limits<double>::infinity();
    double maxW = -minW;
    double maxP = -std::numeric_limits<double>::infinity();
    std::vector<Eigen::Vector3d> plateVerts;
    for (TopExp_Explorer vExp(plateShape, TopAbs_VERTEX); vExp.More(); vExp.Next()) {
        const gp_Pnt gp = BRep_Tool::Pnt(TopoDS::Vertex(vExp.Current()));
        const Eigen::Vector3d v(gp.X(), gp.Y(), gp.Z());
        plateVerts.push_back(v);
        maxP = std::max(maxP, (v - pPlate).dot(pDir));
    }
    double sumT = 0.0;
    int cntT = 0;
    for (const auto& v : plateVerts) {
        const double pv = (v - pPlate).dot(pDir);
        if (pv >= maxP - 2.0) {
            const double wv = (v - pPlate).dot(wDir);
            minW = std::min(minW, wv);
            maxW = std::max(maxW, wv);
            sumT += (v - pPlate).dot(tHat);
            ++cntT;
        }
    }
    if (!std::isfinite(minW) || !std::isfinite(maxW) || (maxW - minW) < spec.tabWidthMm) {
        minW = -0.5 * spec.tabWidthMm;
        maxW = 0.5 * spec.tabWidthMm;
    }
    const double midT = (cntT > 0) ? (sumT / static_cast<double>(cntT)) : 0.0;
    const Eigen::Vector3d edgeMidPlate = pPlate + maxP * pDir + 0.5 * (minW + maxW) * wDir + midT * tHat;
    const double edgeSpan = maxW - minW;

    // 5. Distribute 1..N tabs evenly along [minW + inset, maxW - inset]
    const double inset = std::clamp(spec.endInsetMm, 0.0, std::max(0.0, 0.45 * (edgeSpan - spec.tabWidthMm)));
    const double usable = std::max(0.0, edgeSpan - 2.0 * inset - spec.tabWidthMm);
    const int nTabs = std::clamp(spec.tabCount, 1, 6);
    std::vector<double> wOffsets;
    if (nTabs == 1 || usable < 1.0) {
        wOffsets.push_back(0.0);
    } else {
        for (int i = 0; i < nTabs; ++i) {
            const double frac = static_cast<double>(i) / static_cast<double>(nTabs - 1);
            wOffsets.push_back(-0.5 * usable + frac * usable);
        }
    }

    // Build combined tab tool & slot cutter compounds + preview solids
    BRep_Builder builder;
    TopoDS_Compound tabComp, slotComp;
    builder.MakeCompound(tabComp);
    builder.MakeCompound(slotComp);

    const double gapBridge = std::max(0.0, minDist);
    const double backEmbed = 2.0;
    const double totalTabLen = backEmbed + gapBridge + spec.tabDepthMm;
    const double slotW = spec.tabWidthMm + 2.0 * spec.fitClearanceMm;
    const double slotT = plateThick + 2.0 * spec.fitClearanceMm;
    const double slotLen = gapBridge + spec.tabDepthMm + 4.0;

    TopoDS_Shape curPlate = plateShape;
    TopoDS_Shape curRecv = receiverShape;
    int applied = 0;
    QString err;

    for (double wo : wOffsets) {
        const Eigen::Vector3d center = edgeMidPlate + wo * wDir;
        const Eigen::Vector3d tabOrig = center - backEmbed * pDir - 0.5 * spec.tabWidthMm * wDir - 0.5 * plateThick * tHat;
        const Eigen::Vector3d slotOrig = center - 2.0 * pDir - 0.5 * slotW * wDir - 0.5 * slotT * tHat;
        TopoDS_Shape tabBox, slotBox, nextPlate, nextRecv;
        if (!detail::makeOrientedBoxSolid(tabOrig, pDir, tHat, totalTabLen, spec.tabWidthMm, plateThick, tabBox, err) ||
            !detail::makeOrientedBoxSolid(slotOrig, pDir, tHat, slotLen, slotW, slotT, slotBox, err)) {
            continue;
        }
        if (detail::runNonDestructiveFuse(curPlate, tabBox, kBoolFuzzy, nextPlate, err) &&
            detail::runNonDestructiveCut(curRecv, slotBox, kBoolFuzzy, nextRecv, err)) {
            curPlate = nextPlate;
            curRecv = nextRecv;
            builder.Add(tabComp, tabBox);
            builder.Add(slotComp, slotBox);
            ++applied;
        }
    }

    if (applied <= 0) {
        return fail(QStringLiteral("ERR_TAB_SLOT_NO_HIT"),
                    QStringLiteral("Tabs did not intersect receiver solid cleanly (try increasing Tab Depth or moving plate closer)."));
    }

    res.success = true;
    res.combinedTabToolShape = tabComp;
    res.combinedSlotToolShape = slotComp;
    res.previewTabbedPlate = curPlate;
    res.previewSlottedReceiver = curRecv;
    res.appliedTabCount = applied;
    res.contactCenter = edgeMidPlate;
    res.protrudeDir = pDir;
    res.widthDir = wDir;
    res.message = QStringLiteral("Tab & Slot: %1 tabs (W=%2, D=%3, +%4 mm clearance)")
        .arg(applied).arg(spec.tabWidthMm, 0, 'f', 1).arg(spec.tabDepthMm, 0, 'f', 1).arg(spec.fitClearanceMm, 0, 'f', 2);
    return res;
}

} // namespace TubeCAD::TubeCore
