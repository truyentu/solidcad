/**
 * @file CenterlineExtractor.h
 * @brief Automatic centerline extraction from tube STL mesh
 *
 * Algorithm: Adaptive Section Slicing + Circle Fitting
 * 1. Estimate tube axis via PCA
 * 2. Slice mesh with planes perpendicular to axis
 * 3. Fit circles to contours using least squares
 * 4. Adaptive refinement at high curvature regions
 * 5. Detect bend points from centerline curvature
 */

#pragma once

#include <QObject>
#include <vtkSmartPointer.h>
#include <Eigen/Core>
#include <Eigen/Eigenvalues>
#include <vector>
#include <memory>

class vtkPolyData;
class vtkPlane;
class vtkCutter;
class vtkPoints;

/**
 * @struct CenterlinePoint
 * @brief Single point on the extracted centerline
 */
struct CenterlinePoint {
    Eigen::Vector3d position;     // Center position
    Eigen::Vector3d tangent;      // Tangent direction at this point
    double radius;                // Tube radius at this point
    double curvature;             // Local curvature (1/bend_radius)
    bool isBendPoint;             // True if this is a detected bend

    CenterlinePoint()
        : position(Eigen::Vector3d::Zero())
        , tangent(Eigen::Vector3d::UnitZ())
        , radius(0)
        , curvature(0)
        , isBendPoint(false) {}
};

/**
 * @struct ExtractorConfig
 * @brief Configuration for centerline extraction
 */
struct ExtractorConfig {
    // Slicing parameters
    int initialSlices = 100;          // Initial number of slices
    int maxSlices = 500;              // Maximum slices after refinement
    double minSliceSpacing = 1.0;     // Minimum spacing between slices (mm)

    // Circle fitting
    int minPointsPerSlice = 10;       // Minimum contour points for fitting
    double maxFitError = 2.0;         // Maximum circle fit error (mm)

    // Adaptive refinement
    double curvatureThreshold = 0.02; // Curvature threshold for refinement
    int refinementIterations = 2;     // Number of adaptive passes

    // Bend detection
    double bendCurvatureMin = 0.01;   // Min curvature to be considered a bend
    double bendMergeDistance = 10.0;  // Merge bends closer than this (mm)

    // Smoothing
    bool smoothCenterline = true;
    int smoothingWindow = 5;          // Moving average window size
};

/**
 * @struct ExtractionResult
 * @brief Result of centerline extraction
 */
struct ExtractionResult {
    bool success = false;
    std::vector<CenterlinePoint> centerline;
    std::vector<int> bendIndices;         // Indices of bend points
    double averageRadius = 0;
    double totalLength = 0;
    QString errorMessage;

    // Statistics
    int totalSlices = 0;
    int validSlices = 0;
    double fitQuality = 0;  // Average fit quality (0-1)
};

/**
 * @class CenterlineExtractor
 * @brief Extracts centerline from tube mesh using adaptive slicing
 */
class CenterlineExtractor : public QObject
{
    Q_OBJECT

public:
    explicit CenterlineExtractor(QObject* parent = nullptr);
    ~CenterlineExtractor() override;

    // Configuration
    void setConfig(const ExtractorConfig& config);
    ExtractorConfig config() const { return m_config; }

    // Main extraction
    ExtractionResult extract(vtkPolyData* mesh);

    // Step-by-step for debugging
    bool estimateAxis(vtkPolyData* mesh);
    Eigen::Vector3d getEstimatedAxis() const { return m_axis; }
    Eigen::Vector3d getAxisOrigin() const { return m_axisOrigin; }

signals:
    void progressChanged(int percent, const QString& stage);
    void extractionComplete(const ExtractionResult& result);

private:
    // Core algorithm steps
    bool computePCA(vtkPolyData* mesh);
    std::vector<CenterlinePoint> sliceAndFit(vtkPolyData* mesh);
    void adaptiveRefinement(vtkPolyData* mesh, std::vector<CenterlinePoint>& points);
    void detectBends(std::vector<CenterlinePoint>& points, std::vector<int>& bendIndices);
    void smoothCenterline(std::vector<CenterlinePoint>& points);
    void computeTangents(std::vector<CenterlinePoint>& points);
    void computeCurvatures(std::vector<CenterlinePoint>& points);

    // Circle fitting
    struct CircleFitResult {
        bool valid = false;
        Eigen::Vector2d center;
        double radius = 0;
        double error = 0;  // RMS error
    };

    CircleFitResult fitCircle2D(const std::vector<Eigen::Vector2d>& points);

    // Slicing helper
    struct SliceResult {
        bool valid = false;
        Eigen::Vector3d center3D;
        double radius = 0;
        double fitError = 0;
        int numPoints = 0;
    };

    SliceResult sliceAtPosition(vtkPolyData* mesh, double t);

    // Coordinate transform (3D <-> slice plane 2D)
    Eigen::Vector2d projectToPlane(const Eigen::Vector3d& point, const Eigen::Vector3d& planeOrigin);
    Eigen::Vector3d unprojectFromPlane(const Eigen::Vector2d& point2D, const Eigen::Vector3d& planeOrigin);

    // Members
    ExtractorConfig m_config;

    // PCA results
    Eigen::Vector3d m_axis;           // Principal axis (tube direction)
    Eigen::Vector3d m_axisOrigin;     // Origin point on axis
    Eigen::Vector3d m_perpAxis1;      // First perpendicular axis
    Eigen::Vector3d m_perpAxis2;      // Second perpendicular axis
    double m_axisMin;                 // Min projection along axis
    double m_axisMax;                 // Max projection along axis

    // VTK objects (reused)
    vtkSmartPointer<vtkPlane> m_cuttingPlane;
    vtkSmartPointer<vtkCutter> m_cutter;
};
