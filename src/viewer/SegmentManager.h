/**
 * @file SegmentManager.h
 * @brief Manages segments (Line, Arc) for interactive tube centerline editing
 */

#pragma once

#include <QObject>
#include <vector>
#include <array>
#include <memory>

#include <vtkSmartPointer.h>
#include <vtkRenderer.h>
#include <vtkActor.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkTubeFilter.h>

#include "DraggablePointWidget.h"

/**
 * @brief Segment type enumeration
 */
enum class SegmentType {
    Line,   // 2 points - straight line
    Arc     // 3 points - arc through start, mid, end
};

/**
 * @brief Represents a single segment (Line or Arc)
 */
struct Segment {
    SegmentType type;
    std::vector<int> pointIndices;  // Indices into point list

    // For Arc: computed arc parameters
    double centerX = 0, centerY = 0, centerZ = 0;
    double radius = 0;
    double startAngle = 0, endAngle = 0;
    std::array<double, 3> normal = {0, 0, 1};  // Arc plane normal

    bool isValid = false;
};

/**
 * @brief Point classification for drag handling
 */
enum class PointType {
    OuterEndpoint,      // P0 or Pn - outer endpoints of the tube
    TangentPoint,       // T1, T2 - tangent points (arc endpoints), belongs to single bend
    SharedTangentPoint, // Tangent point shared between two bends
    Midpoint,           // M - arc midpoint
    Unknown             // Point not part of any bend
};

/**
 * @brief Information about a complete bend (Line_in -> Arc -> Line_out)
 *
 * Structure:
 *   P0 ----[Line_in]---- T1 ~~~[Arc]~~~ T2 ----[Line_out]---- P3
 *                           \    M    /
 *                            \   |   /
 *                             \  |  /
 *                              Center
 */
struct BendInfo {
    // Segment indices
    int lineInIdx = -1;     // Line segment before arc
    int arcIdx = -1;        // Arc segment
    int lineOutIdx = -1;    // Line segment after arc

    // Point indices in this bend
    int p0Idx = -1;         // Outer endpoint of line_in
    int t1Idx = -1;         // Tangent point 1 (arc start)
    int midIdx = -1;        // Arc midpoint
    int t2Idx = -1;         // Tangent point 2 (arc end)
    int p3Idx = -1;         // Outer endpoint of line_out

    // Bend parameters (radius is FIXED when dragging)
    double bendRadius = 0;  // Bend radius (FIXED during drag)
    double bendAngle = 0;   // Bend angle in degrees
    double rotationAngle = 0; // Rotation angle (C-axis) relative to previous bend, degrees

    // Plane information
    std::array<double, 3> planeNormal = {0, 0, 1};  // Normal vector of bend plane
    std::array<double, 3> planeOrigin = {0, 0, 0};  // Origin point of plane (usually T1)

    // Flags
    bool isFirstBend = false;   // True if this is the first bend (plane is fixed)
    bool isValid = false;       // True if bend info is valid
};

/**
 * @class SegmentManager
 * @brief Manages draggable points and segments for tube centerline editing
 *
 * Workflow:
 * 1. User clicks to add points (with drag-drop adjustment)
 * 2. Points are connected as Line (2 points) or Arc (3 points) segments
 * 3. Preview shows centerline and tube
 * 4. User confirms to build final tube geometry
 */
class SegmentManager : public QObject
{
    Q_OBJECT

public:
    explicit SegmentManager(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SegmentManager();

    // === Point Management ===

    /**
     * @brief Add a new draggable point
     * @return Index of the new point
     */
    int addPoint(double x, double y, double z);

    /**
     * @brief Update point position
     */
    void updatePoint(int index, double x, double y, double z);

    /**
     * @brief Remove a point and associated segments
     */
    void removePoint(int index);

    /**
     * @brief Get point position
     */
    bool getPoint(int index, double& x, double& y, double& z) const;

    /**
     * @brief Get number of points
     */
    int pointCount() const;

    /**
     * @brief Clear all points and segments
     */
    void clearAll();

    // === Segment Management ===

    /**
     * @brief Create a line segment between two points
     */
    int createLineSegment(int pointIndex1, int pointIndex2);

    /**
     * @brief Create an arc segment through three points
     * @param startIdx Start point index
     * @param midIdx Mid point index (arc passes through)
     * @param endIdx End point index
     */
    int createArcSegment(int startIdx, int midIdx, int endIdx);

    /**
     * @brief Create tangent arc between two points that are endpoints of line segments
     * @param point1Idx First point index (must be endpoint of a line segment)
     * @param point2Idx Second point index (must be endpoint of a line segment)
     * @param bendRadius Bend radius for the arc
     * @return Index of new arc segment, or -1 on failure
     *
     * This creates an arc that is tangent to both line segments at the selected endpoints.
     * The arc uses the specified bendRadius.
     * User selects exactly 2 points that are endpoints of different line segments.
     */
    int createTangentArcFromPoints(int point1Idx, int point2Idx, double bendRadius);

    /**
     * @brief Recalculate coplanarity for a bend after point drag
     * @param movedPointIdx The point that was just dragged
     *
     * Finds the bend (arc + 2 lines) containing this point and projects
     * all other points in the bend onto the new bend plane.
     */
    void recalculateBendCoplanarity(int movedPointIdx);

    /**
     * @brief Recalculate tangent arc after endpoint drag
     * @param movedPointIdx The point that was just dragged (P0 or P3)
     *
     * When P0 or P3 is dragged, recalculates T1, T2, and M to maintain
     * tangency between the arc and the two line segments.
     */
    void recalculateTangentArc(int movedPointIdx);

    /**
     * @brief Recalculate arc when tangent point (T1 or T2) is dragged
     * @param movedPointIdx The tangent point that was just dragged
     *
     * When T1 or T2 is dragged freely, recalculates the arc center, radius,
     * and midpoint M to maintain tangency with the line segments.
     * The bendRadius is recalculated based on the new T1/T2 position.
     */
    void recalculateArcFromTangentPoint(int movedPointIdx);

    // === Multi-Bend Management ===

    /**
     * @brief Build the list of bends from current segments
     *
     * Scans all segments to find arcs and their connected lines,
     * creating BendInfo structures for each complete bend.
     * Should be called after creating/removing segments.
     */
    void buildBendList();

    /**
     * @brief Classify a point for drag handling
     * @param pointIdx The point index to classify
     * @return PointType indicating how this point should be handled when dragged
     */
    PointType classifyPoint(int pointIdx) const;

    /**
     * @brief Find which bend contains a given point
     * @param pointIdx The point to search for
     * @return Bend index, or -1 if not found
     */
    int findBendContainingPoint(int pointIdx) const;

    /**
     * @brief Find all bends affected by moving a point
     * @param pointIdx The point being moved
     * @return Vector of bend indices that are affected
     */
    std::vector<int> findAffectedBends(int pointIdx) const;

    /**
     * @brief Recalculate a bend while keeping radius fixed
     * @param bendIdx Index of the bend in m_bends
     * @param movedPointIdx The point that was moved (-1 if recalculating due to propagation)
     *
     * When P0 or P3 is dragged, recalculates T1, T2, M positions
     * to maintain tangency while keeping bendRadius fixed.
     */
    void recalculateBendWithFixedRadius(int bendIdx, int movedPointIdx);

    /**
     * @brief Handle dragging of a shared tangent point between two bends
     * @param pointIdx The shared point being dragged
     *
     * Updates both adjacent bends and propagates changes forward.
     */
    void handleSharedPointDrag(int pointIdx);

    /**
     * @brief Propagate changes forward from a bend
     * @param startBendIdx Index of first bend to update
     *
     * Updates all bends from startBendIdx to end, maintaining
     * the first bend's plane as fixed reference.
     */
    void propagateForward(int startBendIdx);

    /**
     * @brief Update rotation angle between two consecutive bends
     * @param bendIdx Index of the bend (calculates angle relative to previous)
     */
    void updateRotationAngle(int bendIdx);

    /**
     * @brief Get bend info by index
     */
    const BendInfo* getBend(int index) const;

    /**
     * @brief Get number of bends
     */
    int bendCount() const { return static_cast<int>(m_bends.size()); }

    /**
     * @brief Remove a segment
     */
    void removeSegment(int segmentIndex);

    /**
     * @brief Get segment count
     */
    int segmentCount() const;

    /**
     * @brief Get segment info
     */
    const Segment* getSegment(int index) const;

    // === Selection ===

    /**
     * @brief Set selected point index (-1 for none)
     */
    void setSelectedPoint(int index);

    /**
     * @brief Get selected point index
     */
    int selectedPoint() const { return m_selectedPointIndex; }

    /**
     * @brief Toggle point selection (for multi-select with Ctrl+click)
     * @param clearAutoSelect If true and clicking unselected point, clears previous auto-selection first
     */
    void togglePointSelection(int index, bool clearAutoSelect = true);

    /**
     * @brief Add point to selection
     */
    void addToSelection(int index);

    /**
     * @brief Clear all selections
     */
    void clearSelection();

    /**
     * @brief Get all selected point indices
     */
    const std::vector<int>& selectedPoints() const { return m_selectedPoints; }

    /**
     * @brief Get number of selected points
     */
    int selectionCount() const { return static_cast<int>(m_selectedPoints.size()); }

    /**
     * @brief Set hovered point index (-1 for none)
     */
    void setHoveredPoint(int index);

    /**
     * @brief Find point near screen position
     * @return Point index or -1 if none found
     */
    int findPointAt(double displayX, double displayY, double tolerance = 10.0);

    // === Visualization ===

    /**
     * @brief Set tube radius for preview
     */
    void setTubeRadius(double radius);
    double tubeRadius() const { return m_tubeRadius; }

    /**
     * @brief Set point widget radius
     */
    void setPointRadius(double radius);

    /**
     * @brief Set visibility
     */
    void setVisible(bool visible);
    void setPointsVisible(bool visible);
    void setSegmentsVisible(bool visible);
    void setCenterlineVisible(bool visible);
    void setTubePreviewVisible(bool visible);

    /**
     * @brief Set tube preview opacity
     */
    void setTubeOpacity(double opacity);

    /**
     * @brief Update all visualization
     */
    void updateVisualization();

    // === Centerline Generation ===

    /**
     * @brief Generate centerline points from all segments
     * @param resolution Points per unit length for arcs
     * @return List of 3D points forming the centerline
     */
    std::vector<std::array<double, 3>> generateCenterlinePoints(double resolution = 0.1) const;

    /**
     * @brief Get segments for OCCT TubeBuilder
     * @return Vector of CenterlineSegment ready for TubeBuilder::buildCenterlineFromSegments()
     */
    std::vector<struct CenterlineSegment> getSegmentsForExport() const;

    // === Colors ===
    void setPointColor(double r, double g, double b);
    void setSelectedPointColor(double r, double g, double b);
    void setHoverPointColor(double r, double g, double b);
    void setCenterlineColor(double r, double g, double b);
    void setTubeColor(double r, double g, double b);

signals:
    void pointAdded(int index);
    void pointMoved(int index, double x, double y, double z);
    void pointRemoved(int index);
    void segmentCreated(int index);
    void segmentRemoved(int index);
    void selectionChanged(int pointIndex);
    void multiSelectionChanged(const std::vector<int>& selectedIndices);

private:
    // === Arc Calculation ===

    /**
     * @brief Calculate arc parameters from 3 points
     */
    bool calculateArcParameters(const std::array<double, 3>& p1,
                                const std::array<double, 3>& p2,
                                const std::array<double, 3>& p3,
                                Segment& segment);

    /**
     * @brief Generate points along an arc
     */
    std::vector<std::array<double, 3>> generateArcPoints(const Segment& arc, int numPoints) const;

    // === Visualization Update ===
    void updateCenterlineActor();
    void updateTubeActor();
    void createVisualizationActors();

private:
    vtkRenderer* m_renderer;

    // Draggable points
    std::vector<std::unique_ptr<DraggablePointWidget>> m_points;

    // Segments
    std::vector<Segment> m_segments;

    // Multi-bend management
    std::vector<BendInfo> m_bends;  // List of all bends in the tube

    // Selection state
    int m_selectedPointIndex = -1;
    int m_hoveredPointIndex = -1;
    std::vector<int> m_selectedPoints;  // Multi-selection support
    bool m_isAutoSelection = false;     // True if current selection is from auto-select after add

    // Visualization
    double m_tubeRadius = 25.0;
    double m_pointRadius = 1.0;
    double m_tubeOpacity = 0.4;

    bool m_visible = true;
    bool m_pointsVisible = true;
    bool m_centerlineVisible = true;
    bool m_tubePreviewVisible = true;

    // Colors
    double m_pointColor[3] = {1.0, 0.3, 0.3};
    double m_selectedPointColor[3] = {0.0, 1.0, 0.0};
    double m_hoverPointColor[3] = {1.0, 1.0, 0.0};
    double m_centerlineColor[3] = {1.0, 1.0, 0.0};
    double m_tubeColor[3] = {0.0, 0.8, 1.0};

    // VTK actors
    vtkSmartPointer<vtkActor> m_centerlineActor;
    vtkSmartPointer<vtkActor> m_tubeActor;
    vtkSmartPointer<vtkPolyData> m_centerlinePolyData;
    vtkSmartPointer<vtkTubeFilter> m_tubeFilter;
};
