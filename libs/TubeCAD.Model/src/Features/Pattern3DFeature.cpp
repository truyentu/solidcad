// libs/TubeCAD.Model/src/Features/Pattern3DFeature.cpp
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/FeaturePatternOps.h>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>

#include <algorithm>
#include <unordered_set>

namespace TubeCAD::Model {

namespace {

bool runNonDestructiveFuse(const TopoDS_Shape& base,
                           const TopoDS_Shape& tool,
                           TopoDS_Shape& outShape,
                           Handle(BRepTools_History)& outHist)
{
    outHist.Nullify();
    BRepAlgoAPI_Fuse fuse;
    TopTools_ListOfShape args;
    args.Append(base);
    TopTools_ListOfShape tools;
    tools.Append(tool);
    fuse.SetArguments(args);
    fuse.SetTools(tools);
    fuse.SetFuzzyValue(1e-4);
    fuse.SetNonDestructive(Standard_True);
    fuse.Build();
    if (!fuse.IsDone() || fuse.HasErrors() || fuse.Shape().IsNull()) return false;
    outShape = fuse.Shape();
    outHist = fuse.History();
    return true;
}

void stampInstanceProvenance(int featureId,
                             int copyIndex,
                             const TopoDS_Shape& baseCopy,
                             const FeatureShapeHistory& baseCopyHist,
                             const TopoDS_Shape& instShape,
                             FeatureShapeHistory& outHist)
{
    outHist.recordCreatorFeature(featureId);
    TopExp_Explorer expSrc(baseCopy, TopAbs_FACE);
    TopExp_Explorer expDst(instShape, TopAbs_FACE);
    int fIdx = 1;
    for (; expSrc.More() && expDst.More(); expSrc.Next(), expDst.Next(), ++fIdx) {
        SemanticFaceKey pk;
        if (baseCopyHist.findFaceKey(TopoDS::Face(expSrc.Current()), pk) && pk.isMeaningful()) {
            outHist.setFaceKey(TopoDS::Face(expDst.Current()),
                               {featureId, pk.role, pk.profileIndex, pk.sketchEntityId, copyIndex});
        } else {
            outHist.setFaceKey(TopoDS::Face(expDst.Current()),
                               {featureId, TopoRole::GenericFace, -1, fIdx, copyIndex});
        }
    }
}

} // namespace

Pattern3DFeature::Pattern3DFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("Pattern3D%1").arg(id))
{
}

Pattern3DFeature::~Pattern3DFeature() = default;

std::vector<int> Pattern3DFeature::dependencies() const
{
    std::vector<int> deps;
    std::unordered_set<int> seen;
    if (m_targetBody && seen.insert(m_targetBody->id()).second) deps.push_back(m_targetBody->id());
    for (const IFeature* s : m_seedFeatures) {
        if (s && seen.insert(s->id()).second) deps.push_back(s->id());
    }
    return deps;
}

bool Pattern3DFeature::isValid() const
{
    return !m_resultBodies.empty() && !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void Pattern3DFeature::setTargetBody(IFeature* targetBody)
{
    if (m_targetBody != targetBody) { m_targetBody = targetBody; m_isDirty = true; }
}

void Pattern3DFeature::setMode(Pattern3DMode mode)
{
    if (m_mode != mode) { m_mode = mode; m_isDirty = true; }
}

void Pattern3DFeature::setScope(PatternScope scope)
{
    if (m_scope != scope) { m_scope = scope; m_isDirty = true; }
}

void Pattern3DFeature::setSeedFeatures(const std::vector<IFeature*>& seeds)
{
    m_seedFeatures.clear();
    for (IFeature* s : seeds) {
        if (s && std::find(m_seedFeatures.begin(), m_seedFeatures.end(), s) == m_seedFeatures.end()) {
            m_seedFeatures.push_back(s);
        }
    }
    m_isDirty = true;
}

void Pattern3DFeature::addSeedFeature(IFeature* seed)
{
    if (!seed) return;
    if (std::find(m_seedFeatures.begin(), m_seedFeatures.end(), seed) == m_seedFeatures.end()) {
        m_seedFeatures.push_back(seed);
        m_isDirty = true;
    }
}

bool Pattern3DFeature::removeSeedFeature(IFeature* seed)
{
    const auto it = std::find(m_seedFeatures.begin(), m_seedFeatures.end(), seed);
    if (it == m_seedFeatures.end()) return false;
    m_seedFeatures.erase(it);
    m_isDirty = true;
    return true;
}

void Pattern3DFeature::setMirrorPlane(const Geometry::Plane& plane) { m_mirrorPlane = plane; m_isDirty = true; }
void Pattern3DFeature::setLinearDirection(const Geometry::Vector3& direction) { m_linearDirection = direction; m_isDirty = true; }
void Pattern3DFeature::setLinearSpacingMm(double spacingMm) { if (m_linearSpacingMm != spacingMm) { m_linearSpacingMm = spacingMm; m_isDirty = true; } }
void Pattern3DFeature::setCount(int count) { if (m_count != count) { m_count = count; m_isDirty = true; } }

void Pattern3DFeature::setDirection2Enabled(bool enabled) { if (m_dir2Enabled != enabled) { m_dir2Enabled = enabled; m_isDirty = true; } }
void Pattern3DFeature::setLinearDirection2(const Geometry::Vector3& direction) { m_linearDirection2 = direction; m_isDirty = true; }
void Pattern3DFeature::setLinearSpacing2Mm(double spacingMm) { if (m_linearSpacing2Mm != spacingMm) { m_linearSpacing2Mm = spacingMm; m_isDirty = true; } }
void Pattern3DFeature::setCount2(int count2) { if (m_count2 != count2) { m_count2 = count2; m_isDirty = true; } }

void Pattern3DFeature::setSkippedIndices(const std::vector<int>& indices)
{
    m_skippedIndices.clear();
    for (int idx : indices) {
        if (idx > 0 && std::find(m_skippedIndices.begin(), m_skippedIndices.end(), idx) == m_skippedIndices.end()) {
            m_skippedIndices.push_back(idx);
        }
    }
    m_isDirty = true;
}

bool Pattern3DFeature::isIndexSkipped(int flatIndex) const
{
    return std::find(m_skippedIndices.begin(), m_skippedIndices.end(), flatIndex) != m_skippedIndices.end();
}

void Pattern3DFeature::setAxisOrigin(const Geometry::Point3& origin) { m_axisOrigin = origin; m_isDirty = true; }
void Pattern3DFeature::setAxisDirection(const Geometry::Vector3& direction) { m_axisDirection = direction; m_isDirty = true; }
void Pattern3DFeature::setTotalAngleDeg(double angleDeg) { if (m_totalAngleDeg != angleDeg) { m_totalAngleDeg = angleDeg; m_isDirty = true; } }
void Pattern3DFeature::setEqualSpacing(bool equalSpacing) { if (m_equalSpacing != equalSpacing) { m_equalSpacing = equalSpacing; m_isDirty = true; } }
void Pattern3DFeature::setFuseWithParent(bool fuse) { if (m_fuseWithParent != fuse) { m_fuseWithParent = fuse; m_isDirty = true; } }
void Pattern3DFeature::setAxisTopoRef(const TopoRef& ref) { m_axisTopoRef = ref; m_isDirty = true; }
void Pattern3DFeature::setMirrorFaceRef(const TopoRef& ref) { m_mirrorFaceRef = ref; m_isDirty = true; }

bool Pattern3DFeature::recompute()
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
        return fail(QStringLiteral("Pattern3D requires a valid target body with shape"));
    }

    try {
        BRepBuilderAPI_Copy copyMaker(m_targetBody->shape(), Standard_True);
        if (!copyMaker.IsDone() || copyMaker.Shape().IsNull()) {
            return fail(QStringLiteral("Failed to copy target body for Pattern3D"));
        }
        const TopoDS_Shape baseCopy = copyMaker.Shape();
        if (FeaturePatternOps::signedVolume(baseCopy) <= 1e-6) {
            return fail(QStringLiteral("Pattern3D target body has non-positive volume"));
        }

        std::vector<PatternInstanceTransform> transforms;
        QString trsfErr;
        if (!FeaturePatternOps::buildInstanceTransforms(*this, transforms, trsfErr)) {
            return fail(trsfErr.isEmpty() ? QStringLiteral("Pattern3D failed to build instance transforms") : trsfErr);
        }

        FeatureShapeHistory baseCopyHist;
        baseCopyHist.propagateAcrossCopy(m_targetBody->shape(), m_targetBody->shapeHistory(), baseCopy);

        if (m_scope == PatternScope::Features) {
            TopoDS_Shape result;
            FeatureShapeHistory outHist;
            QString fpErr;
            if (!FeaturePatternOps::applyFeaturePatternOnBody(*this, baseCopy, baseCopyHist, transforms, result, outHist, fpErr)) {
                return fail(fpErr);
            }
            m_shapeHistory = std::move(outHist);
            m_resultBodies.push_back(result);
            m_shape = result;
            m_isDirty = false;
            return true;
        }

        std::vector<TopoDS_Shape> copies;
        copies.reserve(transforms.size());
        for (const auto& xf : transforms) {
            TopoDS_Shape inst;
            if (!FeaturePatternOps::safeTransformShape(baseCopy, xf.trsf, xf.isMirror, inst)) {
                return fail(QStringLiteral("Pattern3D transform failed at instance %1").arg(xf.flatIndex));
            }
            copies.push_back(inst);
        }
        if (copies.empty()) return fail(QStringLiteral("Pattern3D produced no patterned instances"));

        if (m_fuseWithParent) {
            TopoDS_Shape fused = baseCopy;
            FeatureShapeHistory workingHist = baseCopyHist;
            for (size_t i = 0; i < copies.size(); ++i) {
                TopoDS_Shape nextFused;
                Handle(BRepTools_History) fuseHist;
                if (!runNonDestructiveFuse(fused, copies[i], nextFused, fuseHist)) {
                    return fail(QStringLiteral("Pattern3D Boolean fuse failed at copy %1").arg(i + 1));
                }
                FeatureShapeHistory instHist;
                stampInstanceProvenance(m_id, static_cast<int>(i), baseCopy, baseCopyHist, copies[i], instHist);
                FeatureShapeHistory nextHist;
                nextHist.propagateFromParent(fused, &workingHist, fuseHist, nextFused);
                nextHist.mergeToolProvenance(copies[i], instHist, fuseHist, nextFused);
                fused = nextFused;
                workingHist = std::move(nextHist);
            }
            if (BRepCheck_Analyzer(fused).IsValid() != Standard_True || FeaturePatternOps::signedVolume(fused) <= 1e-6) {
                return fail(QStringLiteral("Pattern3D fused shape failed B-Rep validity check"));
            }
            m_shapeHistory = std::move(workingHist);
            m_resultBodies.push_back(fused);
            m_shape = fused;
        } else {
            m_resultBodies = std::move(copies);
            for (size_t i = 0; i < m_resultBodies.size(); ++i) {
                stampInstanceProvenance(m_id, static_cast<int>(i), baseCopy, baseCopyHist, m_resultBodies[i], m_shapeHistory);
            }
            if (m_resultBodies.size() == 1) {
                m_shape = m_resultBodies.front();
            } else {
                BRep_Builder builder;
                TopoDS_Compound compound;
                builder.MakeCompound(compound);
                for (const auto& body : m_resultBodies) builder.Add(compound, body);
                m_shape = compound;
            }
        }
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("OCCT Pattern3D error: %1").arg(ex.GetMessageString()));
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
