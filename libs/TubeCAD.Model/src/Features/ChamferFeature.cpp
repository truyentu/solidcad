// libs/TubeCAD.Model/src/Features/ChamferFeature.cpp
#include <TubeCAD/Model/Features/ChamferFeature.h>

#include <BRepFilletAPI_MakeChamfer.hxx>
#include <TopExp_Explorer.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>

namespace TubeCAD::Model {

ChamferFeature::ChamferFeature(int id)
    : m_id(id)
    , m_name(QString("Chamfer%1").arg(id))
{
}

ChamferFeature::~ChamferFeature() = default;

std::vector<int> ChamferFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_baseFeature) {
        deps.push_back(m_baseFeature->id());
    }
    return deps;
}

bool ChamferFeature::recompute()
{
    m_errorMessage.clear();
    m_shape = TopoDS_Shape();

    if (!m_baseFeature) {
        m_errorMessage = "No base feature assigned";
        m_isDirty = false;
        return false;
    }

    if (!m_baseFeature->hasShape()) {
        m_errorMessage = "Base feature has no shape";
        m_isDirty = false;
        return false;
    }

    if (m_distance <= 0.0) {
        m_errorMessage = "Invalid chamfer distance";
        m_isDirty = false;
        return false;
    }

    try {
        BRepFilletAPI_MakeChamfer chamfer(m_baseFeature->shape());

        // Build edge-face map for chamfer
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
        TopExp::MapShapesAndAncestors(m_baseFeature->shape(), TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);

        if (m_chamferAllEdges) {
            TopExp_Explorer explorer(m_baseFeature->shape(), TopAbs_EDGE);
            for (; explorer.More(); explorer.Next()) {
                TopoDS_Edge edge = TopoDS::Edge(explorer.Current());
                // Get adjacent face for chamfer
                if (edgeFaceMap.Contains(edge)) {
                    const TopTools_ListOfShape& faces = edgeFaceMap.FindFromKey(edge);
                    if (!faces.IsEmpty()) {
                        TopoDS_Face face = TopoDS::Face(faces.First());
                        chamfer.Add(m_distance, m_distance2, edge, face);
                    }
                }
            }
        } else {
            if (m_edges.empty()) {
                m_errorMessage = "No edges selected for chamfer";
                m_isDirty = false;
                return false;
            }

            for (const auto& edge : m_edges) {
                if (edgeFaceMap.Contains(edge)) {
                    const TopTools_ListOfShape& faces = edgeFaceMap.FindFromKey(edge);
                    if (!faces.IsEmpty()) {
                        TopoDS_Face face = TopoDS::Face(faces.First());
                        chamfer.Add(m_distance, m_distance2, edge, face);
                    }
                }
            }
        }

        chamfer.Build();

        if (!chamfer.IsDone()) {
            m_errorMessage = "Failed to create chamfer";
            m_isDirty = false;
            return false;
        }

        m_shape = chamfer.Shape();

    } catch (const Standard_Failure& e) {
        m_errorMessage = QString("OCCT error: %1").arg(e.GetMessageString());
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

bool ChamferFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void ChamferFeature::setBaseFeature(IFeature* feature)
{
    if (m_baseFeature != feature) {
        m_baseFeature = feature;
        m_isDirty = true;
    }
}

void ChamferFeature::setDistance(double distance)
{
    if (m_distance != distance) {
        m_distance = distance;
        m_isDirty = true;
    }
}

void ChamferFeature::setDistance2(double distance)
{
    if (m_distance2 != distance) {
        m_distance2 = distance;
        m_isDirty = true;
    }
}

void ChamferFeature::addEdge(const TopoDS_Edge& edge)
{
    m_edges.push_back(edge);
    m_isDirty = true;
}

void ChamferFeature::setChamferAllEdges(bool all)
{
    if (m_chamferAllEdges != all) {
        m_chamferAllEdges = all;
        m_isDirty = true;
    }
}

void ChamferFeature::clearEdges()
{
    m_edges.clear();
    m_isDirty = true;
}

} // namespace TubeCAD::Model
