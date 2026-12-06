// libs/TubeCAD.Model/src/Features/LoftFeature.cpp
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>

#include <cmath>
#include <unordered_set>

namespace TubeCAD::Model {

namespace {

double computeVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double v = std::abs(props.Mass());
    return std::isfinite(v) ? v : 0.0;
}

bool validateOrFixSolid(TopoDS_Shape& shape)
{
    auto ok = [](const TopoDS_Shape& s) {
        if (s.IsNull()) return false;
        TopExp_Explorer exp(s, TopAbs_SOLID);
        return exp.More() && BRepCheck_Analyzer(s).IsValid() == Standard_True && computeVolume(s) > 1e-6;
    };
    if (ok(shape)) return true;
    if (shape.IsNull()) return false;
    ShapeFix_Shape fixer(shape);
    fixer.SetPrecision(1e-4);
    fixer.SetMaxTolerance(1e-2);
    fixer.Perform();
    const TopoDS_Shape fixed = fixer.Shape();
    if (ok(fixed)) { shape = fixed; return true; }
    return false;
}

bool planesAreCoplanar(const Geometry::Plane& a, const Geometry::Plane& b)
{
    const double dot = std::abs(a.normal().dot(b.normal()));
    if (dot < 1.0 - 1e-6) return false;
    return a.distance(b.origin()) <= 1e-4;
}

} // namespace

LoftFeature::LoftFeature(int id)
    : m_id(id), m_name(QStringLiteral("Loft%1").arg(id)) {}

LoftFeature::~LoftFeature() = default;

std::vector<int> LoftFeature::dependencies() const
{
    std::vector<int> deps;
    std::unordered_set<int> seen;
    for (Sketch* sk : m_sectionSketches) {
        if (sk && seen.insert(sk->id()).second) deps.push_back(sk->id());
    }
    for (Sketch* gs : m_guideSketches) {
        if (gs && seen.insert(gs->id()).second) deps.push_back(gs->id());
    }
    if (m_mergeTargetFeature && seen.insert(m_mergeTargetFeature->id()).second) {
        deps.push_back(m_mergeTargetFeature->id());
    }
    return deps;
}

bool LoftFeature::isValid() const { return m_errorMessage.isEmpty() && !m_shape.IsNull(); }

void LoftFeature::setSectionSketches(const std::vector<Sketch*>& sketches) { m_sectionSketches = sketches; m_isDirty = true; }

void LoftFeature::addSectionSketch(Sketch* sketch) { if (sketch) { m_sectionSketches.push_back(sketch); m_isDirty = true; } }

void LoftFeature::clearSectionSketches() { if (!m_sectionSketches.empty()) { m_sectionSketches.clear(); m_isDirty = true; } }

void LoftFeature::setRuled(bool ruled) { if (m_ruled != ruled) { m_ruled = ruled; m_isDirty = true; } }

bool LoftFeature::recompute()
{
    m_errorMessage.clear();
    m_shape = TopoDS_Shape();
    m_computedConnectorPts.clear();

    if (m_sectionSketches.size() < 2) {
        m_errorMessage = QStringLiteral("Loft requires at least two section sketches");
        m_isDirty = false;
        return false;
    }

    std::unordered_set<const Sketch*> seen;
    for (Sketch* sk : m_sectionSketches) {
        if (!sk) { m_errorMessage = QStringLiteral("Loft contains a null section sketch"); m_isDirty = false; return false; }
        if (!seen.insert(sk).second) { m_errorMessage = QStringLiteral("Loft section sketches must be distinct"); m_isDirty = false; return false; }
    }

    for (Sketch* sk : m_sectionSketches) {
        if (sk->isDirty() && !sk->recompute()) {
            m_errorMessage = QStringLiteral("Section sketch recompute failed: ") + sk->errorMessage();
            m_isDirty = false;
            return false;
        }
        if (sk->hostSupportState() != TopoRefState::Valid) {
            m_errorMessage = QStringLiteral("WARN_MISSING_TOPOREF: Section sketch host support is unresolved");
            m_isDirty = false;
            return false;
        }
        if (!sk->isClosed()) {
            m_errorMessage = QStringLiteral("Loft section sketch is not closed");
            m_isDirty = false;
            return false;
        }
    }
    for (Sketch* gs : m_guideSketches) {
        if (gs && gs->isDirty()) gs->recompute();
    }

    for (size_t i = 0; i < m_sectionSketches.size(); ++i) {
        for (size_t j = 0; j < i; ++j) {
            if (planesAreCoplanar(m_sectionSketches[j]->plane(), m_sectionSketches[i]->plane())) {
                m_errorMessage = QStringLiteral("Loft section sketches must lie on distinct planes");
                m_isDirty = false;
                return false;
            }
        }
    }

    try {
        QString enhancedErr;
        TopoDS_Shape candidate = LoftGuideAndConnectorOps::buildEnhancedLoftSolid(
            m_sectionSketches, m_connectorPhaseOffsets,
            m_startConstraint, m_endConstraint, m_guideSketches, m_ruled,
            &m_computedConnectorPts, &enhancedErr);

        // Fallback to classic raw OCCT ThruSections when no guides/constraints were requested
        if (candidate.IsNull() && m_guideSketches.empty() &&
            m_startConstraint == LoftEndConstraint::None && m_endConstraint == LoftEndConstraint::None) {
            BRepOffsetAPI_ThruSections loft(Standard_True, m_ruled ? Standard_True : Standard_False);
            loft.CheckCompatibility(Standard_True);
            for (Sketch* sk : m_sectionSketches) {
                const TopoDS_Face face = sk->toFace();
                const TopoDS_Wire outerWire = face.IsNull() ? sk->toWire() : BRepTools::OuterWire(face);
                if (outerWire.IsNull()) {
                    m_errorMessage = QStringLiteral("Failed to extract outer wire from loft section sketch");
                    m_isDirty = false;
                    return false;
                }
                loft.AddWire(outerWire);
            }
            loft.Build();
            if (loft.IsDone() && !loft.Shape().IsNull()) {
                candidate = loft.Shape();
            }
        }

        if (!validateOrFixSolid(candidate)) {
            m_errorMessage = enhancedErr.isEmpty()
                ? QStringLiteral("Loft produced an invalid or zero-volume solid")
                : enhancedErr;
            m_isDirty = false;
            return false;
        }

        if (m_mergeResult && m_mergeTargetFeature && !m_mergeTargetFeature->isSuppressed() && m_mergeTargetFeature->hasShape()) {
            BRepAlgoAPI_Fuse fuse;
            TopTools_ListOfShape fa, ft;
            fa.Append(m_mergeTargetFeature->shape());
            ft.Append(candidate);
            fuse.SetArguments(fa);
            fuse.SetTools(ft);
            fuse.SetFuzzyValue(1e-4);
            fuse.SetNonDestructive(Standard_True);
            fuse.Build();
            if (fuse.IsDone()) {
                TopoDS_Shape fused = fuse.Shape();
                if (validateOrFixSolid(fused)) candidate = fused;
            }
        }

        m_shape = candidate;
    } catch (const Standard_Failure& e) {
        m_shape = TopoDS_Shape();
        m_errorMessage = QStringLiteral("OCCT loft error: %1").arg(e.GetMessageString());
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
