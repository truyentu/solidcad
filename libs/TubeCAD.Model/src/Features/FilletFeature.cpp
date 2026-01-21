// libs/TubeCAD.Model/src/Features/FilletFeature.cpp
#include <TubeCAD/Model/Features/FilletFeature.h>

#include <BRepFilletAPI_MakeFillet.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

namespace TubeCAD::Model {

FilletFeature::FilletFeature(int id)
    : m_id(id)
    , m_name(QString("Fillet%1").arg(id))
{
}

FilletFeature::~FilletFeature() = default;

std::vector<int> FilletFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_baseFeature) {
        deps.push_back(m_baseFeature->id());
    }
    return deps;
}

bool FilletFeature::recompute()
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

    if (m_radius <= 0.0) {
        m_errorMessage = "Invalid fillet radius";
        m_isDirty = false;
        return false;
    }

    try {
        BRepFilletAPI_MakeFillet fillet(m_baseFeature->shape());

        if (m_filletAllEdges) {
            // Add all edges from the base shape
            TopExp_Explorer explorer(m_baseFeature->shape(), TopAbs_EDGE);
            for (; explorer.More(); explorer.Next()) {
                TopoDS_Edge edge = TopoDS::Edge(explorer.Current());
                fillet.Add(m_radius, edge);
            }
        } else {
            // Add only selected edges
            if (m_edges.empty()) {
                m_errorMessage = "No edges selected for fillet";
                m_isDirty = false;
                return false;
            }

            for (const auto& edge : m_edges) {
                fillet.Add(m_radius, edge);
            }
        }

        fillet.Build();

        if (!fillet.IsDone()) {
            m_errorMessage = "Failed to create fillet";
            m_isDirty = false;
            return false;
        }

        m_shape = fillet.Shape();

    } catch (const Standard_Failure& e) {
        m_errorMessage = QString("OCCT error: %1").arg(e.GetMessageString());
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

bool FilletFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void FilletFeature::setBaseFeature(IFeature* feature)
{
    if (m_baseFeature != feature) {
        m_baseFeature = feature;
        m_isDirty = true;
    }
}

void FilletFeature::setRadius(double radius)
{
    if (m_radius != radius) {
        m_radius = radius;
        m_isDirty = true;
    }
}

void FilletFeature::addEdge(const TopoDS_Edge& edge)
{
    m_edges.push_back(edge);
    m_isDirty = true;
}

void FilletFeature::setFilletAllEdges(bool all)
{
    if (m_filletAllEdges != all) {
        m_filletAllEdges = all;
        m_isDirty = true;
    }
}

void FilletFeature::clearEdges()
{
    m_edges.clear();
    m_isDirty = true;
}

} // namespace TubeCAD::Model
