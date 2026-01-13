#pragma once

/**
 * @file PclBridge.h
 * @brief Bridge for VTK point cloud operations (Eigen-only, no PCL)
 *
 * Originally designed for PCL integration, refactored to use VTK + Eigen
 * to avoid boost dependency conflicts on Windows.
 */

// VTK headers
#include <vtkSmartPointer.h>
#include <vtkPolyData.h>
#include <vtkKdTreePointLocator.h>
#include <vtkIdList.h>

// Eigen
#include <Eigen/Core>

// Qt headers
#include <QObject>

// STL
#include <vector>

/**
 * @brief Point with position and normal
 */
struct PointWithNormal {
    Eigen::Vector3f position;
    Eigen::Vector3f normal;
};

/**
 * @brief Bridge class for VTK point cloud operations
 *
 * This class handles:
 * - VTK polydata point/normal extraction
 * - KdTree building for spatial search (using VTK)
 * - Region extraction for local RANSAC
 */
class PclBridge : public QObject {
    Q_OBJECT

public:
    explicit PclBridge(QObject* parent = nullptr);
    ~PclBridge() override;

    /**
     * @brief Initialize from VTK PolyData
     * @param polyData Input VTK mesh data
     * @return true on success
     */
    bool initialize(vtkPolyData* polyData);

    /**
     * @brief Extract points within radius of a center point
     * @param center Center point for search
     * @param radius Search radius
     * @param outPoints Output vector of points with normals
     * @return Number of points found
     */
    int extractRegion(const Eigen::Vector3f& center, float radius,
                      std::vector<PointWithNormal>& outPoints);

    /**
     * @brief Get the underlying VTK polydata
     */
    vtkPolyData* getPolyData() const { return m_polyData; }

    /**
     * @brief Check if data is ready for queries
     */
    bool isReady() const { return m_polyData && m_kdTree; }

    /**
     * @brief Get point count
     */
    vtkIdType getPointCount() const;

signals:
    void conversionProgress(int percent);
    void conversionComplete(bool success);

private:
    vtkSmartPointer<vtkPolyData> m_polyData;
    vtkSmartPointer<vtkKdTreePointLocator> m_kdTree;
};
