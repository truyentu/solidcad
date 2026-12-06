/**
 * @file VtkCenterlineExtractor.h
 * @brief Layer-3 VTK slicing adapter for automatic tube centerline extraction
 *
 * Handles VTK vtkPlane + vtkCutter slicing on vtkPolyData while delegating all
 * PCA, 2D circle fitting, tangent/curvature, smoothing, and bend detection to
 * pure-Eigen CenterlineMath in src/core/centerline/CenterlineExtractor.h.
 */

#pragma once

#include "core/centerline/CenterlineExtractor.h"

#include <QObject>
#include <vtkSmartPointer.h>

#include <vector>

class vtkCutter;
class vtkPlane;
class vtkPolyData;

/**
 * @class CenterlineExtractor
 * @brief Extracts centerline from a VTK tube mesh using adaptive slicing + CenterlineMath
 */
class CenterlineExtractor : public QObject
{
    Q_OBJECT

public:
    explicit CenterlineExtractor(QObject* parent = nullptr);
    ~CenterlineExtractor() override;

    void setConfig(const ExtractorConfig& config);
    ExtractorConfig config() const { return m_config; }

    ExtractionResult extract(vtkPolyData* mesh);

    bool estimateAxis(vtkPolyData* mesh);
    Eigen::Vector3d getEstimatedAxis() const { return m_axis; }
    Eigen::Vector3d getAxisOrigin() const { return m_axisOrigin; }

signals:
    void progressChanged(int percent, const QString& stage);
    void extractionComplete(const ExtractionResult& result);

private:
    struct SliceResult {
        bool valid = false;
        Eigen::Vector3d center3D = Eigen::Vector3d::Zero();
        double radius = 0.0;
        double fitError = 0.0;
        int numPoints = 0;
    };

    bool computePCA(vtkPolyData* mesh);
    std::vector<CenterlinePoint> sliceAndFit(vtkPolyData* mesh);
    void adaptiveRefinement(vtkPolyData* mesh, std::vector<CenterlinePoint>& points);
    SliceResult sliceAtPosition(vtkPolyData* mesh, double t);

    ExtractorConfig m_config;

    Eigen::Vector3d m_axis;
    Eigen::Vector3d m_axisOrigin;
    Eigen::Vector3d m_perpAxis1;
    Eigen::Vector3d m_perpAxis2;
    double m_axisMin = 0.0;
    double m_axisMax = 0.0;

    vtkSmartPointer<vtkPlane> m_cuttingPlane;
    vtkSmartPointer<vtkCutter> m_cutter;
};
