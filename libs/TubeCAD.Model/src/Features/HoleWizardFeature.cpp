// libs/TubeCAD.Model/src/Features/HoleWizardFeature.cpp
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

double shapeVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double vol = std::abs(props.Mass());
    return std::isfinite(vol) ? vol : 0.0;
}

bool hasValidSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    TopExp_Explorer exp(shape, TopAbs_SOLID);
    return exp.More() && (BRepCheck_Analyzer(shape).IsValid() == Standard_True);
}

double computeThroughAllDepth(const TopoDS_Shape& targetShape,
                              const Eigen::Vector3d& entryPoint,
                              const Eigen::Vector3d& unitAxis)
{
    Bnd_Box bbox;
    BRepBndLib::Add(targetShape, bbox);
    if (bbox.IsVoid()) return 0.0;

    double xmin = 0.0, ymin = 0.0, zmin = 0.0;
    double xmax = 0.0, ymax = 0.0, zmax = 0.0;
    bbox.Get(xmin, ymin, zmin, xmax, ymax, zmax);

    double maxProj = 0.0;
    for (int ix = 0; ix < 2; ++ix) {
        for (int iy = 0; iy < 2; ++iy) {
            for (int iz = 0; iz < 2; ++iz) {
                const Eigen::Vector3d corner(ix ? xmax : xmin, iy ? ymax : ymin, iz ? zmax : zmin);
                const double proj = (corner - entryPoint).dot(unitAxis);
                if (proj > maxProj) maxProj = proj;
            }
        }
    }
    return maxProj + 2.0;
}

} // namespace

const std::vector<MetricBoltSpec>& metricBoltCatalog()
{
    // ISO 273 clearance, ISO 2306 coarse tap drill, DIN 974-1 cbore, ISO 10642 csink, DIN 3124 socket OD.
    static const std::vector<MetricBoltSpec> kCatalog = {
        {"M5",   5.0,  5.5,  4.2, 10.0,  5.4, 10.4, 90.0, 12.0},
        {"M6",   6.0,  6.6,  5.0, 11.0,  6.4, 12.6, 90.0, 14.5},
        {"M8",   8.0,  9.0,  6.8, 15.0,  8.6, 16.8, 90.0, 18.0},
        {"M10", 10.0, 11.0,  8.5, 18.0, 10.6, 21.0, 90.0, 22.0},
        {"M12", 12.0, 13.5, 10.2, 20.0, 12.6, 25.0, 90.0, 26.0},
        {"M14", 14.0, 15.5, 12.0, 24.0, 14.6, 28.0, 90.0, 29.5},
        {"M16", 16.0, 17.5, 14.0, 26.0, 16.6, 31.0, 90.0, 32.0},
        {"M20", 20.0, 22.0, 17.5, 33.0, 20.6, 37.0, 90.0, 40.0},
    };
    return kCatalog;
}

const MetricBoltSpec* lookupMetricBoltSpec(const QString& sizeName)
{
    const QString key = sizeName.trimmed().toUpper();
    for (const auto& spec : metricBoltCatalog()) {
        if (key == QLatin1String(spec.name)) return &spec;
    }
    return nullptr;
}

HoleWizardFeature::HoleWizardFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("Hole%1").arg(id))
{
}

HoleWizardFeature::~HoleWizardFeature() = default;

std::vector<int> HoleWizardFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_targetBody) deps.push_back(m_targetBody->id());
    if (m_positionSketch) deps.push_back(m_positionSketch->id());
    return deps;
}

bool HoleWizardFeature::isValid() const
{
    return m_errorMessage.isEmpty() && !m_shape.IsNull();
}

void HoleWizardFeature::setTargetBody(IFeature* targetBody)
{
    if (m_targetBody != targetBody) { m_targetBody = targetBody; m_isDirty = true; }
}

void HoleWizardFeature::setHoleType(HoleType type)
{
    if (m_holeType != type) { m_holeType = type; m_isDirty = true; }
}

void HoleWizardFeature::setBoltSize(const QString& sizeName)
{
    if (m_boltSize != sizeName) { m_boltSize = sizeName; m_isDirty = true; }
}

void HoleWizardFeature::setClearanceFit(HoleClearanceFit fit)
{
    if (m_clearanceFit != fit) { m_clearanceFit = fit; m_isDirty = true; }
}

void HoleWizardFeature::setPositionMode(HolePositionMode mode)
{
    if (m_positionMode != mode) { m_positionMode = mode; m_isDirty = true; }
}

void HoleWizardFeature::setHostSupport(const HoleHostSupport& support)
{
    m_hostSupport = support;
    m_isDirty = true;
}

void HoleWizardFeature::setLocalUVPositions(const std::vector<Eigen::Vector2d>& uvPositions)
{
    m_localUVPositions = uvPositions;
    m_isDirty = true;
}

void HoleWizardFeature::setTwoEdgeOffset(const std::optional<HoleEdgeOffsetConstraint>& constraint)
{
    m_twoEdgeOffset = constraint;
    m_isDirty = true;
}

void HoleWizardFeature::setPositionSketch(Sketch* sketch)
{
    if (m_positionSketch != sketch) { m_positionSketch = sketch; m_isDirty = true; }
}

void HoleWizardFeature::setEntryPoint(const Eigen::Vector3d& entryPointWorld)
{
    m_entryPointWorld = entryPointWorld;
    m_extraEntryPointsWorld.clear();
    m_isDirty = true;
}

void HoleWizardFeature::setEntryPoints(const std::vector<Eigen::Vector3d>& pointsWorld)
{
    m_extraEntryPointsWorld.clear();
    if (!pointsWorld.empty()) {
        m_entryPointWorld = pointsWorld.front();
        for (size_t i = 1; i < pointsWorld.size(); ++i) {
            m_extraEntryPointsWorld.push_back(pointsWorld[i]);
        }
    }
    m_isDirty = true;
}

void HoleWizardFeature::addEntryPoint(const Eigen::Vector3d& pointWorld)
{
    m_extraEntryPointsWorld.push_back(pointWorld);
    m_isDirty = true;
}

std::vector<Eigen::Vector3d> HoleWizardFeature::entryPoints() const
{
    std::vector<Eigen::Vector3d> all;
    all.reserve(1 + m_extraEntryPointsWorld.size());
    all.push_back(m_entryPointWorld);
    all.insert(all.end(), m_extraEntryPointsWorld.begin(), m_extraEntryPointsWorld.end());
    return all;
}

void HoleWizardFeature::setHoleAxis(const Eigen::Vector3d& axisIntoBody)
{
    m_holeAxisIntoBody = axisIntoBody;
    m_isDirty = true;
}

void HoleWizardFeature::setDepth(double depthMm)
{
    if (m_depthMm != depthMm) { m_depthMm = depthMm; m_isDirty = true; }
}

void HoleWizardFeature::setThroughAll(bool throughAll)
{
    if (m_throughAll != throughAll) { m_throughAll = throughAll; m_isDirty = true; }
}

void HoleWizardFeature::setCustomDiameter(double diameterMm)
{
    if (m_customDiameterMm != diameterMm) { m_customDiameterMm = diameterMm; m_isDirty = true; }
}

void HoleWizardFeature::setSocketLength(double socketLengthMm)
{
    if (std::isfinite(socketLengthMm) && socketLengthMm > 1.1) {
        m_socketLengthMm = socketLengthMm;
    }
}

double HoleWizardFeature::effectiveHoleDiameterMm() const
{
    if (std::isfinite(m_customDiameterMm) && m_customDiameterMm > 1e-6) {
        return m_customDiameterMm;
    }
    const MetricBoltSpec* spec = lookupMetricBoltSpec(m_boltSize);
    if (!spec) return 11.0;
    if (m_holeType == HoleType::Tapped) return spec->tapDrillDiaMm;
    return HoleWizardHostOps::iso273ClearanceDiameterMm(m_boltSize, m_clearanceFit);
}

double HoleWizardFeature::socketClearanceRadiusMm() const
{
    if (const MetricBoltSpec* spec = lookupMetricBoltSpec(m_boltSize)) {
        return 0.5 * spec->din3124SocketOdMm + 2.0;
    }
    return effectiveHoleDiameterMm() + 2.0;
}

TopoDS_Shape HoleWizardFeature::buildVirtualSocketSolid(double socketLengthMm) const
{
    constexpr double kFlangeOffsetMm = 1.0;
    const double axisLen = m_holeAxisIntoBody.norm();
    const double r = socketClearanceRadiusMm();
    if (!m_entryPointWorld.allFinite() || !m_holeAxisIntoBody.allFinite() ||
        !std::isfinite(axisLen) || axisLen <= 1e-9 ||
        !std::isfinite(socketLengthMm) || socketLengthMm <= kFlangeOffsetMm + 0.1 || r <= 1e-3) {
        return TopoDS_Shape();
    }
    const Eigen::Vector3d outward = -(m_holeAxisIntoBody / axisLen);
    const Eigen::Vector3d startPt = m_entryPointWorld + kFlangeOffsetMm * outward;
    try {
        const gp_Ax2 ax2(gp_Pnt(startPt.x(), startPt.y(), startPt.z()),
                         gp_Dir(outward.x(), outward.y(), outward.z()));
        BRepPrimAPI_MakeCylinder cyl(ax2, r, socketLengthMm - kFlangeOffsetMm);
        cyl.Build();
        return cyl.IsDone() ? cyl.Shape() : TopoDS_Shape();
    } catch (const Standard_Failure&) {
        return TopoDS_Shape();
    }
}

bool HoleWizardFeature::recompute()
{
    m_errorMessage.clear();
    m_shape = TopoDS_Shape();
    m_shapeHistory.clear();

    auto fail = [this](const QString& msg) {
        m_shape = TopoDS_Shape();
        m_errorMessage = msg;
        m_isDirty = false;
        return false;
    };

    if (!m_targetBody || !m_targetBody->hasShape()) {
        return fail(QStringLiteral("HoleWizard requires a valid target body with shape"));
    }

    if (m_positionMode != HolePositionMode::LegacyWorldPoints) {
        if (m_positionMode == HolePositionMode::PositionSketch2D && m_positionSketch && m_positionSketch->isDirty()) {
            m_positionSketch->recompute();
        }
        const ResolvedHoleEntries resolved = HoleWizardHostOps::resolveLiveEntries(
            m_positionMode, *m_targetBody, m_hostSupport, m_localUVPositions, m_twoEdgeOffset, m_positionSketch);
        if (!resolved.ok || resolved.entryPointsWorld.empty()) {
            return fail(resolved.errorMessage.isEmpty()
                ? QStringLiteral("HoleWizard failed to resolve parametric host entries")
                : resolved.errorMessage);
        }
        m_entryPointWorld = resolved.entryPointsWorld.front();
        m_extraEntryPointsWorld.assign(
            resolved.entryPointsWorld.begin() + 1, resolved.entryPointsWorld.end());
        m_holeAxisIntoBody = resolved.holeAxisIntoBody;
    }

    const MetricBoltSpec* spec = lookupMetricBoltSpec(m_boltSize);
    if (!spec && (!std::isfinite(m_customDiameterMm) || m_customDiameterMm <= 1e-6)) {
        return fail(QStringLiteral("Unknown metric bolt size '%1'").arg(m_boltSize));
    }

    const double axisLen = m_holeAxisIntoBody.norm();
    if (!m_entryPointWorld.allFinite() || !m_holeAxisIntoBody.allFinite() ||
        !std::isfinite(axisLen) || axisLen <= 1e-9) {
        return fail(QStringLiteral("Hole entry point or axis direction is invalid"));
    }

    const Eigen::Vector3d uAxis = m_holeAxisIntoBody / axisLen;
    const double holeDia = effectiveHoleDiameterMm();
    if (!std::isfinite(holeDia) || holeDia <= 1e-4) {
        return fail(QStringLiteral("Effective hole diameter must be positive"));
    }

    try {
        const double effDepth = m_throughAll
            ? computeThroughAllDepth(m_targetBody->shape(), m_entryPointWorld, uAxis)
            : m_depthMm;
        if (!std::isfinite(effDepth) || effDepth <= 1e-4) {
            return fail(QStringLiteral("Hole depth must be a finite value greater than 1e-4 mm"));
        }

        constexpr double kOvershoot = 0.5;
        constexpr double kHeadOvershoot = 0.7;
        const double rHole = 0.5 * holeDia;
        const gp_Dir dirInto(uAxis.x(), uAxis.y(), uAxis.z());

        // Apply sequential cuts with default-constructed BRepAlgoAPI_Cut so
        // SetNonDestructive(Standard_True) and SetFuzzyValue(1e-4) take effect before Build().
        auto runNonDestructiveCut = [](const TopoDS_Shape& base,
                                       const FeatureShapeHistory* baseHist,
                                       const TopoDS_Shape& tool,
                                       int holeFeatId,
                                       int holeIdx,
                                       TopoDS_Shape& outShape,
                                       FeatureShapeHistory& outHist) -> bool {
            BRepAlgoAPI_Cut cut;
            TopTools_ListOfShape args;
            args.Append(base);
            TopTools_ListOfShape tools;
            tools.Append(tool);
            cut.SetArguments(args);
            cut.SetTools(tools);
            cut.SetFuzzyValue(1e-4);
            cut.SetNonDestructive(Standard_True);
            cut.Build();
            if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) {
                return false;
            }
            outShape = cut.Shape();
            outHist.propagateFromParent(
                base, baseHist, cut.History(), outShape, holeFeatId, TopoRole::HoleCylindricalWall, holeIdx);
            return true;
        };

        TopoDS_Shape result = m_targetBody->shape();
        FeatureShapeHistory curHist;
        const FeatureShapeHistory* curHistPtr = m_targetBody->shapeHistory();
        const auto allPts = entryPoints();
        for (size_t hIdx = 0; hIdx < allPts.size(); ++hIdx) {
            const Eigen::Vector3d& holePt = allPts[hIdx];
            if (!holePt.allFinite()) continue;
            const int holeOrdinal = static_cast<int>(hIdx);
            const double ptDepth = m_throughAll
                ? computeThroughAllDepth(result, holePt, uAxis)
                : m_depthMm;
            const Eigen::Vector3d ptShank = holePt - kOvershoot * uAxis;
            BRepPrimAPI_MakeCylinder ptShankMaker(
                gp_Ax2(gp_Pnt(ptShank.x(), ptShank.y(), ptShank.z()), dirInto),
                rHole, ptDepth + kOvershoot);
            ptShankMaker.Build();
            if (!ptShankMaker.IsDone()) return fail(QStringLiteral("Failed to build hole shank cylinder"));

            TopoDS_Shape nextRes;
            FeatureShapeHistory nextHist;
            if (!runNonDestructiveCut(result, curHistPtr, ptShankMaker.Shape(), m_id, holeOrdinal, nextRes, nextHist)) {
                return fail(QStringLiteral("HoleWizard shank Boolean cut failed"));
            }
            result = nextRes;
            curHist = std::move(nextHist);
            curHistPtr = &curHist;

            if (m_holeType == HoleType::Counterbore && spec) {
                const double rCbore = 0.5 * spec->cboreDiaMm;
                const double dCbore = std::min(spec->cboreDepthMm, ptDepth);
                if (rCbore > rHole + 1e-3 && dCbore > 1e-4) {
                    const Eigen::Vector3d ptHead = holePt - kHeadOvershoot * uAxis;
                    BRepPrimAPI_MakeCylinder cbMaker(
                        gp_Ax2(gp_Pnt(ptHead.x(), ptHead.y(), ptHead.z()), dirInto),
                        rCbore, dCbore + kHeadOvershoot);
                    cbMaker.Build();
                    TopoDS_Shape headRes;
                    FeatureShapeHistory headHist;
                    if (!cbMaker.IsDone() || !runNonDestructiveCut(result, curHistPtr, cbMaker.Shape(), m_id, holeOrdinal, headRes, headHist)) {
                        return fail(QStringLiteral("HoleWizard head Boolean cut failed"));
                    }
                    result = headRes;
                    curHist = std::move(headHist);
                    curHistPtr = &curHist;
                }
            } else if (m_holeType == HoleType::Countersink && spec) {
                const double rCsink = 0.5 * spec->csinkDiaMm;
                const double tanHalf = std::tan(0.5 * spec->csinkAngleDeg * kPi / 180.0);
                if (rCsink > rHole + 1e-3 && std::isfinite(tanHalf) && tanHalf > 1e-4) {
                    const double csinkDepth = (rCsink - rHole) / tanHalf;
                    const double extra = std::min(0.4, 0.5 * rHole / tanHalf);
                    const double maxConeS = std::min(ptDepth, csinkDepth + extra);
                    const double rTop = rCsink + kHeadOvershoot * tanHalf;
                    const double rBot = std::max(1e-4, rCsink - maxConeS * tanHalf);
                    const Eigen::Vector3d ptHead = holePt - kHeadOvershoot * uAxis;
                    BRepPrimAPI_MakeCone coneMaker(
                        gp_Ax2(gp_Pnt(ptHead.x(), ptHead.y(), ptHead.z()), dirInto),
                        rTop, rBot, maxConeS + kHeadOvershoot);
                    coneMaker.Build();
                    TopoDS_Shape headRes;
                    FeatureShapeHistory headHist;
                    if (!coneMaker.IsDone() || !runNonDestructiveCut(result, curHistPtr, coneMaker.Shape(), m_id, holeOrdinal, headRes, headHist)) {
                        return fail(QStringLiteral("HoleWizard head Boolean cut failed"));
                    }
                    result = headRes;
                    curHist = std::move(headHist);
                    curHistPtr = &curHist;
                }
            }
        }
        if (!hasValidSolid(result)) {
            return fail(QStringLiteral("HoleWizard cut produced an invalid B-Rep solid"));
        }

        const double volBefore = shapeVolume(m_targetBody->shape());
        const double volAfter = shapeVolume(result);
        if (!(volAfter < volBefore - 1e-3)) {
            return fail(QStringLiteral("HoleWizard tool did not remove material from target body"));
        }

        m_shapeHistory = std::move(curHist);
        m_shape = result;
    } catch (const Standard_Failure& e) {
        return fail(QStringLiteral("OCCT HoleWizard error: %1").arg(e.GetMessageString()));
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
