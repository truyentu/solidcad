// libs/TubeCAD.Model/src/Features/BooleanFeature.cpp
#include <TubeCAD/Model/Features/BooleanFeature.h>

#include <BRepAlgoAPI_BooleanOperation.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace TubeCAD::Model {

namespace {

double computePositiveVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    try {
        GProp_GProps props;
        BRepGProp::VolumeProperties(s, props);
        return std::isfinite(props.Mass()) ? props.Mass() : 0.0;
    } catch (const Standard_Failure&) {
        return 0.0;
    }
}

bool hasSolidTopology(const TopoDS_Shape& s)
{
    if (s.IsNull()) return false;
    TopExp_Explorer exp(s, TopAbs_SOLID);
    return exp.More();
}

TopoDS_Shape trySafeUnify(const TopoDS_Shape& candidate, double refVol)
{
    try {
        ShapeUpgrade_UnifySameDomain unifier(candidate, Standard_True, Standard_True, Standard_False);
        unifier.Build();
        const TopoDS_Shape u = unifier.Shape();
        if (!u.IsNull() && hasSolidTopology(u) && BRepCheck_Analyzer(u).IsValid()) {
            const double uVol = computePositiveVolume(u);
            if (uVol > 1e-6 && std::abs(uVol - refVol) <= std::max(1e-2, 0.005 * refVol)) {
                return u;
            }
        }
    } catch (const Standard_Failure&) {
    }
    return candidate;
}

} // namespace

BooleanFeature::BooleanFeature(int id)
    : m_id(id)
    , m_name(QString("Combine%1").arg(id))
{
}

BooleanFeature::~BooleanFeature() = default;

std::vector<int> BooleanFeature::dependencies() const
{
    std::vector<int> deps;
    std::unordered_set<int> seen;
    auto pushUnique = [&](const IFeature* f) {
        if (f && seen.insert(f->id()).second) deps.push_back(f->id());
    };
    pushUnique(m_firstShape);
    pushUnique(m_secondShape);
    for (const IFeature* extra : m_extraToolShapes) pushUnique(extra);
    return deps;
}

std::vector<IFeature*> BooleanFeature::allToolFeatureShapes() const
{
    std::vector<IFeature*> out;
    std::unordered_set<const IFeature*> seen;
    auto push = [&](IFeature* f) {
        if (f && f != m_firstShape && seen.insert(f).second) out.push_back(f);
    };
    push(m_secondShape);
    for (IFeature* extra : m_extraToolShapes) push(extra);
    return out;
}

bool BooleanFeature::recompute()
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

    if (!m_firstShape) return fail(QStringLiteral("No main (first) body assigned"));
    if (!m_firstShape->hasShape()) return fail(QStringLiteral("Main body has no valid geometry"));

    const auto toolFeatures = allToolFeatureShapes();
    std::vector<TopoDS_Shape> toolShapes;
    toolShapes.reserve(toolFeatures.size() + m_externalToolShapes.size());
    for (IFeature* tf : toolFeatures) {
        if (!tf->hasShape()) {
            return fail(QStringLiteral("Tool body '%1' has no valid geometry").arg(tf->name()));
        }
        toolShapes.push_back(tf->shape());
    }
    for (const TopoDS_Shape& ext : m_externalToolShapes) {
        if (!ext.IsNull()) toolShapes.push_back(ext);
    }

    if (toolShapes.empty()) {
        return fail(QStringLiteral("Combine requires at least one distinct tool body or tube"));
    }

    try {
        const TopoDS_Shape& mainShape = m_firstShape->shape();
        TopoDS_Shape candidate;
        Handle(BRepTools_History) lastHistory;

        auto runSingleShot = [&](BRepAlgoAPI_BooleanOperation& op, const TopoDS_Shape& arg,
                                 const std::vector<TopoDS_Shape>& tools,
                                 TopoDS_Shape& outShape, Handle(BRepTools_History)& outHist) -> bool {
            TopTools_ListOfShape argList;
            argList.Append(arg);
            TopTools_ListOfShape toolList;
            for (const auto& t : tools) toolList.Append(t);
            op.SetArguments(argList);
            op.SetTools(toolList);
            op.SetFuzzyValue(1e-4);
            op.SetNonDestructive(Standard_True);
            op.Build();
            if (!op.IsDone() || op.HasErrors() || op.Shape().IsNull()) return false;
            outShape = op.Shape();
            outHist = op.History();
            return true;
        };

        if (m_booleanType == BooleanType::Union || m_booleanType == BooleanType::Cut) {
            bool ok = false;
            if (m_booleanType == BooleanType::Union) {
                BRepAlgoAPI_Fuse fuse;
                ok = runSingleShot(fuse, mainShape, toolShapes, candidate, lastHistory);
            } else {
                BRepAlgoAPI_Cut cut;
                ok = runSingleShot(cut, mainShape, toolShapes, candidate, lastHistory);
            }
            if (!ok && toolShapes.size() > 1) {
                // Sequential fallback when simultaneous multi-tool BOP hits tangent degeneracy
                TopoDS_Shape acc = mainShape;
                ok = true;
                for (size_t i = 0; i < toolShapes.size(); ++i) {
                    TopoDS_Shape stepRes;
                    Handle(BRepTools_History) stepHist;
                    bool stepOk = false;
                    if (m_booleanType == BooleanType::Union) {
                        BRepAlgoAPI_Fuse fuse;
                        stepOk = runSingleShot(fuse, acc, {toolShapes[i]}, stepRes, stepHist);
                    } else {
                        BRepAlgoAPI_Cut cut;
                        stepOk = runSingleShot(cut, acc, {toolShapes[i]}, stepRes, stepHist);
                    }
                    if (!stepOk || computePositiveVolume(stepRes) <= 1e-6) {
                        ok = false;
                        break;
                    }
                    acc = stepRes;
                    lastHistory = stepHist;
                }
                if (ok) candidate = acc;
            }
            if (!ok || candidate.IsNull()) {
                return fail(m_booleanType == BooleanType::Union
                    ? QStringLiteral("Boolean Add (Union) failed")
                    : QStringLiteral("Boolean Subtract (Cut) failed"));
            }
        } else {
            // Intersection (Common): pairwise across 1..N tools
            TopoDS_Shape acc = mainShape;
            for (const auto& t : toolShapes) {
                BRepAlgoAPI_Common common;
                TopoDS_Shape stepRes;
                Handle(BRepTools_History) stepHist;
                if (!runSingleShot(common, acc, {t}, stepRes, stepHist) ||
                    !hasSolidTopology(stepRes) || computePositiveVolume(stepRes) <= 1e-6) {
                    return fail(QStringLiteral("Selected bodies do not intersect (empty common volume)"));
                }
                acc = stepRes;
                lastHistory = stepHist;
            }
            candidate = acc;
        }

        const double vol = computePositiveVolume(candidate);
        if (!hasSolidTopology(candidate) || vol <= 1e-6) {
            return fail(QStringLiteral("Combine produced an empty or degenerate solid"));
        }
        if (!BRepCheck_Analyzer(candidate).IsValid()) {
            return fail(QStringLiteral("Combine result failed B-Rep validity check"));
        }

        const TopoDS_Shape preUnify = candidate;
        if (m_booleanType == BooleanType::Union || m_booleanType == BooleanType::Cut) {
            candidate = trySafeUnify(candidate, vol);
        }

        m_shape = candidate;
        if (!lastHistory.IsNull() && candidate.IsSame(preUnify)) {
            m_shapeHistory.propagateFromParent(
                mainShape, m_firstShape->shapeHistory(), lastHistory, m_shape);
            for (IFeature* tf : toolFeatures) {
                if (tf->shapeHistory()) {
                    m_shapeHistory.mergeToolProvenance(
                        tf->shape(), *tf->shapeHistory(), lastHistory, m_shape);
                }
            }
        } else if (!lastHistory.IsNull()) {
            m_shapeHistory.propagateFromParent(
                mainShape, m_firstShape->shapeHistory(), lastHistory, preUnify);
        }
    } catch (const Standard_Failure& e) {
        return fail(QStringLiteral("OCCT Combine error: %1").arg(e.GetMessageString()));
    }

    m_isDirty = false;
    return true;
}

bool BooleanFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void BooleanFeature::setFirstShape(IFeature* feature)
{
    if (m_firstShape != feature) { m_firstShape = feature; m_isDirty = true; }
}

void BooleanFeature::setSecondShape(IFeature* feature)
{
    if (m_secondShape != feature) { m_secondShape = feature; m_isDirty = true; }
}

void BooleanFeature::setExtraToolShapes(const std::vector<IFeature*>& tools)
{
    m_extraToolShapes.clear();
    for (IFeature* t : tools) {
        if (t && t != m_firstShape && t != m_secondShape &&
            std::find(m_extraToolShapes.begin(), m_extraToolShapes.end(), t) == m_extraToolShapes.end()) {
            m_extraToolShapes.push_back(t);
        }
    }
    m_isDirty = true;
}

void BooleanFeature::addExtraToolShape(IFeature* tool)
{
    if (!tool || tool == m_firstShape || tool == m_secondShape) return;
    if (std::find(m_extraToolShapes.begin(), m_extraToolShapes.end(), tool) == m_extraToolShapes.end()) {
        m_extraToolShapes.push_back(tool);
        m_isDirty = true;
    }
}

bool BooleanFeature::removeExtraToolShape(IFeature* tool)
{
    const auto it = std::find(m_extraToolShapes.begin(), m_extraToolShapes.end(), tool);
    if (it == m_extraToolShapes.end()) return false;
    m_extraToolShapes.erase(it);
    m_isDirty = true;
    return true;
}

void BooleanFeature::setExternalToolShapes(const std::vector<TopoDS_Shape>& shapes,
                                           const std::vector<int>& tubeMemberIds,
                                           const std::vector<QString>& labels)
{
    m_externalToolShapes = shapes;
    m_externalTubeMemberIds = tubeMemberIds;
    m_externalToolLabels = labels;
    m_isDirty = true;
}

bool BooleanFeature::rebindExternalToolShape(int tubeMemberId, const TopoDS_Shape& shape)
{
    if (tubeMemberId <= 0 || shape.IsNull()) return false;
    bool rebound = false;
    for (size_t i = 0; i < m_externalTubeMemberIds.size(); ++i) {
        if (m_externalTubeMemberIds[i] == tubeMemberId && i < m_externalToolShapes.size()) {
            m_externalToolShapes[i] = shape;
            rebound = true;
        }
    }
    if (rebound) m_isDirty = true;
    return rebound;
}

void BooleanFeature::setKeepToolBodies(bool keep)
{
    if (m_keepToolBodies != keep) { m_keepToolBodies = keep; m_isDirty = true; }
}

void BooleanFeature::setBooleanType(BooleanType type)
{
    if (m_booleanType != type) { m_booleanType = type; m_isDirty = true; }
}

} // namespace TubeCAD::Model
