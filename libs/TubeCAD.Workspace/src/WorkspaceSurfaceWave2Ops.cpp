// libs/TubeCAD.Workspace/src/WorkspaceSurfaceWave2Ops.cpp
// Layer 2 reversible Surface/Sub-D Wave 2 domain ops 1..7 (Torus, Cone, DrawOnPlane, Align, Deform, Quadize, MultiResLOD).
#include "WorkspaceSurfaceWave2Ops.h"
#include "WorkspaceSurfaceDomainOps.h"
#include "WorkspaceSurfaceInteractiveOps.h"

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/SubDAlignGeomOps.h>
#include <TubeCAD/SubDCore/SubDCageDeformers.h>
#include <TubeCAD/SubDCore/SubDMultiResLod.h>
#include <TubeCAD/SubDCore/SubDQuadizeOps.h>
#include <TubeCAD/SubDCore/SubDWave2Primitives.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace TubeCAD::Workspace::detail {

void applyWave2ConvertPreset(const QString& preset, SurfaceBRep::BRepConversionOptions& co)
{
    if (preset.compare(QLatin1String("Fast"), Qt::CaseInsensitive) == 0) {
        co.maxIsolationLevel = 1; co.packingMode = SurfaceBRep::FacePackingMode::Normal;
    } else if (preset.compare(QLatin1String("High"), Qt::CaseInsensitive) == 0) {
        co.maxIsolationLevel = 3; co.packingMode = SurfaceBRep::FacePackingMode::Normal;
    } else if (preset.compare(QLatin1String("OneToOne"), Qt::CaseInsensitive) == 0) {
        co.maxIsolationLevel = 2; co.packingMode = SurfaceBRep::FacePackingMode::OneToOne;
    } else {
        co.maxIsolationLevel = 2; co.packingMode = SurfaceBRep::FacePackingMode::Normal;
    }
}

std::vector<SubDCore::EdgePair> parseWave2EdgePairsJson(const QString& jsonStr)
{
    std::vector<SubDCore::EdgePair> out;
    if (jsonStr.trimmed().isEmpty()) return out;
    for (const auto& ev : QJsonDocument::fromJson(jsonStr.toUtf8()).array()) {
        const auto ea = ev.toArray();
        if (ea.size() >= 2) out.emplace_back(ea[0].toInt(-1), ea[1].toInt(-1));
    }
    return out;
}

bool parseWave2IntDoubleMapJson(const QString& jsonStr, std::unordered_map<int, double>& out)
{
    out.clear();
    if (jsonStr.trimmed().isEmpty()) return true;
    const QJsonDocument jdoc = QJsonDocument::fromJson(jsonStr.toUtf8());
    if (jdoc.isArray()) {
        for (const auto& pv : jdoc.array()) {
            const auto pa = pv.toArray();
            if (pa.size() < 2 || !pa[0].isDouble()) return false;
            const double kDbl = pa[0].toDouble(std::numeric_limits<double>::quiet_NaN());
            const double val = pa[1].toDouble(std::numeric_limits<double>::quiet_NaN());
            if (!std::isfinite(kDbl) || std::floor(kDbl) != kDbl || !std::isfinite(val)) return false;
            out[static_cast<int>(kDbl)] = val;
        }
        return true;
    }
    if (jdoc.isObject()) {
        const auto jo = jdoc.object();
        for (auto it = jo.begin(); it != jo.end(); ++it) {
            bool ok = false;
            const int k = it.key().toInt(&ok);
            const double val = it.value().toDouble(std::numeric_limits<double>::quiet_NaN());
            if (!ok || !std::isfinite(val)) return false;
            out[k] = val;
        }
        return true;
    }
    return false;
}

namespace {

int addWave2SubDFeature(Model::PartDocument& doc,
                        const QString& name,
                        const QString& fallbackName,
                        const SubDCore::SubDCage& cage,
                        bool keepOpenShell,
                        const QString& preset,
                        std::vector<int>& outCreatedPartFeatureIds,
                        Model::ParamBag& bag)
{
    auto feat = std::make_unique<Model::SubDSurfaceFeature>(doc.nextObjectId());
    feat->setName(name.isEmpty() ? fallbackName : name);
    feat->setCage(cage);
    feat->setKeepOpenShell(keepOpenShell);
    auto co = feat->convertOptions();
    applyWave2ConvertPreset(preset, co);
    feat->setConvertOptions(co);
    const int fid = feat->id();
    doc.addFeature(std::move(feat));
    doc.markDirty(fid);
    outCreatedPartFeatureIds.push_back(fid);
    bag.setInt(QStringLiteral("assignedFeatureId"), fid);
    return fid;
}

} // namespace

bool executeSurfaceWave2DomainOp(CadWorkspaceDocument& ws,
                                 const QString& domainTypeId,
                                 const QString& name,
                                 Model::ParamBag& bag,
                                 std::vector<int>& outCreatedPartFeatureIds,
                                 QString* errorOut,
                                 bool& outHandled)
{
    outHandled = true;
    auto& doc = ws.partDocument();

    // 1. surface.subd_torus (SF-02)
    if (domainTypeId == QLatin1String("surface.subd_torus")) {
        SubDCore::TorusPrimitiveOptions opts;
        opts.majorRadiusMm = bag.lengthOr(QStringLiteral("majorRadiusMm"), 40.0);
        opts.minorRadiusMm = bag.lengthOr(QStringLiteral("minorRadiusMm"), 12.0);
        opts.majorSegs = bag.intOr(QStringLiteral("majorSegs"), 16);
        opts.minorSegs = bag.intOr(QStringLiteral("minorSegs"), 10);
        opts.center = bag.vec3Or(QStringLiteral("center"), Eigen::Vector3d::Zero());
        opts.axis = bag.vec3Or(QStringLiteral("axis"), Eigen::Vector3d::UnitZ());
        opts.compensateLimitRadius = bag.boolOr(QStringLiteral("compensateLimitRadius"), true);
        opts.boundaryGroupTag = bag.intOr(QStringLiteral("boundaryGroupTag"), 0);
        const auto res = SubDCore::SubDWave2Primitives::makeTorus(opts);
        if (!res.ok) {
            if (errorOut) *errorOut = QString::fromStdString(res.diagnosticCode + ": " + res.errorMessage);
            return false;
        }
        addWave2SubDFeature(doc, name, QStringLiteral("SubDTorus"), res.cage,
                            bag.boolOr(QStringLiteral("keepOpenShell"), false),
                            bag.stringOr(QStringLiteral("preset"), QStringLiteral("Normal")),
                            outCreatedPartFeatureIds, bag);
        return true;
    }

    // 2. surface.subd_cone (SF-02)
    if (domainTypeId == QLatin1String("surface.subd_cone")) {
        SubDCore::ConePrimitiveOptions opts;
        opts.bottomRadiusMm = bag.lengthOr(QStringLiteral("bottomRadiusMm"), 25.0);
        opts.topRadiusMm = bag.lengthOr(QStringLiteral("topRadiusMm"), 0.0);
        opts.heightMm = bag.lengthOr(QStringLiteral("heightMm"), 50.0);
        opts.radialSegs = bag.intOr(QStringLiteral("radialSegs"), 12);
        opts.heightSegs = bag.intOr(QStringLiteral("heightSegs"), 4);
        opts.capped = bag.boolOr(QStringLiteral("capped"), true);
        opts.pureQuadCap = bag.boolOr(QStringLiteral("pureQuadCap"), true);
        opts.creaseCapRims = bag.boolOr(QStringLiteral("creaseCapRims"), true);
        opts.compensateLimitRadius = bag.boolOr(QStringLiteral("compensateLimitRadius"), true);
        opts.baseCenter = bag.vec3Or(QStringLiteral("baseCenter"), Eigen::Vector3d::Zero());
        opts.axis = bag.vec3Or(QStringLiteral("axis"), Eigen::Vector3d::UnitZ());
        const auto res = SubDCore::SubDWave2Primitives::makeCone(opts);
        if (!res.ok) {
            if (errorOut) *errorOut = QString::fromStdString(res.diagnosticCode + ": " + res.errorMessage);
            return false;
        }
        addWave2SubDFeature(doc, name, QStringLiteral("SubDCone"), res.cage,
                            bag.boolOr(QStringLiteral("keepOpenShell"), !opts.capped),
                            bag.stringOr(QStringLiteral("preset"), QStringLiteral("Normal")),
                            outCreatedPartFeatureIds, bag);
        return true;
    }

    // 3. surface.subd_draw_on_plane (SF-02)
    if (domainTypeId == QLatin1String("surface.subd_draw_on_plane")) {
        SubDCore::DrawOnPlaneOptions opts;
        opts.planeOrigin = bag.vec3Or(QStringLiteral("planeOrigin"), Eigen::Vector3d::Zero());
        opts.planeU = bag.vec3Or(QStringLiteral("planeU"), Eigen::Vector3d::UnitX());
        opts.planeV = bag.vec3Or(QStringLiteral("planeV"), Eigen::Vector3d::UnitY());
        opts.nx = bag.intOr(QStringLiteral("nx"), 4);
        opts.ny = bag.intOr(QStringLiteral("ny"), 4);
        const QString mode = bag.stringOr(QStringLiteral("mode"), QStringLiteral("PolygonGridFill"));
        if (mode.compare(QLatin1String("QuadPatch4Corner"), Qt::CaseInsensitive) == 0) {
            opts.mode = SubDCore::DrawOnPlaneMode::QuadPatch4Corner;
        } else if (mode.compare(QLatin1String("PolygonGridFill"), Qt::CaseInsensitive) == 0) {
            opts.mode = SubDCore::DrawOnPlaneMode::PolygonGridFill;
        } else {
            if (errorOut) *errorOut = QStringLiteral("ERR_INVALID_DRAW_ON_PLANE: Unsupported DrawOnPlane mode '%1'.").arg(mode);
            return false;
        }
        opts.boundaryGroupTag = bag.intOr(QStringLiteral("boundaryGroupTag"), 0);
        for (const auto& pv : QJsonDocument::fromJson(bag.stringOr(QStringLiteral("polygon2dJson")).toUtf8()).array()) {
            const auto pa = pv.toArray();
            if (pa.size() >= 2) opts.polygon2D.emplace_back(pa[0].toDouble(), pa[1].toDouble());
        }
        const auto res = SubDCore::SubDWave2Primitives::makeDrawOnPlane(opts);
        if (!res.ok) {
            if (errorOut) *errorOut = QString::fromStdString(res.diagnosticCode + ": " + res.errorMessage);
            return false;
        }
        addWave2SubDFeature(doc, name, QStringLiteral("SubDDrawOnPlane"), res.cage,
                            bag.boolOr(QStringLiteral("keepOpenShell"), true),
                            bag.stringOr(QStringLiteral("preset"), QStringLiteral("Normal")),
                            outCreatedPartFeatureIds, bag);
        return true;
    }

    // 4. surface.subd_align_geom (SF-10)
    if (domainTypeId == QLatin1String("surface.subd_align_geom")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.subd_align_geom: SubDSurfaceFeature not found."); return false; }
        SubDCore::SubDCage workCage = sf->cage();
        for (int vi : bag.objectListOr(QStringLiteral("pinVertices"))) workCage.setVertexPinned(vi, true);
        const QString mode = bag.stringOr(QStringLiteral("mode"), QStringLiteral("Collinear"));
        SubDCore::AlignGeomResult res;
        if (mode.compare(QLatin1String("Collinear"), Qt::CaseInsensitive) == 0) {
            SubDCore::AlignCollinearOptions co;
            co.useEndpointsLine = bag.boolOr(QStringLiteral("useEndpointsLine"), false);
            co.uniformSpacing = bag.boolOr(QStringLiteral("uniformSpacing"), false);
            co.respectPinned = bag.boolOr(QStringLiteral("respectPinned"), true);
            if (sf->symmetryPlane().has_value()) { co.useSymmetryPlane = true; co.symmetryPlane = *sf->symmetryPlane(); }
            res = SubDCore::SubDAlignGeomOps::alignCollinear(workCage, bag.objectListOr(QStringLiteral("vertices")), co);
        } else {
            SubDCore::AlignGeomOptions ao;
            ao.respectPinned = bag.boolOr(QStringLiteral("respectPinned"), true);
            ao.maxIterations = std::clamp(bag.intOr(QStringLiteral("maxIterations"), 25), 1, 100);
            ao.distTolMm = bag.lengthOr(QStringLiteral("distTolMm"), 0.01);
            ao.angleTolDeg = bag.angleOr(QStringLiteral("angleTolDeg"), 0.01);
            if (sf->symmetryPlane().has_value()) { ao.useSymmetryPlane = true; ao.symmetryPlane = *sf->symmetryPlane(); }
            const auto edges = parseWave2EdgePairsJson(bag.stringOr(QStringLiteral("edgesJson")));
            const auto refList = bag.objectListOr(QStringLiteral("refEdge"));
            const SubDCore::EdgePair refE = (refList.size() >= 2ULL) ? SubDCore::EdgePair{refList[0], refList[1]} : SubDCore::EdgePair{-1, -1};
            if (mode.compare(QLatin1String("Parallel"), Qt::CaseInsensitive) == 0) {
                res = SubDCore::SubDAlignGeomOps::alignParallel(workCage, refE, edges, ao);
            } else if (mode.compare(QLatin1String("Perpendicular"), Qt::CaseInsensitive) == 0) {
                res = SubDCore::SubDAlignGeomOps::alignPerpendicular(workCage, refE, edges, ao);
            } else if (mode.compare(QLatin1String("EqualLength"), Qt::CaseInsensitive) == 0) {
                const QString em = bag.stringOr(QStringLiteral("equalLengthMode"), QStringLiteral("Mean"));
                auto eqMode = SubDCore::EqualLengthMode::Mean;
                if (em.compare(QLatin1String("ReferenceFirst"), Qt::CaseInsensitive) == 0) eqMode = SubDCore::EqualLengthMode::ReferenceFirst;
                else if (em.compare(QLatin1String("TargetMm"), Qt::CaseInsensitive) == 0) eqMode = SubDCore::EqualLengthMode::TargetMm;
                res = SubDCore::SubDAlignGeomOps::alignEqualLength(workCage, edges, eqMode, bag.lengthOr(QStringLiteral("explicitLengthMm"), 0.0), ao);
            } else {
                if (errorOut) *errorOut = QStringLiteral("ERR_ALIGN_INVALID_MODE: Unsupported alignment mode '%1'.").arg(mode);
                return false;
            }
        }
        if (!res.ok) {
            if (errorOut) *errorOut = QString::fromStdString(res.diagnosticCode + ": " + res.errorMessage);
            return false;
        }
        sf->setCage(workCage);
        doc.markDirty(sf->id());
        bag.setInt(QStringLiteral("movedVertexCount"), res.movedVertexCount);
        return true;
    }

    // 5. surface.subd_deform (SF-22)
    if (domainTypeId == QLatin1String("surface.subd_deform")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.subd_deform: SubDSurfaceFeature not found."); return false; }
        const QString mode = bag.stringOr(QStringLiteral("mode"), QStringLiteral("Bend"));
        SubDCore::CageDeformResult res;
        if (mode.compare(QLatin1String("Twist"), Qt::CaseInsensitive) == 0) {
            SubDCore::TwistDeformOptions o;
            o.origin = bag.vec3Or(QStringLiteral("origin"), Eigen::Vector3d::Zero());
            o.twistAxis = bag.vec3Or(QStringLiteral("axis"), Eigen::Vector3d::UnitZ());
            o.totalAngleDeg = bag.angleOr(QStringLiteral("angleDeg"), 45.0);
            o.useBounds = bag.boolOr(QStringLiteral("useBounds"), false);
            o.minBoundMm = bag.lengthOr(QStringLiteral("minBoundMm"), 0.0);
            o.maxBoundMm = bag.lengthOr(QStringLiteral("maxBoundMm"), 100.0);
            o.smoothFalloff = bag.boolOr(QStringLiteral("smoothFalloff"), false);
            o.respectPinned = bag.boolOr(QStringLiteral("respectPinned"), true);
            res = SubDCore::SubDCageDeformers::deformTwist(sf->cage(), o);
        } else if (mode.compare(QLatin1String("Taper"), Qt::CaseInsensitive) == 0) {
            SubDCore::TaperDeformOptions o;
            o.origin = bag.vec3Or(QStringLiteral("origin"), Eigen::Vector3d::Zero());
            o.taperAxis = bag.vec3Or(QStringLiteral("axis"), Eigen::Vector3d::UnitZ());
            o.startScale = bag.lengthOr(QStringLiteral("startScale"), 1.0);
            o.endScale = bag.lengthOr(QStringLiteral("endScale"), 0.6);
            o.useBounds = bag.boolOr(QStringLiteral("useBounds"), false);
            o.minBoundMm = bag.lengthOr(QStringLiteral("minBoundMm"), 0.0);
            o.maxBoundMm = bag.lengthOr(QStringLiteral("maxBoundMm"), 100.0);
            o.respectPinned = bag.boolOr(QStringLiteral("respectPinned"), true);
            res = SubDCore::SubDCageDeformers::deformTaper(sf->cage(), o);
        } else if (mode.compare(QLatin1String("Hinge"), Qt::CaseInsensitive) == 0) {
            SubDCore::HingeDeformOptions o;
            o.faceIndices = bag.objectListOr(QStringLiteral("faceIndices"));
            o.hingeP0 = bag.vec3Or(QStringLiteral("hingeP0"), Eigen::Vector3d::Zero());
            o.hingeP1 = bag.vec3Or(QStringLiteral("hingeP1"), Eigen::Vector3d::UnitY());
            o.angleDeg = bag.angleOr(QStringLiteral("angleDeg"), 90.0);
            o.steps = bag.intOr(QStringLiteral("steps"), 3);
            o.rotateOnly = bag.boolOr(QStringLiteral("rotateOnly"), false);
            res = SubDCore::SubDCageDeformers::deformHinge(sf->cage(), o);
        } else if (mode.compare(QLatin1String("CurveDeform"), Qt::CaseInsensitive) == 0) {
            SubDCore::CurveDeformOptions o;
            o.curvePoints = bag.vec3ListOr(QStringLiteral("curvePoints"));
            o.sourceOrigin = bag.vec3Or(QStringLiteral("origin"), Eigen::Vector3d::Zero());
            o.sourceAxis = bag.vec3Or(QStringLiteral("axis"), Eigen::Vector3d::UnitX());
            o.sourceUp = bag.vec3Or(QStringLiteral("sourceUp"), Eigen::Vector3d::UnitZ());
            o.fitFullCurveLength = bag.boolOr(QStringLiteral("fitFullCurveLength"), true);
            o.startOffsetMm = bag.lengthOr(QStringLiteral("startOffsetMm"), 0.0);
            o.respectPinned = bag.boolOr(QStringLiteral("respectPinned"), true);
            res = SubDCore::SubDCageDeformers::deformAlongCurve(sf->cage(), o);
        } else if (mode.compare(QLatin1String("Bend"), Qt::CaseInsensitive) == 0) {
            SubDCore::BendDeformOptions o;
            o.origin = bag.vec3Or(QStringLiteral("origin"), Eigen::Vector3d::Zero());
            o.spineAxis = bag.vec3Or(QStringLiteral("axis"), Eigen::Vector3d::UnitX());
            o.bendDir = bag.vec3Or(QStringLiteral("bendDir"), Eigen::Vector3d::UnitZ());
            o.angleDeg = bag.angleOr(QStringLiteral("angleDeg"), 90.0);
            o.useBounds = bag.boolOr(QStringLiteral("useBounds"), false);
            o.minBoundMm = bag.lengthOr(QStringLiteral("minBoundMm"), 0.0);
            o.maxBoundMm = bag.lengthOr(QStringLiteral("maxBoundMm"), 100.0);
            o.respectPinned = bag.boolOr(QStringLiteral("respectPinned"), true);
            res = SubDCore::SubDCageDeformers::deformBend(sf->cage(), o);
        } else {
            if (errorOut) *errorOut = QStringLiteral("ERR_DEFORM_INVALID_MODE: Unsupported deform mode '%1'.").arg(mode);
            return false;
        }
        if (!res.ok) {
            if (errorOut) *errorOut = QString::fromStdString(res.diagnosticCode + ": " + res.errorMessage);
            return false;
        }
        sf->setCage(res.cage);
        doc.markDirty(sf->id());
        return true;
    }

    // 6. surface.subd_quadize (SF-22)
    if (domainTypeId == QLatin1String("surface.subd_quadize")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.subd_quadize: SubDSurfaceFeature not found."); return false; }
        SubDCore::QuadizeOptions opts;
        opts.allowBreakHardCreases = bag.boolOr(QStringLiteral("allowBreakHardCreases"), false);
        opts.allowCrossBoundaryGroups = bag.boolOr(QStringLiteral("allowCrossBoundaryGroups"), false);
        opts.maxDihedralAngleDeg = bag.angleOr(QStringLiteral("maxDihedralAngleDeg"), 45.0);
        opts.minQuadAngleDeg = bag.angleOr(QStringLiteral("minQuadAngleDeg"), 20.0);
        const auto res = SubDCore::SubDQuadizeOps::quadizeCage(sf->cage(), opts);
        if (!res.ok) {
            if (errorOut) *errorOut = QString::fromStdString(res.diagnosticCode + ": " + res.errorMessage);
            return false;
        }
        sf->setCage(res.cage);
        doc.markDirty(sf->id());
        return true;
    }

    // 7. surface.subd_multires_lod (SF-24)
    if (domainTypeId == QLatin1String("surface.subd_multires_lod")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.subd_multires_lod: SubDSurfaceFeature not found."); return false; }
        const QString act = bag.stringOr(QStringLiteral("action"), QStringLiteral("SetLevel"));
        const int targetLvl = bag.intOr(QStringLiteral("level"), 1);
        SubDCore::MultiResLodOptions lOpts;
        lOpts.maxQuadBudget = bag.intOr(QStringLiteral("maxQuadBudget"), SubDCore::MultiResLodOptions::kDefaultMaxQuadBudget);

        SubDCore::MultiResLodHierarchy lod = sf->wave2Ext().multiResLod.value_or(SubDCore::MultiResLodHierarchy{});
        lod.baseCage = sf->cage();
        if (act.compare(QLatin1String("Clear"), Qt::CaseInsensitive) == 0) {
            const int fromLvl = bag.intOr(QStringLiteral("clearFromLevel"), 1);
            SubDCore::SubDMultiResLod::clearLod(lod, fromLvl);
            if (fromLvl <= 1) sf->setMultiResLod(std::nullopt);
            else sf->setMultiResLod(lod);
            doc.markDirty(sf->id());
            return true;
        }
        if (act.compare(QLatin1String("BakeShrinkWrap"), Qt::CaseInsensitive) == 0) {
            auto bvh = buildOrFetchSurfaceTargetBvh(ws, bag);
            if (!bvh) { if (errorOut) *errorOut = QStringLiteral("surface.subd_multires_lod: target BVH unavailable."); return false; }
            SubDCore::ShrinkWrapOptions sw;
            sw.maxIterations = std::clamp(bag.intOr(QStringLiteral("maxIterations"), 4), 1, 15);
            sw.samplesPerFaceAxis = std::clamp(bag.intOr(QStringLiteral("samplesPerFaceAxis"), 2), 2, 5);
            sw.maxNormalAngleDeg = bag.angleOr(QStringLiteral("maxNormalAngleDeg"), 60.0);
            sw.maxSearchDistMm = bag.lengthOr(QStringLiteral("maxSearchDistMm"), 25.0);
            const auto res = SubDCore::SubDMultiResLod::bakeShrinkWrapToLod(lod, targetLvl, bvh, sw, lOpts);
            if (!res.ok) {
                if (errorOut) *errorOut = QString::fromStdString(res.diagnosticCode + ": " + res.errorMessage);
                return false;
            }
            lod.activeEditLevel = targetLvl;
            sf->setMultiResLod(lod);
            doc.markDirty(sf->id());
            return true;
        }
        if (act.compare(QLatin1String("EncodeDeltas"), Qt::CaseInsensitive) == 0) {
            if (targetLvl < 1 || targetLvl > SubDCore::MultiResLodOptions::kMaxAllowedLevel) {
                if (errorOut) *errorOut = QStringLiteral("ERR_LOD_FACE_BUDGET_EXCEEDED: LOD level must be 1 or 2.");
                return false;
            }
            SubDCore::MultiResLodLevel lvlEntry;
            lvlEntry.level = targetLvl;
            const QString dJson = bag.stringOr(QStringLiteral("deltasJson")).trimmed();
            if (!dJson.isEmpty()) {
                const QJsonDocument dDoc = QJsonDocument::fromJson(dJson.toUtf8());
                if (!dDoc.isArray()) {
                    if (errorOut) *errorOut = QStringLiteral("ERR_LOD_INVALID_DELTAS: deltasJson must be a JSON array.");
                    return false;
                }
                for (const auto& dv : dDoc.array()) {
                    const auto da = dv.toArray();
                    if (da.size() < 4 || !da[0].isDouble()) {
                        if (errorOut) *errorOut = QStringLiteral("ERR_LOD_INVALID_DELTAS: Each delta must be [vertexIdx, du, dv, dn].");
                        return false;
                    }
                    const double viD = da[0].toDouble(std::numeric_limits<double>::quiet_NaN());
                    const double du = da[1].toDouble(std::numeric_limits<double>::quiet_NaN());
                    const double dvM = da[2].toDouble(std::numeric_limits<double>::quiet_NaN());
                    const double dn = da[3].toDouble(std::numeric_limits<double>::quiet_NaN());
                    if (!std::isfinite(viD) || std::floor(viD) != viD || !std::isfinite(du) || !std::isfinite(dvM) || !std::isfinite(dn)) {
                        if (errorOut) *errorOut = QStringLiteral("ERR_LOD_INVALID_DELTAS: Non-finite or non-integer delta entry.");
                        return false;
                    }
                    lvlEntry.sparseDeltas.push_back({static_cast<int>(viD), Eigen::Vector3d(du, dvM, dn)});
                }
            }
            lod.levels.erase(std::remove_if(lod.levels.begin(), lod.levels.end(),
                [&](const auto& x) { return x.level == targetLvl; }), lod.levels.end());
            lod.levels.push_back(std::move(lvlEntry));
        } else if (act.compare(QLatin1String("SetLevel"), Qt::CaseInsensitive) != 0) {
            if (errorOut) *errorOut = QStringLiteral("ERR_LOD_INVALID_ACTION: Unsupported MultiRes LOD action '%1'.").arg(act);
            return false;
        }
        const auto checkRes = SubDCore::SubDMultiResLod::reconstructLevel(lod, targetLvl, lOpts);
        if (!checkRes.ok) {
            if (errorOut) *errorOut = QString::fromStdString(checkRes.diagnosticCode + ": " + checkRes.errorMessage);
            return false;
        }
        lod.activeEditLevel = targetLvl;
        sf->setMultiResLod(lod);
        doc.markDirty(sf->id());
        return true;
    }

    if (domainTypeId == QLatin1String("surface.subd_cage_edit")) {
        return executeSurfaceInteractiveDomainOp(ws, domainTypeId, name, bag, outCreatedPartFeatureIds, errorOut, outHandled);
    }

    return executeSurfaceWave2AdvDomainOp(ws, domainTypeId, name, bag, outCreatedPartFeatureIds, errorOut, outHandled);
}

} // namespace TubeCAD::Workspace::detail
