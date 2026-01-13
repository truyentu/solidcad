#include "PclBridge.h"

// VTK headers
#include <vtkPoints.h>
#include <vtkPointData.h>
#include <vtkDataArray.h>
#include <vtkFloatArray.h>

PclBridge::PclBridge(QObject* parent)
    : QObject(parent)
    , m_polyData(nullptr)
    , m_kdTree(nullptr)
{
}

PclBridge::~PclBridge() = default;

bool PclBridge::initialize(vtkPolyData* polyData)
{
    if (!polyData) {
        emit conversionComplete(false);
        return false;
    }

    vtkPoints* points = polyData->GetPoints();
    if (!points || points->GetNumberOfPoints() == 0) {
        emit conversionComplete(false);
        return false;
    }

    // Store reference to polydata
    m_polyData = polyData;

    emit conversionProgress(50);

    // Build KdTree for spatial search
    m_kdTree = vtkSmartPointer<vtkKdTreePointLocator>::New();
    m_kdTree->SetDataSet(m_polyData);
    m_kdTree->BuildLocator();

    emit conversionProgress(100);
    emit conversionComplete(true);

    return true;
}

vtkIdType PclBridge::getPointCount() const
{
    if (!m_polyData) return 0;
    vtkPoints* points = m_polyData->GetPoints();
    return points ? points->GetNumberOfPoints() : 0;
}

int PclBridge::extractRegion(const Eigen::Vector3f& center, float radius,
                              std::vector<PointWithNormal>& outPoints)
{
    outPoints.clear();

    if (!m_polyData || !m_kdTree) {
        return 0;
    }

    // Find all points within radius
    vtkSmartPointer<vtkIdList> result = vtkSmartPointer<vtkIdList>::New();
    double centerPt[3] = {center.x(), center.y(), center.z()};
    m_kdTree->FindPointsWithinRadius(radius, centerPt, result);

    const vtkIdType numPoints = result->GetNumberOfIds();
    if (numPoints == 0) {
        return 0;
    }

    // Get points and normals
    vtkPoints* points = m_polyData->GetPoints();
    vtkDataArray* normals = m_polyData->GetPointData()->GetNormals();

    outPoints.reserve(numPoints);

    for (vtkIdType i = 0; i < numPoints; ++i) {
        vtkIdType ptId = result->GetId(i);

        double p[3];
        points->GetPoint(ptId, p);

        PointWithNormal pt;
        pt.position = Eigen::Vector3f(static_cast<float>(p[0]),
                                       static_cast<float>(p[1]),
                                       static_cast<float>(p[2]));

        if (normals) {
            double n[3];
            normals->GetTuple(ptId, n);
            pt.normal = Eigen::Vector3f(static_cast<float>(n[0]),
                                         static_cast<float>(n[1]),
                                         static_cast<float>(n[2]));
        } else {
            pt.normal = Eigen::Vector3f(0.0f, 0.0f, 1.0f);
        }

        outPoints.push_back(pt);
    }

    return static_cast<int>(outPoints.size());
}
