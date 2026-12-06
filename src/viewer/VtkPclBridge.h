#pragma once

/**
 * @file VtkPclBridge.h
 * @brief Layer-3 VTK KdTree point-cloud spatial bridge implementing IPointCloudRegionProvider
 */

#include "core/pcl/PclBridge.h"

#include <QObject>

#include <vtkIdList.h>
#include <vtkKdTreePointLocator.h>
#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

#include <vector>

/**
 * @brief Bridge class for VTK point cloud spatial queries
 *
 * Handles VTK polydata point/normal extraction, vtkKdTreePointLocator construction,
 * and spherical region extraction for local RANSAC cylinder snapping.
 */
class PclBridge : public QObject, public IPointCloudRegionProvider {
    Q_OBJECT

public:
    explicit PclBridge(QObject* parent = nullptr);
    ~PclBridge() override;

    /**
     * @brief Initialize locator from VTK PolyData
     */
    bool initialize(vtkPolyData* polyData);

    /**
     * @brief Extract points within radius of a center point
     */
    int extractRegion(const Eigen::Vector3f& center, float radius,
                      std::vector<PointWithNormal>& outPoints) override;

    /**
     * @brief Get the underlying VTK polydata
     */
    vtkPolyData* getPolyData() const { return m_polyData; }

    /**
     * @brief Check if data is ready for queries
     */
    bool isReady() const override { return m_polyData && m_kdTree; }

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
