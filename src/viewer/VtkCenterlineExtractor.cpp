/**
 * @file VtkCenterlineExtractor.cpp
 * @brief Layer-3 VTK slicing adapter delegating pure math to CenterlineMath
 */

#include "VtkCenterlineExtractor.h"

#include <vtkCutter.h>
#include <vtkPlane.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>

#include <algorithm>
#include <utility>

CenterlineExtractor::CenterlineExtractor(QObject* parent)
    : QObject(parent)
    , m_axis(Eigen::Vector3d::UnitZ())
    , m_axisOrigin(Eigen::Vector3d::Zero())
    , m_perpAxis1(Eigen::Vector3d::UnitX())
    , m_perpAxis2(Eigen::Vector3d::UnitY())
    , m_axisMin(0.0)
    , m_axisMax(0.0)
{
    m_cuttingPlane = vtkSmartPointer<vtkPlane>::New();
    m_cutter = vtkSmartPointer<vtkCutter>::New();
}

CenterlineExtractor::~CenterlineExtractor() = default;

void CenterlineExtractor::setConfig(const ExtractorConfig& config)
{
    m_config = config;
}

ExtractionResult CenterlineExtractor::extract(vtkPolyData* mesh)
{
    ExtractionResult result;

    if (!mesh || mesh->GetNumberOfPoints() < 100) {
        result.errorMessage = QStringLiteral("Invalid or empty mesh");
        return result;
    }

    emit progressChanged(0, QStringLiteral("Estimating tube axis..."));

    if (!computePCA(mesh)) {
        result.errorMessage = QStringLiteral("Failed to estimate tube axis via PCA");
        return result;
    }

    emit progressChanged(10, QStringLiteral("Slicing mesh..."));

    std::vector<CenterlinePoint> centerline = sliceAndFit(mesh);
    if (centerline.size() < 3) {
        result.errorMessage = QStringLiteral("Failed to extract enough centerline points");
        return result;
    }

    emit progressChanged(50, QStringLiteral("Refining centerline..."));

    if (m_config.refinementIterations > 0) {
        adaptiveRefinement(mesh, centerline);
    }

    emit progressChanged(70, QStringLiteral("Computing curvatures..."));

    CenterlineMath::computeTangents(centerline);
    CenterlineMath::computeCurvatures(centerline);

    if (m_config.smoothCenterline) {
        CenterlineMath::smoothCenterline(centerline, m_config.smoothingWindow);
    }

    emit progressChanged(85, QStringLiteral("Detecting bends..."));

    std::vector<int> bendIndices;
    CenterlineMath::detectBends(
        centerline, bendIndices, m_config.bendCurvatureMin, m_config.bendMergeDistance);

    emit progressChanged(95, QStringLiteral("Finalizing..."));

    result.success = true;
    result.centerline = std::move(centerline);
    result.bendIndices = std::move(bendIndices);

    double sumRadius = 0.0;
    for (const auto& pt : result.centerline) {
        sumRadius += pt.radius;
    }
    result.averageRadius = sumRadius / static_cast<double>(result.centerline.size());

    result.totalLength = 0.0;
    for (size_t i = 1; i < result.centerline.size(); ++i) {
        result.totalLength +=
            (result.centerline[i].position - result.centerline[i - 1].position).norm();
    }

    emit progressChanged(100, QStringLiteral("Done"));
    emit extractionComplete(result);

    return result;
}

bool CenterlineExtractor::estimateAxis(vtkPolyData* mesh)
{
    return computePCA(mesh);
}

bool CenterlineExtractor::computePCA(vtkPolyData* mesh)
{
    vtkPoints* points = mesh ? mesh->GetPoints() : nullptr;
    if (!points) {
        return false;
    }

    const vtkIdType numPoints = points->GetNumberOfPoints();
    if (numPoints < 10) {
        return false;
    }

    const int sampleStep = std::max(1, static_cast<int>(numPoints / 10000));
    std::vector<Eigen::Vector3d> sampled;
    sampled.reserve(static_cast<size_t>((numPoints + sampleStep - 1) / sampleStep));

    for (vtkIdType i = 0; i < numPoints; i += sampleStep) {
        double p[3];
        points->GetPoint(i, p);
        sampled.emplace_back(p[0], p[1], p[2]);
    }

    const PcaAxisResult pca = CenterlineMath::computePCA(sampled);
    if (!pca.valid) {
        return false;
    }

    m_axis = pca.axis;
    m_axisOrigin = pca.origin;
    m_perpAxis1 = pca.perpAxis1;
    m_perpAxis2 = pca.perpAxis2;
    m_axisMin = pca.axisMin;
    m_axisMax = pca.axisMax;
    return true;
}

std::vector<CenterlinePoint> CenterlineExtractor::sliceAndFit(vtkPolyData* mesh)
{
    std::vector<CenterlinePoint> centerline;

    const double length = m_axisMax - m_axisMin;
    if (length <= 0.0) {
        return centerline;
    }

    int numSlices = m_config.initialSlices;
    double spacing = length / static_cast<double>(numSlices - 1);

    if (spacing < m_config.minSliceSpacing) {
        spacing = m_config.minSliceSpacing;
        numSlices = static_cast<int>(length / spacing) + 1;
    }

    centerline.reserve(static_cast<size_t>(numSlices));

    for (int i = 0; i < numSlices; ++i) {
        const double t = m_axisMin + static_cast<double>(i) * spacing;
        const SliceResult slice = sliceAtPosition(mesh, t);

        if (slice.valid) {
            CenterlinePoint pt;
            pt.position = slice.center3D;
            pt.radius = slice.radius;
            pt.curvature = 0.0;
            pt.isBendPoint = false;
            centerline.push_back(pt);
        }

        if (i % 10 == 0) {
            const int progress = 10 + (i * 40) / numSlices;
            emit progressChanged(progress, QStringLiteral("Slicing %1/%2").arg(i).arg(numSlices));
        }
    }

    return centerline;
}

CenterlineExtractor::SliceResult CenterlineExtractor::sliceAtPosition(vtkPolyData* mesh, double t)
{
    SliceResult result;

    const Eigen::Vector3d planeOrigin = m_axisOrigin + t * m_axis;
    m_cuttingPlane->SetOrigin(planeOrigin.x(), planeOrigin.y(), planeOrigin.z());
    m_cuttingPlane->SetNormal(m_axis.x(), m_axis.y(), m_axis.z());

    m_cutter->SetInputData(mesh);
    m_cutter->SetCutFunction(m_cuttingPlane);
    m_cutter->Update();

    vtkPolyData* sliceOutput = m_cutter->GetOutput();
    if (!sliceOutput || sliceOutput->GetNumberOfPoints() < m_config.minPointsPerSlice) {
        return result;
    }

    vtkPoints* slicePoints = sliceOutput->GetPoints();
    const vtkIdType numSlicePoints = slicePoints->GetNumberOfPoints();

    std::vector<Eigen::Vector2d> points2D;
    points2D.reserve(static_cast<size_t>(numSlicePoints));

    for (vtkIdType i = 0; i < numSlicePoints; ++i) {
        double p[3];
        slicePoints->GetPoint(i, p);
        points2D.push_back(CenterlineMath::projectToPlane(
            Eigen::Vector3d(p[0], p[1], p[2]), planeOrigin, m_perpAxis1, m_perpAxis2));
    }

    const CircleFitResult fitResult = CenterlineMath::fitCircle2D(points2D);
    if (!fitResult.valid || fitResult.error > m_config.maxFitError) {
        return result;
    }

    result.valid = true;
    result.center3D = CenterlineMath::unprojectFromPlane(
        fitResult.center, planeOrigin, m_perpAxis1, m_perpAxis2);
    result.radius = fitResult.radius;
    result.fitError = fitResult.error;
    result.numPoints = static_cast<int>(numSlicePoints);
    return result;
}

void CenterlineExtractor::adaptiveRefinement(vtkPolyData* mesh,
                                             std::vector<CenterlinePoint>& points)
{
    if (points.size() < 3) {
        return;
    }

    for (int iter = 0; iter < m_config.refinementIterations; ++iter) {
        CenterlineMath::computeTangents(points);
        CenterlineMath::computeCurvatures(points);

        std::vector<std::pair<double, double>> refineRegions;
        for (size_t i = 1; i < points.size() - 1; ++i) {
            if (points[i].curvature > m_config.curvatureThreshold) {
                const double tPrev = (points[i - 1].position - m_axisOrigin).dot(m_axis);
                const double tNext = (points[i + 1].position - m_axisOrigin).dot(m_axis);
                refineRegions.emplace_back(tPrev, tNext);
            }
        }

        if (refineRegions.empty()) {
            break;
        }

        std::vector<CenterlinePoint> newPoints;
        newPoints.reserve(points.size() + refineRegions.size() * 3);

        for (size_t i = 0; i < points.size(); ++i) {
            newPoints.push_back(points[i]);
            if (i + 1 >= points.size()) {
                continue;
            }

            const double t1 = (points[i].position - m_axisOrigin).dot(m_axis);
            const double t2 = (points[i + 1].position - m_axisOrigin).dot(m_axis);

            bool needsRefinement = false;
            for (const auto& region : refineRegions) {
                if (t1 >= region.first && t2 <= region.second) {
                    needsRefinement = true;
                    break;
                }
            }

            if (needsRefinement && (t2 - t1) > m_config.minSliceSpacing * 2.0) {
                const SliceResult midSlice = sliceAtPosition(mesh, 0.5 * (t1 + t2));
                if (midSlice.valid) {
                    CenterlinePoint midPt;
                    midPt.position = midSlice.center3D;
                    midPt.radius = midSlice.radius;
                    newPoints.push_back(midPt);
                }
            }
        }

        points = std::move(newPoints);
        if (points.size() >= static_cast<size_t>(m_config.maxSlices)) {
            break;
        }

        const int progress = 50 + (iter + 1) * 20 / m_config.refinementIterations;
        emit progressChanged(
            progress,
            QStringLiteral("Refinement pass %1/%2").arg(iter + 1).arg(m_config.refinementIterations));
    }
}
