// libs/TubeCAD.Model/src/Features/SplitBodyFeature.cpp
#include <TubeCAD/Model/Features/SplitBodyFeature.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Model {

namespace {

double signedVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double v = props.Mass();
    return std::isfinite(v) ? v : 0.0;
}

bool makeAlignedBox(const Geometry::Point3& origin,
                    const Geometry::Vector3& xAxis,
                    const Geometry::Vector3& zAxis,
                    double dx, double dy, double dz,
                    TopoDS_Shape& outBox)
{
    if (dx <= 1e-6 || dy <= 1e-6 || dz <= 1e-6) return false;
    const gp_Ax2 ax2(origin.toOcct(), gp_Dir(zAxis.toOcct()), gp_Dir(xAxis.toOcct()));
    BRepPrimAPI_MakeBox maker(ax2, dx, dy, dz);
    maker.Build();
    if (!maker.IsDone() || maker.Shape().IsNull()) return false;
    outBox = maker.Shape();
    return true;
}

bool runNonDestructiveCut(const TopoDS_Shape& base,
                          const TopoDS_Shape& cutter,
                          TopoDS_Shape& outShape,
                          Handle(BRepTools_History)& outHist)
{
    outHist.Nullify();
    BRepAlgoAPI_Cut cut;
    TopTools_ListOfShape args;
    args.Append(base);
    TopTools_ListOfShape tools;
    tools.Append(cutter);
    cut.SetArguments(args);
    cut.SetTools(tools);
    cut.SetFuzzyValue(1e-4);
    cut.SetNonDestructive(Standard_True);
    cut.Build();
    if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) {
        return false;
    }
    outShape = cut.Shape();
    outHist = cut.History();
    return true;
}

int collectValidSolids(const TopoDS_Shape& shape, std::vector<TopoDS_Shape>& outSolids)
{
    int added = 0;
    for (TopExp_Explorer exp(shape, TopAbs_SOLID); exp.More(); exp.Next()) {
        const TopoDS_Solid solid = TopoDS::Solid(exp.Current());
        if (solid.IsNull()) continue;
        if (signedVolume(solid) <= 1e-6) continue;
        if (BRepCheck_Analyzer(solid).IsValid() != Standard_True) continue;
        outSolids.push_back(solid);
        ++added;
    }
    return added;
}

} // namespace

SplitBodyFeature::SplitBodyFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("SplitBody%1").arg(id))
{
}

SplitBodyFeature::~SplitBodyFeature() = default;

std::vector<int> SplitBodyFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_targetBody) deps.push_back(m_targetBody->id());
    return deps;
}

bool SplitBodyFeature::isValid() const
{
    return m_resultBodies.size() >= 2 && !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void SplitBodyFeature::setTargetBody(IFeature* targetBody)
{
    if (m_targetBody != targetBody) { m_targetBody = targetBody; m_isDirty = true; }
}

void SplitBodyFeature::setSplitPlane(const Geometry::Plane& plane)
{
    m_splitPlane = plane;
    m_isDirty = true;
}

void SplitBodyFeature::setClampGapMm(double gapMm)
{
    if (m_clampGapMm != gapMm) { m_clampGapMm = gapMm; m_isDirty = true; }
}

bool SplitBodyFeature::recompute()
{
    m_errorMessage.clear();
    m_resultBodies.clear();
    m_shape = TopoDS_Shape();
    m_shapeHistory.clear();

    auto fail = [this](const QString& msg) {
        m_resultBodies.clear();
        m_shape = TopoDS_Shape();
        m_shapeHistory.clear();
        m_errorMessage = msg;
        m_isDirty = false;
        return false;
    };

    if (!m_targetBody || !m_targetBody->hasShape()) {
        return fail(QStringLiteral("SplitBody requires a valid target body with shape"));
    }
    if (!std::isfinite(m_clampGapMm) || m_clampGapMm < 0.0) {
        return fail(QStringLiteral("SplitBody clampGapMm must be finite and non-negative"));
    }

    const Geometry::Vector3 nRaw = m_splitPlane.normal();
    const Geometry::Vector3 uRaw = m_splitPlane.xAxis();
    const Geometry::Vector3 vRaw = m_splitPlane.yAxis();
    if (nRaw.length() <= 1e-9 || uRaw.length() <= 1e-9 || vRaw.length() <= 1e-9) {
        return fail(QStringLiteral("SplitBody split plane is degenerate"));
    }
    const Geometry::Vector3 nHat = nRaw.normalized();
    const Geometry::Vector3 uHat = uRaw.normalized();
    const Geometry::Vector3 vHat = vRaw.normalized();

    try {
        BRepBuilderAPI_Copy copyMaker(m_targetBody->shape(), Standard_True);
        if (!copyMaker.IsDone() || copyMaker.Shape().IsNull()) {
            return fail(QStringLiteral("Failed to copy target body for SplitBody"));
        }
        const TopoDS_Shape baseCopy = copyMaker.Shape();
        const double volBefore = signedVolume(baseCopy);
        if (volBefore <= 1e-6) {
            return fail(QStringLiteral("SplitBody target body has non-positive volume"));
        }
        FeatureShapeHistory baseCopyHist;
        baseCopyHist.propagateAcrossCopy(m_targetBody->shape(), m_targetBody->shapeHistory(), baseCopy);

        Bnd_Box bbox;
        BRepBndLib::Add(baseCopy, bbox);
        if (bbox.IsVoid()) {
            return fail(QStringLiteral("SplitBody target body has void bounding box"));
        }
        double xmin = 0.0, ymin = 0.0, zmin = 0.0;
        double xmax = 0.0, ymax = 0.0, zmax = 0.0;
        bbox.Get(xmin, ymin, zmin, xmax, ymax, zmax);

        const Geometry::Point3 planeOrigin = m_splitPlane.origin();
        const double halfGap = 0.5 * m_clampGapMm;
        double minW = std::numeric_limits<double>::infinity();
        double maxW = -std::numeric_limits<double>::infinity();
        const double xs[2] = {xmin, xmax};
        const double ys[2] = {ymin, ymax};
        const double zs[2] = {zmin, zmax};
        for (double x : xs) {
            for (double y : ys) {
                for (double z : zs) {
                    const double w = (Geometry::Point3(x, y, z) - planeOrigin).dot(nHat);
                    minW = std::min(minW, w);
                    maxW = std::max(maxW, w);
                }
            }
        }
        if (!(minW < -halfGap - 1e-4 && maxW > halfGap + 1e-4)) {
            return fail(QStringLiteral("Split plane does not intersect target solid body"));
        }

        const Geometry::Point3 center(0.5 * (xmin + xmax), 0.5 * (ymin + ymax), 0.5 * (zmin + zmax));
        const double diag = std::sqrt((xmax - xmin) * (xmax - xmin) +
                                      (ymax - ymin) * (ymax - ymin) +
                                      (zmax - zmin) * (zmax - zmin));
        const Geometry::Vector3 relCenter = center - planeOrigin;
        const double extent = std::max(20.0, 2.0 * diag + std::abs(relCenter.dot(nHat)) + m_clampGapMm + 20.0);

        const Geometry::Point3 projOrigin = planeOrigin
            + uHat * relCenter.dot(uHat)
            + vHat * relCenter.dot(vHat);

        // Cutter removing w <= +halfGap leaves the +N half (w >= +halfGap)
        const Geometry::Point3 cutForPosOrigin = projOrigin - uHat * extent - vHat * extent - nHat * extent;
        TopoDS_Shape cutForPos;
        if (!makeAlignedBox(cutForPosOrigin, uHat, nHat, 2.0 * extent, 2.0 * extent, extent + halfGap, cutForPos)) {
            return fail(QStringLiteral("SplitBody failed to build positive-side half-space cutter"));
        }

        // Cutter removing w >= -halfGap leaves the -N half (w <= -halfGap)
        const Geometry::Point3 cutForNegOrigin = projOrigin - uHat * extent - vHat * extent - nHat * halfGap;
        TopoDS_Shape cutForNeg;
        if (!makeAlignedBox(cutForNegOrigin, uHat, nHat, 2.0 * extent, 2.0 * extent, extent + halfGap, cutForNeg)) {
            return fail(QStringLiteral("SplitBody failed to build negative-side half-space cutter"));
        }

        TopoDS_Shape posShape;
        TopoDS_Shape negShape;
        Handle(BRepTools_History) posCutHist;
        Handle(BRepTools_History) negCutHist;
        if (!runNonDestructiveCut(baseCopy, cutForPos, posShape, posCutHist) ||
            !runNonDestructiveCut(baseCopy, cutForNeg, negShape, negCutHist)) {
            return fail(QStringLiteral("SplitBody half-space Boolean cut failed"));
        }

        std::vector<TopoDS_Shape> posSolids;
        std::vector<TopoDS_Shape> negSolids;
        const int posCount = collectValidSolids(posShape, posSolids);
        const int negCount = collectValidSolids(negShape, negSolids);
        if (posCount == 0 || negCount == 0) {
            return fail(QStringLiteral("Split plane does not intersect target body into two valid solids"));
        }

        BRep_Builder builder;
        TopoDS_Compound posComp;
        TopoDS_Compound negComp;
        builder.MakeCompound(posComp);
        builder.MakeCompound(negComp);

        double totalSplitVol = 0.0;
        for (const auto& s : posSolids) {
            totalSplitVol += signedVolume(s);
            m_resultBodies.push_back(s);
            builder.Add(posComp, s);
        }
        for (const auto& s : negSolids) {
            totalSplitVol += signedVolume(s);
            m_resultBodies.push_back(s);
            builder.Add(negComp, s);
        }

        if (m_resultBodies.size() < 2 || totalSplitVol > volBefore + 1e-2) {
            return fail(QStringLiteral("SplitBody did not produce consistent split halves"));
        }

        FeatureShapeHistory posHist;
        posHist.propagateFromParent(baseCopy, &baseCopyHist, posCutHist, posComp, m_id, TopoRole::SplitCap, -1);
        FeatureShapeHistory negHist;
        negHist.propagateFromParent(baseCopy, &baseCopyHist, negCutHist, negComp, m_id, TopoRole::SplitCap, -1);
        m_shapeHistory.absorbBranchHistory(posComp, posHist);
        m_shapeHistory.absorbBranchHistory(negComp, negHist);

        TopoDS_Compound compound;
        builder.MakeCompound(compound);
        for (const auto& body : m_resultBodies) {
            builder.Add(compound, body);
        }
        m_shape = compound;
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("OCCT SplitBody error: %1").arg(ex.GetMessageString()));
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
