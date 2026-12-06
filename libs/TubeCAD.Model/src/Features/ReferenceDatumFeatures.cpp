// libs/TubeCAD.Model/src/Features/ReferenceDatumFeatures.cpp
// Layer 2 parametric ReferencePlaneFeature / ReferenceAxisFeature / ReferencePointFeature (0% VTK/QtGui).
#include <TubeCAD/Model/Features/ReferenceDatumFeatures.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <algorithm>

namespace TubeCAD::Model {

namespace {

std::vector<int> collectRefDeps(const std::vector<DatumRefInput>& refs, const PartDocument* doc, int selfId)
{
    std::vector<int> deps;
    auto pushUnique = [&](int id) {
        if (id > 0 && id != selfId && std::find(deps.begin(), deps.end(), id) == deps.end()) {
            deps.push_back(id);
        }
    };
    for (const auto& r : refs) {
        if (r.sourceFeatureId > 0) pushUnique(r.sourceFeatureId);
        if (r.kind == DatumRefKind::ReferencePlane && r.referencePlaneId > 0 && doc) {
            pushUnique(doc->findReferencePlaneFeatureId(r.referencePlaneId));
        }
    }
    return deps;
}

} // namespace

// === ReferencePlaneFeature ===

ReferencePlaneFeature::ReferencePlaneFeature(int id)
    : m_id(id), m_name(QStringLiteral("Plane%1").arg(id))
{
}

std::vector<int> ReferencePlaneFeature::dependencies() const
{
    return collectRefDeps(m_refs, m_document, m_id);
}

bool ReferencePlaneFeature::recompute()
{
    m_errorMessage.clear();
    m_valid = false;
    const auto solved = ReferenceDatumSolver::solvePlane(
        m_mode, m_refs, m_offsetMm, m_angleDeg, m_flipNormal, m_tangentPerpendicular, m_document);
    if (!solved.ok) {
        m_errorMessage = solved.errorMessage.isEmpty() ? QStringLiteral("ReferencePlane solve failed") : solved.errorMessage;
        m_isDirty = false;
        return false;
    }
    m_resolvedPlane = solved.plane;
    m_valid = true;
    m_isDirty = false;

    if (m_document && m_linkedPlaneId > 0) {
        m_document->updateReferencePlaneGeometry(m_linkedPlaneId, m_resolvedPlane);
    }
    return true;
}

// === ReferenceAxisFeature ===

ReferenceAxisFeature::ReferenceAxisFeature(int id)
    : m_id(id), m_name(QStringLiteral("Axis%1").arg(id))
{
}

std::vector<int> ReferenceAxisFeature::dependencies() const
{
    return collectRefDeps(m_refs, m_document, m_id);
}

bool ReferenceAxisFeature::recompute()
{
    m_errorMessage.clear();
    m_valid = false;
    const auto solved = ReferenceDatumSolver::solveAxis(m_mode, m_refs, m_document);
    if (!solved.ok) {
        m_errorMessage = solved.errorMessage.isEmpty() ? QStringLiteral("ReferenceAxis solve failed") : solved.errorMessage;
        m_isDirty = false;
        return false;
    }
    m_origin = solved.origin;
    m_unitDir = solved.unitDir;
    m_spanLengthMm = solved.spanLengthMm;
    m_valid = true;
    m_isDirty = false;
    return true;
}

// === ReferencePointFeature ===

ReferencePointFeature::ReferencePointFeature(int id)
    : m_id(id), m_name(QStringLiteral("Point%1").arg(id))
{
}

std::vector<int> ReferencePointFeature::dependencies() const
{
    return collectRefDeps(m_refs, m_document, m_id);
}

bool ReferencePointFeature::recompute()
{
    m_errorMessage.clear();
    m_valid = false;
    const auto solved = ReferenceDatumSolver::solvePoint(m_mode, m_refs, m_manualXYZ, m_alongPercent, m_document);
    if (!solved.ok) {
        m_errorMessage = solved.errorMessage.isEmpty() ? QStringLiteral("ReferencePoint solve failed") : solved.errorMessage;
        m_isDirty = false;
        return false;
    }
    m_resolvedPoint = solved.pointWorld;
    m_valid = true;
    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
