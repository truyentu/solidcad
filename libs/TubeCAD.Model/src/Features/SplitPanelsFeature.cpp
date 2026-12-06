// libs/TubeCAD.Model/src/Features/SplitPanelsFeature.cpp
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>

#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <algorithm>
#include <vector>

namespace TubeCAD::Model {

namespace {

Eigen::Vector3d faceCentroid3D(const TopoDS_Face& f)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(f, props);
    const gp_Pnt p = props.CentreOfMass();
    return Eigen::Vector3d(p.X(), p.Y(), p.Z());
}

void populateSplitPanelsHistory(int featureId,
                                const IFeature* parent,
                                const std::vector<SurfaceBRep::SplitPanelPiece>& panels,
                                FeatureShapeHistory& outHistory)
{
    outHistory.clear();
    outHistory.recordCreatorFeature(featureId);

    struct ParentFaceInfo {
        Eigen::Vector3d centroid;
        SemanticFaceKey key;
    };
    std::vector<ParentFaceInfo> parentFaces;
    if (parent && parent->hasShape() && parent->shapeHistory()) {
        outHistory.recordCreatorFeature(parent->id());
        TopTools_IndexedMapOfShape pMap;
        TopExp::MapShapes(parent->shape(), TopAbs_FACE, pMap);
        for (int i = 1; i <= pMap.Extent(); ++i) {
            const TopoDS_Face pf = TopoDS::Face(pMap(i));
            SemanticFaceKey pk;
            if (parent->shapeHistory()->findFaceKey(pf, pk) && pk.isMeaningful()) {
                parentFaces.push_back({faceCentroid3D(pf), pk});
                outHistory.recordCreatorFeature(pk.creatorFeatureId);
            }
        }
    }

    for (const auto& panel : panels) {
        const int pUid = static_cast<int>(panel.panelUid);

        // 1. Tag seam wall faces explicitly as TopoRole::SubDPanelSeamWall with instanceIndex = panelUid
        TopTools_IndexedMapOfShape seamMap;
        for (const auto& sf : panel.seamWallFaces) {
            if (!sf.IsNull() && sf.ShapeType() == TopAbs_FACE) {
                seamMap.Add(sf);
            }
        }
        for (int s = 1; s <= seamMap.Extent(); ++s) {
            SemanticFaceKey key;
            key.creatorFeatureId = featureId;
            key.role = TopoRole::SubDPanelSeamWall;
            key.profileIndex = 0;
            key.sketchEntityId = s;
            key.instanceIndex = pUid;
            outHistory.setFaceKey(TopoDS::Face(seamMap(s)), key);
        }

        // 2. Tag remaining faces of the panel preserving parent role/region/baseFaceId + instanceIndex = panelUid
        TopTools_IndexedMapOfShape fMap;
        TopExp::MapShapes(panel.shape, TopAbs_FACE, fMap);
        for (int i = 1; i <= fMap.Extent(); ++i) {
            const TopoDS_Face rf = TopoDS::Face(fMap(i));
            if (seamMap.Contains(rf)) continue;

            SemanticFaceKey key;
            const Eigen::Vector3d rc = faceCentroid3D(rf);
            double bestDist = 1e9;
            int bestIdx = -1;
            for (size_t j = 0; j < parentFaces.size(); ++j) {
                const double d = (parentFaces[j].centroid - rc).norm();
                if (d < bestDist) {
                    bestDist = d;
                    bestIdx = static_cast<int>(j);
                }
            }
            if (bestIdx >= 0 && bestDist < 40.0) {
                key = parentFaces[static_cast<size_t>(bestIdx)].key;
                key.instanceIndex = pUid;
            } else {
                key.creatorFeatureId = featureId;
                key.role = TopoRole::SubDOuterSkin;
                key.profileIndex = 0;
                key.sketchEntityId = i;
                key.instanceIndex = pUid;
            }
            outHistory.setFaceKey(rf, key);
        }
    }
}

} // namespace

SplitPanelsFeature::SplitPanelsFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("SplitPanels%1").arg(id))
{
}

std::vector<int> SplitPanelsFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_targetBody) deps.push_back(m_targetBody->id());
    if (m_splitSketch) deps.push_back(m_splitSketch->id());
    return deps;
}

void SplitPanelsFeature::setTargetBody(IFeature* target)
{
    if (m_targetBody != target) {
        m_targetBody = target;
        m_isDirty = true;
    }
}

void SplitPanelsFeature::setSplitSketch(Sketch* sketch)
{
    if (m_splitSketch != sketch) {
        m_splitSketch = sketch;
        m_isDirty = true;
    }
}

void SplitPanelsFeature::setExplicitCurves(const SurfaceBRep::ProjectionPlaneFrame& plane,
                                           const std::vector<SurfaceBRep::SketchCurve2D>& curves)
{
    m_explicitPlane = plane;
    m_explicitCurves = curves;
    m_isDirty = true;
}

void SplitPanelsFeature::setProjectionMode(SurfaceBRep::ProjectionDirectionMode mode)
{
    if (m_projectionMode != mode) {
        m_projectionMode = mode;
        m_isDirty = true;
    }
}

void SplitPanelsFeature::setCustomDirection(const Eigen::Vector3d& dir)
{
    m_customDirection = dir;
    m_isDirty = true;
}

void SplitPanelsFeature::setPanelGapMm(double gapMm)
{
    m_panelGapMm = gapMm;
    m_isDirty = true;
}

void SplitPanelsFeature::setCornerJoinStyle(SurfaceBRep::CornerJoinStyle style)
{
    if (m_cornerJoinStyle != style) {
        m_cornerJoinStyle = style;
        m_isDirty = true;
    }
}

void SplitPanelsFeature::setFuzzyTolMm(double tolMm)
{
    m_fuzzyTolMm = tolMm;
    m_isDirty = true;
}

void SplitPanelsFeature::setPreviousPanels(const std::vector<SurfaceBRep::PanelSignature>& sigs,
                                           uint64_t nextUidSeed)
{
    m_previousPanels = sigs;
    m_nextUidSeed = std::max<uint64_t>(1, nextUidSeed);
}

void SplitPanelsFeature::setPanelCustomName(uint64_t panelUid, const QString& name)
{
    const QString trimmed = name.trimmed();
    if (panelUid == 0) return;
    if (trimmed.isEmpty()) m_panelCustomNames.remove(panelUid);
    else m_panelCustomNames.insert(panelUid, trimmed);
}

QString SplitPanelsFeature::panelCustomName(uint64_t panelUid) const
{
    return m_panelCustomNames.value(panelUid);
}

const SurfaceBRep::SplitPanelPiece* SplitPanelsFeature::findPanelByUid(uint64_t panelUid) const noexcept
{
    for (const auto& p : m_panels) {
        if (p.panelUid == panelUid) return &p;
    }
    return nullptr;
}

bool SplitPanelsFeature::recompute()
{
    m_errorMessage.clear();
    m_diagnosticCode.clear();
    m_openEndpointLocations3D.clear();
    m_openEndpointLocations2D.clear();
    m_measuredGapMinMm = 0.0;
    m_measuredGapMeanMm = 0.0;
    m_measuredGapMaxMm = 0.0;

    if (m_isSuppressed) {
        m_shape = TopoDS_Shape();
        m_panels.clear();
        m_shapeHistory.clear();
        m_isValid = true;
        m_isDirty = false;
        return true;
    }

    if (!m_targetBody || !m_targetBody->hasShape()) {
        m_shape = TopoDS_Shape();
        m_panels.clear();
        m_shapeHistory.clear();
        m_isValid = false;
        m_diagnosticCode = QStringLiteral("ERR_SPLIT_MISSING_TARGET");
        m_errorMessage = QStringLiteral("SplitPanelsFeature requires a valid target body.");
        m_isDirty = false;
        return false;
    }

    SurfaceBRep::SplitPanelsOptions opts;
    if (m_splitSketch) {
        if (m_splitSketch->isDirty()) m_splitSketch->recompute();
        if (!SurfaceTrimFeature::extractProjectionCurvesFromSketch(*m_splitSketch, opts.plane, opts.splitCurves)) {
            m_shape = TopoDS_Shape();
            m_panels.clear();
            m_shapeHistory.clear();
            m_isValid = false;
            m_diagnosticCode = QStringLiteral("ERR_SPLIT_CURVE_INCOMPLETE");
            m_errorMessage = QStringLiteral("Split sketch contains no valid non-construction curves.");
            m_isDirty = false;
            return false;
        }
    } else {
        opts.plane = m_explicitPlane;
        opts.splitCurves = m_explicitCurves;
    }

    opts.projectionMode = m_projectionMode;
    opts.customDirection = m_customDirection;
    opts.panelGapMm = m_panelGapMm;
    opts.cornerJoinStyle = m_cornerJoinStyle;
    opts.fuzzyTolMm = m_fuzzyTolMm;
    opts.previousPanels = m_previousPanels;
    opts.nextUidSeed = m_nextUidSeed;

    const SurfaceBRep::SplitPanelsResult res =
        SurfaceBRep::OcctSurfaceTrimSplitOps::splitPanelsWithGap(m_targetBody->shape(), opts);
    return applyPrecomputedResult(res);
}

bool SplitPanelsFeature::applyPrecomputedResult(const SurfaceBRep::SplitPanelsResult& res)
{
    m_errorMessage.clear();
    m_diagnosticCode.clear();
    m_openEndpointLocations3D = res.openEndpointLocations3D;
    m_openEndpointLocations2D = res.openEndpointLocations2D;
    m_measuredGapMinMm = 0.0;
    m_measuredGapMeanMm = 0.0;
    m_measuredGapMaxMm = 0.0;

    if (!res.ok || res.panels.empty() || !res.allPanelsValid) {
        m_shape = TopoDS_Shape();
        m_panels.clear();
        m_shapeHistory.clear();
        m_isValid = false;
        m_diagnosticCode = QString::fromStdString(res.errorCode.empty()
                                                      ? std::string("ERR_SPLIT_FAILED")
                                                      : res.errorCode);
        m_errorMessage = QString::fromStdString(res.errorMessage);
        m_isDirty = false;
        return false;
    }

    m_panels = res.panels;
    m_shape = res.combinedCompound;
    m_measuredGapMinMm = res.measuredGapMinMm;
    m_measuredGapMeanMm = res.measuredGapMeanMm;
    m_measuredGapMaxMm = res.measuredGapMaxMm;

    m_previousPanels.clear();
    m_previousPanels.reserve(m_panels.size());
    for (const auto& p : m_panels) {
        m_previousPanels.push_back(p.signature);
        if (p.panelUid >= m_nextUidSeed) m_nextUidSeed = p.panelUid + 1;
    }

    populateSplitPanelsHistory(m_id, m_targetBody, m_panels, m_shapeHistory);
    m_isValid = true;
    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
