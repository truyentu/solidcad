// libs/TubeCAD.Model/src/Features/SubD3DCurveFeature.cpp
// Layer 2 Native Path A Sub-D 3D Curve Feature (TopoDS_Wire C2 cubic B-Spline, ZERO QtGui/VTK).
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>

#include <BRepTools_WireExplorer.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

namespace TubeCAD::Model {

SubD3DCurveFeature::SubD3DCurveFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("SubD3DCurve%1").arg(id))
{
}

std::vector<int> SubD3DCurveFeature::dependencies() const
{
    if (m_sourceFeature) return {m_sourceFeature->id()};
    return {};
}

void SubD3DCurveFeature::setSourceFeature(SubDSurfaceFeature* source)
{
    if (m_sourceFeature != source) {
        m_sourceFeature = source;
        m_isDirty = true;
    }
}

void SubD3DCurveFeature::setSelectedEdges(const std::vector<SubDCore::EdgePair>& edges)
{
    m_selectedEdges = edges;
    m_isDirty = true;
}

void SubD3DCurveFeature::setExtractOptions(const SurfaceBRep::SubD3DCurveExtractOptions& opts)
{
    m_extractOptions = opts;
    m_isDirty = true;
}

void SubD3DCurveFeature::setUseActiveLodCage(bool useLod)
{
    if (m_useActiveLodCage != useLod) {
        m_useActiveLodCage = useLod;
        m_isDirty = true;
    }
}

bool SubD3DCurveFeature::recompute()
{
    m_errorMessage.clear();
    m_diagnosticCode.clear();
    m_shape = TopoDS_Shape();
    m_wire = TopoDS_Wire();
    m_shapeHistory.clear();
    m_isClosed = false;
    m_edgeCount = 0;
    m_totalLengthMm = 0.0;
    m_maxDeviationMm = 0.0;
    m_orderedEdges.clear();
    m_sharpCornerVertexIndices.clear();
    m_sharpCornerPoints3D.clear();

    if (m_isSuppressed) {
        m_isValid = true;
        m_isDirty = false;
        return true;
    }

    if (!m_sourceFeature) {
        m_isValid = false;
        m_diagnosticCode = QStringLiteral("ERR_SUBD_CURVE_MISSING_SOURCE");
        m_errorMessage = QStringLiteral("SubD3DCurveFeature requires a parent SubDSurfaceFeature.");
        m_isDirty = false;
        return false;
    }

    if (m_sourceFeature->isDirty() && !m_sourceFeature->recompute()) {
        m_isValid = false;
        m_diagnosticCode = QStringLiteral("ERR_SUBD_CURVE_SOURCE_INVALID");
        m_errorMessage = QStringLiteral("Parent SubDSurfaceFeature failed to recompute: %1")
            .arg(m_sourceFeature->errorMessage());
        m_isDirty = false;
        return false;
    }

    if (m_selectedEdges.empty()) {
        m_isValid = false;
        m_diagnosticCode = QStringLiteral("ERR_SUBD_CURVE_INVALID_INPUT");
        m_errorMessage = QStringLiteral("SubD3DCurveFeature requires at least one selected Sub-D edge.");
        m_isDirty = false;
        return false;
    }

    const SubDCore::SubDCage srcCage = m_useActiveLodCage
        ? m_sourceFeature->evaluatedSurfaceCage()
        : m_sourceFeature->evaluatedBaseCage();
    if (srcCage.empty()) {
        m_isValid = false;
        m_diagnosticCode = QStringLiteral("ERR_SUBD_CURVE_SOURCE_EMPTY");
        m_errorMessage = QStringLiteral("Parent SubDSurfaceFeature control cage is empty.");
        m_isDirty = false;
        return false;
    }

    const SurfaceBRep::SubD3DCurveExtractResult ext =
        SurfaceBRep::OcctSubD3DCurveExtractor::extract(srcCage, m_selectedEdges, m_extractOptions);
    if (!ext.ok || ext.wire.IsNull() || !ext.isBRepValid) {
        m_isValid = false;
        m_diagnosticCode = QString::fromStdString(ext.diagnosticCode.empty()
                                                      ? std::string("ERR_SUBD_CURVE_EXTRACT_FAILED")
                                                      : ext.diagnosticCode);
        m_errorMessage = QString::fromStdString(ext.errorMessage);
        m_isDirty = false;
        return false;
    }

    m_wire = ext.wire;
    m_shape = ext.wire;
    m_isClosed = ext.isClosed;
    m_edgeCount = ext.edgeCount;
    m_totalLengthMm = ext.totalLengthMm;
    m_maxDeviationMm = ext.maxDeviationMm;
    m_orderedEdges = ext.orderedEdges;
    m_sharpCornerVertexIndices = ext.sharpCornerVertexIndices;
    m_sharpCornerPoints3D = ext.sharpCornerPoints3D;

    m_shapeHistory.recordCreatorFeature(m_id);
    m_isValid = true;
    m_isDirty = false;
    return true;
}

std::vector<TopoRef> SubD3DCurveFeature::capturePathEdgeRefs() const
{
    std::vector<TopoRef> refs;
    if (m_wire.IsNull() || m_shape.IsNull()) return refs;
    try {
        for (BRepTools_WireExplorer we(m_wire); we.More(); we.Next()) {
            const TopoDS_Edge e = we.Current();
            if (e.IsNull()) continue;
            TopoRef tr = SolidEdgeSelector::captureEdgeRef(0, m_id, e, m_shape, &m_shapeHistory);
            if (tr.isValidRef()) {
                tr.role = TopoRole::GenericEdge;
                refs.push_back(tr);
            }
        }
        if (refs.empty()) {
            TopTools_IndexedMapOfShape eMap;
            TopExp::MapShapes(m_shape, TopAbs_EDGE, eMap);
            for (int i = 1; i <= eMap.Extent(); ++i) {
                TopoRef tr = SolidEdgeSelector::captureEdgeRef(
                    0, m_id, TopoDS::Edge(eMap(i)), m_shape, &m_shapeHistory);
                if (tr.isValidRef()) {
                    tr.role = TopoRole::GenericEdge;
                    refs.push_back(tr);
                }
            }
        }
    } catch (const Standard_Failure&) {
    }
    return refs;
}

} // namespace TubeCAD::Model
