// libs/TubeCAD.Workspace/src/WorkspaceSurfaceBRepOps.cpp
// Layer 2 companion Surface/Sub-D domain ops 9..16 (Keep-Out, WheelArch, PushOut, ShrinkWrap, Thicken, Trim, Split, Boss).
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>
#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

SubDCore::RimProfile parseRimProf(const QString& s)
{
    if (s.compare(QLatin1String("Rounded"), Qt::CaseInsensitive) == 0) return SubDCore::RimProfile::Rounded;
    if (s.compare(QLatin1String("Flat"), Qt::CaseInsensitive) == 0) return SubDCore::RimProfile::Flat;
    return SubDCore::RimProfile::SoftBevel;
}

SurfaceBRep::ProjectionDirectionMode parseProjMode(const QString& s)
{
    if (s.compare(QLatin1String("Forward"), Qt::CaseInsensitive) == 0) return SurfaceBRep::ProjectionDirectionMode::Forward;
    if (s.compare(QLatin1String("CustomDir"), Qt::CaseInsensitive) == 0) return SurfaceBRep::ProjectionDirectionMode::CustomDir;
    return SurfaceBRep::ProjectionDirectionMode::Bidirectional;
}

SurfaceBRep::ProjectionPlaneFrame parsePlaneFrame(const Model::ParamBag& bag)
{
    if (bag.contains(QStringLiteral("plane"))) {
        const Geometry::Plane pl = bag.planeOr(QStringLiteral("plane"), Geometry::Plane::XY());
        return SurfaceBRep::ProjectionPlaneFrame::fromOriginUNormal(
            Eigen::Vector3d(pl.origin().x(), pl.origin().y(), pl.origin().z()),
            Eigen::Vector3d(pl.xAxis().x(), pl.xAxis().y(), pl.xAxis().z()),
            Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()));
    }
    const Eigen::Vector3d o = bag.vec3Or(QStringLiteral("planeOrigin"), Eigen::Vector3d::Zero());
    const Eigen::Vector3d n = bag.vec3Or(QStringLiteral("planeNormal"), Eigen::Vector3d::UnitZ());
    const Eigen::Vector3d u = bag.vec3Or(QStringLiteral("planeUAxis"),
        std::abs(n.normalized().dot(Eigen::Vector3d::UnitX())) > 0.9 ? Eigen::Vector3d::UnitY() : Eigen::Vector3d::UnitX());
    return SurfaceBRep::ProjectionPlaneFrame::fromOriginUNormal(o, u, n);
}

std::vector<SurfaceBRep::SketchCurve2D> parseExplicitCurves2D(const Model::ParamBag& bag, bool defaultClosed)
{
    std::vector<SurfaceBRep::SketchCurve2D> curves;
    const QString cj = bag.stringOr(QStringLiteral("curvesJson"));
    if (!cj.isEmpty()) {
        const QJsonArray arr = QJsonDocument::fromJson(cj.toUtf8()).array();
        for (const auto& cv : arr) {
            SurfaceBRep::SketchCurve2D c;
            if (cv.isObject()) {
                const auto co = cv.toObject();
                c.closed = co.value(QStringLiteral("closed")).toBool(defaultClosed);
                for (const auto& pv : co.value(QStringLiteral("points")).toArray()) {
                    const auto pa = pv.toArray();
                    if (pa.size() >= 2) c.points.emplace_back(pa[0].toDouble(), pa[1].toDouble());
                }
            } else if (cv.isArray()) {
                c.closed = defaultClosed;
                for (const auto& pv : cv.toArray()) {
                    const auto pa = pv.toArray();
                    if (pa.size() >= 2) c.points.emplace_back(pa[0].toDouble(), pa[1].toDouble());
                }
            }
            if (c.points.size() >= 2) curves.push_back(std::move(c));
        }
    } else if (bag.contains(QStringLiteral("lineStart")) && bag.contains(QStringLiteral("lineEnd"))) {
        const Eigen::Vector3d p0 = bag.vec3Or(QStringLiteral("lineStart"), Eigen::Vector3d(-150, 0, 0));
        const Eigen::Vector3d p1 = bag.vec3Or(QStringLiteral("lineEnd"), Eigen::Vector3d(150, 0, 0));
        SurfaceBRep::SketchCurve2D c;
        c.closed = false;
        c.points = {{p0.x(), p0.y()}, {p1.x(), p1.y()}};
        curves.push_back(std::move(c));
    } else if (bag.contains(QStringLiteral("rectMin")) && bag.contains(QStringLiteral("rectMax"))) {
        const Eigen::Vector3d mn = bag.vec3Or(QStringLiteral("rectMin"), Eigen::Vector3d(-60, -45, 0));
        const Eigen::Vector3d mx = bag.vec3Or(QStringLiteral("rectMax"), Eigen::Vector3d(60, 45, 0));
        SurfaceBRep::SketchCurve2D c;
        c.closed = true;
        c.points = {{mn.x(), mn.y()}, {mx.x(), mn.y()}, {mx.x(), mx.y()}, {mn.x(), mx.y()}};
        curves.push_back(std::move(c));
    }
    return curves;
}

} // namespace

bool executeSurfaceBRepDomainOp(CadWorkspaceDocument& ws,
                                const QString& domainTypeId,
                                const QString& name,
                                Model::ParamBag& bag,
                                std::vector<int>& outCreatedPartFeatureIds,
                                QString* errorOut,
                                bool& outHandled)
{
    outHandled = true;
    auto& doc = ws.partDocument();

    // 9. surface.keepout_guard
    if (domainTypeId == QLatin1String("surface.keepout_guard")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.keepout_guard: SubDSurfaceFeature not found."); return false; }

        std::vector<Model::SurfaceKeepOutRef> refs = bag.boolOr(QStringLiteral("replaceExisting"), false)
            ? std::vector<Model::SurfaceKeepOutRef>{} : sf->keepOutRefs();
        const double minClr = bag.lengthOr(QStringLiteral("minClearanceMm"), 15.0);

        const auto srcIds = bag.objectListOr(QStringLiteral("sourceObjectIds"));
        for (int sid : srcIds) {
            QString lbl;
            if (const auto* m = ws.tubeAssembly().member(sid)) lbl = m->name();
            else if (const auto* f = doc.feature(sid)) lbl = f->name();
            refs.push_back({sid, lbl, minClr, true});
        }
        if (bag.boolOr(QStringLiteral("includeAllTubes"), false)) {
            for (const auto& tm : ws.tubeAssembly().members()) {
                refs.push_back({tm.id, tm.name(), minClr, true});
            }
        }
        if (bag.boolOr(QStringLiteral("includeScan"), false)) {
            refs.push_back({-1, QStringLiteral("ScanMesh"), minClr, true});
        }
        const QString refsJson = bag.stringOr(QStringLiteral("keepOutRefsJson"));
        if (!refsJson.isEmpty()) {
            for (const auto& rv : QJsonDocument::fromJson(refsJson.toUtf8()).array()) {
                const auto ro = rv.toObject();
                refs.push_back({ro.value(QStringLiteral("sourceObjectId")).toInt(-1),
                                ro.value(QStringLiteral("label")).toString(),
                                ro.value(QStringLiteral("minClearanceMm")).toDouble(minClr),
                                ro.value(QStringLiteral("enabled")).toBool(true)});
            }
        }
        sf->setKeepOutRefs(refs);

        double effMinClr = minClr;
        std::vector<SubDCore::WheelArchEnvelope> waEnvs;
        const auto sources = collectSurfaceKeepOutSources(ws, *sf, effMinClr, waEnvs);
        if (!sources.empty() || !waEnvs.empty()) {
            SubDCore::KeepOutClearanceEngine eng;
            if (eng.buildUnifiedBvh(sources, waEnvs)) {
                SubDCore::KeepOutQueryOptions qOpts;
                qOpts.minClearanceMm = effMinClr;
                qOpts.includeThickness = sf->thickenEnabled() && !sf->keepOpenShell();
                qOpts.inwardThicknessMm = qOpts.includeThickness ? sf->thickenOptions().thicknessMm : 0.0;
                const auto qRes = eng.queryClearance(effectiveSubDCageForQuery(*sf), qOpts);
                bag.setLength(QStringLiteral("minEffectiveClearanceMm"), qRes.minEffectiveClearanceMm);
                bag.setInt(QStringLiteral("violatingVertexCount"), static_cast<int>(qRes.violatingVertices.size()));
            }
        }
        return true;
    }

    // 10. surface.wheel_arch_envelopes
    if (domainTypeId == QLatin1String("surface.wheel_arch_envelopes")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.wheel_arch_envelopes: SubDSurfaceFeature not found."); return false; }

        SubDCore::WheelArchParams wp;
        wp.tireOdMm = bag.lengthOr(QStringLiteral("tireOdMm"), 680.0);
        wp.tireWidthMm = bag.lengthOr(QStringLiteral("tireWidthMm"), 245.0);
        wp.bumpMm = bag.lengthOr(QStringLiteral("bumpMm"), 90.0);
        wp.reboundMm = bag.lengthOr(QStringLiteral("reboundMm"), 70.0);
        wp.frontSteerDeg = bag.angleOr(QStringLiteral("frontSteerDeg"), 35.0);
        wp.rearSteerDeg = bag.angleOr(QStringLiteral("rearSteerDeg"), 0.0);
        wp.wheelbaseMm = bag.lengthOr(QStringLiteral("wheelbaseMm"), 2600.0);
        wp.trackFrontMm = bag.lengthOr(QStringLiteral("trackFrontMm"), 1580.0);
        wp.trackRearMm = bag.lengthOr(QStringLiteral("trackRearMm"), 1600.0);
        wp.hubZMm = bag.lengthOr(QStringLiteral("hubZMm"), 340.0);
        wp.chassisOrigin = bag.vec3Or(QStringLiteral("chassisOrigin"), Eigen::Vector3d::Zero());

        const auto bRes = SubDCore::WheelArchEnvelopeBuilder::buildFourWheelEnvelopes(wp);
        if (!bRes.ok) {
            if (errorOut) *errorOut = QString::fromStdString(bRes.diagnosticCode + ": " + bRes.errorMessage);
            return false;
        }
        sf->setWheelArchParams(wp);
        return true;
    }

    // 11. surface.auto_push_out
    if (domainTypeId == QLatin1String("surface.auto_push_out")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.auto_push_out: SubDSurfaceFeature not found."); return false; }

        double defMinClr = 15.0;
        std::vector<SubDCore::WheelArchEnvelope> waEnvs;
        const auto sources = collectSurfaceKeepOutSources(ws, *sf, defMinClr, waEnvs);
        if (sources.empty() && waEnvs.empty()) {
            if (errorOut) *errorOut = QStringLiteral("surface.auto_push_out requires active KeepOutRefs or WheelArchParams.");
            return false;
        }
        SubDCore::KeepOutClearanceEngine eng;
        std::string bvhErr;
        if (!eng.buildUnifiedBvh(sources, waEnvs, &bvhErr)) {
            if (errorOut) *errorOut = QString::fromStdString(bvhErr);
            return false;
        }
        SubDCore::AutoPushOutOptions pOpts;
        pOpts.minClearanceMm = bag.contains(QStringLiteral("minClearanceMm"))
            ? bag.lengthOr(QStringLiteral("minClearanceMm"), defMinClr) : defMinClr;
        pOpts.includeThickness = bag.boolOr(QStringLiteral("includeThickness"), sf->thickenEnabled() && !sf->keepOpenShell());
        pOpts.inwardThicknessMm = pOpts.includeThickness
            ? bag.lengthOr(QStringLiteral("inwardThicknessMm"), sf->thickenOptions().thicknessMm) : 0.0;
        pOpts.smoothWeight = bag.lengthOr(QStringLiteral("smoothWeight"), 0.15);
        pOpts.maxIterations = std::clamp(bag.intOr(QStringLiteral("maxIterations"), 12), 1, 32);

        const bool materializeMirror = sf->symmetryPlane().has_value() &&
            sf->symmetryPlane()->mode == SubDCore::SymmetryMode::MirrorDuplicate;
        const SubDCore::SubDCage queryCage = materializeMirror ? effectiveSubDCageForQuery(*sf) : sf->cage();
        const auto pRes = eng.autoPushOut(queryCage, pOpts);
        if (!pRes.ok) {
            if (errorOut) *errorOut = QString::fromStdString(pRes.errorMessage);
            return false;
        }
        sf->setCage(pRes.pushedCage);
        if (materializeMirror) sf->setSymmetryPlane(std::nullopt);
        sf->setDirty(true);
        doc.markDirty(sf->id());
        bag.setLength(QStringLiteral("minClearanceAfterMm"), pRes.minClearanceAfterMm);
        bag.setInt(QStringLiteral("movedVertexCount"), pRes.movedVertexCount);
        return true;
    }

    // 12. surface.shrink_wrap
    if (domainTypeId == QLatin1String("surface.shrink_wrap")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.shrink_wrap: SubDSurfaceFeature not found."); return false; }

        auto bvh = buildOrFetchSurfaceTargetBvh(ws, bag);
        if (!bvh) {
            if (errorOut) *errorOut = QStringLiteral("surface.shrink_wrap failed to build target BVH.");
            return false;
        }
        SubDCore::ShrinkWrapOptions swOpts;
        swOpts.maxIterations = std::clamp(bag.intOr(QStringLiteral("maxIterations"), 5), 1, 15);
        swOpts.samplesPerFaceAxis = std::clamp(bag.intOr(QStringLiteral("samplesPerFaceAxis"), 3), 2, 5);
        swOpts.maxNormalAngleDeg = bag.angleOr(QStringLiteral("maxNormalAngleDeg"), 60.0);
        swOpts.maxSearchDistMm = bag.lengthOr(QStringLiteral("maxSearchDistMm"), 25.0);
        const QString lvl = bag.stringOr(QStringLiteral("level"), QStringLiteral("L0"));
        swOpts.bakeLevel1Offset = bag.boolOr(QStringLiteral("bakeLevel1Offset"),
            lvl.compare(QLatin1String("L1"), Qt::CaseInsensitive) == 0);
        swOpts.level1Iterations = std::clamp(bag.intOr(QStringLiteral("level1Iterations"), 4), 1, 10);
        swOpts.respectPinFreePull = bag.boolOr(QStringLiteral("respectPinFreePull"), true);
        if (bag.contains(QStringLiteral("smoothFitRatio"))) {
            swOpts.smoothFitRatio = bag.lengthOr(QStringLiteral("smoothFitRatio"), 0.5);
        }
        if (sf->symmetryPlane().has_value()) {
            swOpts.useSymmetryPlane = true;
            swOpts.symmetryPlane = *sf->symmetryPlane();
        }

        const auto swRes = SubDCore::ShrinkWrapSolver::solve(sf->cage(), bvh, swOpts);
        if (!swRes.ok) {
            if (errorOut) *errorOut = QString::fromStdString(swRes.errorMessage);
            return false;
        }
        sf->setShrinkWrapOptions(swOpts);
        sf->setCage(swRes.fittedCage);
        sf->setDirty(true);
        doc.markDirty(sf->id());
        bag.setLength(QStringLiteral("finalRmsErrorMm"), swRes.finalRmsErrorMm);
        return true;
    }

    // 13. surface.subd_thicken
    if (domainTypeId == QLatin1String("surface.subd_thicken")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.subd_thicken: SubDSurfaceFeature not found."); return false; }

        SubDCore::ThickenOptions to = sf->thickenOptions();
        to.thicknessMm = bag.lengthOr(QStringLiteral("thicknessMm"), 2.5);
        to.inward = bag.boolOr(QStringLiteral("inward"), true);
        to.rimProfile = parseRimProf(bag.stringOr(QStringLiteral("rimProfile"), QStringLiteral("SoftBevel")));
        to.moldClearanceOffsetMm = bag.lengthOr(QStringLiteral("moldClearanceOffsetMm"), 0.0);
        to.clampWarnRatio = bag.lengthOr(QStringLiteral("clampWarnRatio"), 0.70);

        const bool keepOpen = bag.boolOr(QStringLiteral("keepOpenShell"), false);
        sf->setKeepOpenShell(keepOpen);
        sf->setThickenOptions(to);
        sf->setThickenEnabled(bag.boolOr(QStringLiteral("enabled"), !keepOpen));

        auto co = sf->convertOptions();
        const QString preset = bag.stringOr(QStringLiteral("preset"), QStringLiteral("Normal"));
        if (preset.compare(QLatin1String("Fast"), Qt::CaseInsensitive) == 0) {
            co.maxIsolationLevel = 1; co.packingMode = SurfaceBRep::FacePackingMode::Normal;
        } else if (preset.compare(QLatin1String("High"), Qt::CaseInsensitive) == 0) {
            co.maxIsolationLevel = 3; co.packingMode = SurfaceBRep::FacePackingMode::Normal;
        } else if (preset.compare(QLatin1String("OneToOne"), Qt::CaseInsensitive) == 0) {
            co.maxIsolationLevel = 2; co.packingMode = SurfaceBRep::FacePackingMode::OneToOne;
        } else {
            co.maxIsolationLevel = 2; co.packingMode = SurfaceBRep::FacePackingMode::Normal;
        }
        sf->setConvertOptions(co);
        if (bag.contains(QStringLiteral("draftCheckEnabled"))) {
            Model::SurfaceDraftCheckConfig dc = sf->draftCheckConfig();
            dc.enabled = bag.boolOr(QStringLiteral("draftCheckEnabled"), false);
            dc.pullDir = bag.vec3Or(QStringLiteral("draftPullDir"), dc.pullDir);
            dc.minDraftDeg = bag.angleOr(QStringLiteral("minDraftDeg"), dc.minDraftDeg);
            sf->setDraftCheckConfig(dc);
        }
        doc.recompute();
        if (!sf->isValid()) {
            if (errorOut) *errorOut = sf->errorMessage();
            return false;
        }
        return true;
    }

    // 14. surface.overbuild_trim
    if (domainTypeId == QLatin1String("surface.overbuild_trim")) {
        auto* target = resolveSurfaceTargetFeature(doc, bag);
        if (!target) { if (errorOut) *errorOut = QStringLiteral("surface.overbuild_trim: target feature not found."); return false; }

        auto trimFeat = std::make_unique<Model::SurfaceTrimFeature>(doc.nextObjectId());
        trimFeat->setName(name.isEmpty() ? QStringLiteral("SurfaceTrim") : name);
        trimFeat->setTargetBody(target);
        trimFeat->setProjectionMode(parseProjMode(bag.stringOr(QStringLiteral("projectionMode"), QStringLiteral("Bidirectional"))));
        if (bag.contains(QStringLiteral("customDirection"))) {
            trimFeat->setCustomDirection(bag.vec3Or(QStringLiteral("customDirection"), Eigen::Vector3d::UnitZ()));
        }
        const QString act = bag.stringOr(QStringLiteral("trimAction"), QStringLiteral("KeepSelected"));
        trimFeat->setTrimAction(act.compare(QLatin1String("RemoveSelected"), Qt::CaseInsensitive) == 0
            ? SurfaceBRep::TrimActionMode::RemoveSelected : SurfaceBRep::TrimActionMode::KeepSelected);
        trimFeat->setKeepSidePositive2D(bag.boolOr(QStringLiteral("keepSidePositive2D"), true));
        trimFeat->setCheckBoundarySpan(bag.boolOr(QStringLiteral("checkBoundarySpan"), true));
        if (bag.contains(QStringLiteral("selectionPoints"))) {
            trimFeat->setSelectionPoints3D(bag.vec3ListOr(QStringLiteral("selectionPoints")));
        }

        const int skId = bag.objectRefOr(QStringLiteral("sketchId"), bag.intOr(QStringLiteral("sketchId"), -1));
        if (skId > 0 && doc.sketch(skId)) {
            trimFeat->setTrimSketch(doc.sketch(skId));
        } else {
            const auto curves = parseExplicitCurves2D(bag, true);
            if (curves.empty()) {
                if (errorOut) *errorOut = QStringLiteral("surface.overbuild_trim requires sketchId, curvesJson, lineStart/End, or rectMin/Max.");
                return false;
            }
            trimFeat->setExplicitCurves(parsePlaneFrame(bag), curves);
        }

        const int fid = trimFeat->id();
        Model::SurfaceTrimFeature* rawPtr = trimFeat.get();
        doc.addFeature(std::move(trimFeat));
        doc.recompute();
        if (!rawPtr->isValid()) {
            const QString diag = rawPtr->diagnosticCode() + QStringLiteral(": ") + rawPtr->errorMessage();
            (void)doc.detachFeatureForUndo(fid);
            doc.recompute();
            if (errorOut) *errorOut = diag;
            return false;
        }
        outCreatedPartFeatureIds.push_back(fid);
        bag.setInt(QStringLiteral("assignedFeatureId"), fid);
        return true;
    }

    // 15. surface.split_panels
    if (domainTypeId == QLatin1String("surface.split_panels")) {
        auto* target = resolveSurfaceTargetFeature(doc, bag);
        if (!target) { if (errorOut) *errorOut = QStringLiteral("surface.split_panels: target feature not found."); return false; }

        auto spFeat = std::make_unique<Model::SplitPanelsFeature>(doc.nextObjectId());
        spFeat->setName(name.isEmpty() ? QStringLiteral("SplitPanels") : name);
        spFeat->setTargetBody(target);
        spFeat->setProjectionMode(parseProjMode(bag.stringOr(QStringLiteral("projectionMode"), QStringLiteral("Bidirectional"))));
        spFeat->setPanelGapMm(bag.lengthOr(QStringLiteral("panelGapMm"), 4.0));
        const QString cs = bag.stringOr(QStringLiteral("cornerJoinStyle"), QStringLiteral("Round"));
        spFeat->setCornerJoinStyle(cs.compare(QLatin1String("Miter"), Qt::CaseInsensitive) == 0
            ? SurfaceBRep::CornerJoinStyle::Miter : SurfaceBRep::CornerJoinStyle::Round);

        const int skId = bag.objectRefOr(QStringLiteral("sketchId"), bag.intOr(QStringLiteral("sketchId"), -1));
        if (skId > 0 && doc.sketch(skId)) {
            spFeat->setSplitSketch(doc.sketch(skId));
        } else {
            const auto curves = parseExplicitCurves2D(bag, false);
            if (curves.empty()) {
                if (errorOut) *errorOut = QStringLiteral("surface.split_panels requires sketchId, curvesJson, or lineStart/lineEnd.");
                return false;
            }
            spFeat->setExplicitCurves(parsePlaneFrame(bag), curves);
        }

        const int fid = spFeat->id();
        Model::SplitPanelsFeature* rawPtr = spFeat.get();
        doc.addFeature(std::move(spFeat));
        doc.recompute();
        if (!rawPtr->isValid()) {
            const QString diag = rawPtr->diagnosticCode() + QStringLiteral(": ") + rawPtr->errorMessage();
            (void)doc.detachFeatureForUndo(fid);
            doc.recompute();
            if (errorOut) *errorOut = diag;
            return false;
        }
        outCreatedPartFeatureIds.push_back(fid);
        bag.setInt(QStringLiteral("assignedFeatureId"), fid);
        bag.setInt(QStringLiteral("panelCount"), static_cast<int>(rawPtr->panels().size()));
        return true;
    }

    // 16. surface.fairing_boss
    if (domainTypeId == QLatin1String("surface.fairing_boss")) {
        auto* target = resolveSurfaceTargetFeature(doc, bag);
        if (target && target->isDirty()) {
            doc.recompute();
        }
        if (!target || !target->hasShape()) {
            if (errorOut) *errorOut = QStringLiteral("surface.fairing_boss: valid thickened target surface not found.");
            return false;
        }
        const int skId = bag.objectRefOr(QStringLiteral("sketchId"), bag.intOr(QStringLiteral("sketchId"), -1));
        Model::Sketch* sk = (skId > 0) ? doc.sketch(skId) : nullptr;
        int createdSkId = -1;
        if (!sk) {
            const Eigen::Vector3d origin = bag.vec3Or(QStringLiteral("planeOrigin"), Eigen::Vector3d(0.0, 0.0, 95.0));
            const Eigen::Vector3d normal = bag.vec3Or(QStringLiteral("planeNormal"), Eigen::Vector3d::UnitZ()).normalized();
            const Eigen::Vector3d refX = (std::abs(normal.dot(Eigen::Vector3d::UnitX())) > 0.9)
                ? Eigen::Vector3d::UnitY() : Eigen::Vector3d::UnitX();
            const Eigen::Vector3d xAxis = (refX - refX.dot(normal) * normal).normalized();
            const Geometry::Plane pl(
                Geometry::Point3(origin.x(), origin.y(), origin.z()),
                Geometry::Vector3(normal.x(), normal.y(), normal.z()),
                Geometry::Vector3(xAxis.x(), xAxis.y(), xAxis.z()));
            sk = doc.addSketch(pl);
            createdSkId = sk->id();
            sk->setName(name.isEmpty() ? QStringLiteral("BossSketch") : (name + QStringLiteral("_Sketch")));
            const double dia = std::max(2.0, bag.lengthOr(QStringLiteral("bossDiameterMm"), 12.0));
            const double cx = bag.lengthOr(QStringLiteral("offsetXMm"), 0.0);
            const double cy = bag.lengthOr(QStringLiteral("offsetYMm"), 0.0);
            sk->addCircle(cx, cy, 0.5 * dia);
        }

        auto boss = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        boss->setName(name.isEmpty() ? QStringLiteral("FairingBoss") : name);
        boss->setSketch(sk);
        boss->setDirectionMode(Model::ExtrudeDirection::UpToBody);
        boss->setMergeResult(bag.boolOr(QStringLiteral("mergeResult"), true));
        boss->setMergeTargetFeature(target);
        boss->setUpToBodyEmbed(bag.lengthOr(QStringLiteral("upToBodyEmbedMm"), 0.40));
        boss->setDraftAngle(bag.angleOr(QStringLiteral("draftAngleDeg"), 1.5));
        boss->setDraftOutward(bag.boolOr(QStringLiteral("draftOutward"), false));
        boss->setFlipDirection(bag.boolOr(QStringLiteral("flipDirection"), false));
        boss->setEnforceOuterSkinUntouched(bag.boolOr(QStringLiteral("enforceOuterSkinUntouched"), true));

        const int fid = boss->id();
        Model::ExtrudeFeature* rawPtr = boss.get();
        doc.addFeature(std::move(boss));
        doc.recompute();
        // Preserve ERR_BOSS_BREACHED_OUTER_SKIN on invalid boss so VerifierLoop emits exact oracle code for AI self-repair!
        if (!rawPtr->isValid() && rawPtr->diagnosticCode() != QLatin1String("ERR_BOSS_BREACHED_OUTER_SKIN")) {
            const QString diag = rawPtr->diagnosticCode() + QStringLiteral(": ") + rawPtr->errorMessage();
            (void)doc.detachFeatureForUndo(fid);
            if (createdSkId > 0) (void)doc.detachSketchForUndo(createdSkId);
            doc.recompute();
            if (errorOut) *errorOut = diag;
            return false;
        }
        outCreatedPartFeatureIds.push_back(fid);
        bag.setInt(QStringLiteral("assignedFeatureId"), fid);
        if (createdSkId > 0) bag.setInt(QStringLiteral("assignedSketchId"), createdSkId);
        return true;
    }

    outHandled = false;
    return false;
}

} // namespace TubeCAD::Workspace::detail
