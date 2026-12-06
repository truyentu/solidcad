/**
 * @file TubeCenterline.h
 * @brief Tube centerline container with interactive editing support
 *
 * Manages points and segments for a tube's centerline, supporting:
 * - ANCHOR/FIXED/FLEXIBLE point states
 * - Auto-generation of FLEXIBLE point when fixing
 * - Bend/arc calculation between segments
 */

#pragma once

#include "CenterlinePoint.h"
#include <QObject>
#include <vector>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>

// Forward declarations
class vtkPolyData;

/**
 * @class TubeCenterline
 * @brief Container for tube centerline with interactive editing
 */
class TubeCenterline : public QObject
{
    Q_OBJECT

public:
    explicit TubeCenterline(QObject* parent = nullptr);
    ~TubeCenterline() override;

    // === Tube Parameters ===
    double outerDiameter() const { return m_outerDiameter; }
    void setOuterDiameter(double od) { m_outerDiameter = od; m_needsRebuild = true; }

    double wallThickness() const { return m_wallThickness; }
    void setWallThickness(double wt) { m_wallThickness = wt; m_needsRebuild = true; }

    double defaultBendRadius() const { return m_defaultBendRadius; }
    void setDefaultBendRadius(double r) { m_defaultBendRadius = r; }

    // === Auto-Arc Settings ===
    bool isAutoArcEnabled() const { return m_autoArcEnabled; }
    void setAutoArcEnabled(bool enabled) { m_autoArcEnabled = enabled; }

    double angleThreshold() const { return m_angleThreshold; }
    void setAngleThreshold(double degrees) { m_angleThreshold = degrees; }

    // === Apply Radius To All Setting ===
    bool applyRadiusToAll() const { return m_applyRadiusToAll; }
    void setApplyRadiusToAll(bool apply) { m_applyRadiusToAll = apply; }

    // === Point Management ===

    /**
     * @brief Get all points
     */
    const std::vector<TubeCenterlinePoint>& points() const { return m_points; }
    std::vector<TubeCenterlinePoint>& points() { return m_points; }

    /**
     * @brief Get point count
     */
    int pointCount() const { return static_cast<int>(m_points.size()); }

    /**
     * @brief Get point by index
     */
    TubeCenterlinePoint* getPoint(int index);
    const TubeCenterlinePoint* getPoint(int index) const;

    /**
     * @brief Add anchor point (first point, attached to mesh)
     * @param position Pick position on mesh
     * @param cellId Triangle ID on mesh
     * @param baryCoords Barycentric coordinates on triangle
     * @return Index of added point
     */
    int addAnchorPoint(const gp_Pnt& position, MeshCellId cellId,
                       double baryU, double baryV, double baryW);

    /**
     * @brief Add a FIXED point directly (picked from mesh)
     * Also creates a FLEXIBLE point automatically
     * @param position Position on mesh
     * @return Index of added FIXED point
     */
    int addFixedPoint(const gp_Pnt& position);

    /**
     * @brief Add a flexible point (auto-created when fixing previous)
     * @param position Initial position
     * @return Index of added point
     */
    int addFlexiblePoint(const gp_Pnt& position);

    /**
     * @brief Fix the current flexible point
     * Creates a new flexible point at offset position
     * @param autoCreateNext If true, creates new FLEXIBLE point
     * @param bendRadius Bend radius to use (-1 = use default)
     * @return true if successful
     */
    bool fixCurrentFlexiblePoint(bool autoCreateNext = true, double bendRadius = -1.0);

    /**
     * @brief Request to fix flexible point with bend radius input if needed
     * Emits bendRadiusInputRequired signal if angle > threshold and !applyRadiusToAll
     * @return true if fixCurrentFlexiblePoint was called (no input needed),
     *         false if signal was emitted (waiting for user input)
     */
    bool requestFixFlexiblePoint();

    /**
     * @brief Unlock a fixed point for editing
     * @param index Point index
     * @return true if successful
     */
    bool unlockPoint(int index);

    /**
     * @brief Lock an unlocked point
     * @param index Point index
     * @return true if successful
     */
    bool lockPoint(int index);

    /**
     * @brief Move a point to new position
     * @param index Point index
     * @param newPosition New position
     * @return true if successful (only FLEXIBLE can move)
     */
    bool movePoint(int index, const gp_Pnt& newPosition);

    /**
     * @brief Delete a point
     * @param index Point index
     * @return true if deleted
     */
    bool deletePoint(int index);

    /**
     * @brief Get index of the current FLEXIBLE point
     * @return Index, or -1 if none
     */
    int flexiblePointIndex() const;

    /**
     * @brief Check if there's a valid anchor point
     */
    bool hasAnchor() const;

    // === Segment Management ===

    /**
     * @brief Get all segments
     */
    const std::vector<DrawingSegment>& segments() const { return m_segments; }

    /**
     * @brief Rebuild segments from points
     */
    void rebuildSegments();

    // === Bend Operations ===

    /**
     * @brief Add bend at a fixed point
     * @param pointIndex Point index (must be FIXED with adjacent lines)
     * @param radius Bend radius (CLR)
     * @return true if successful
     */
    bool addBend(int pointIndex, double radius);

    /**
     * @brief Remove bend from a point
     */
    bool removeBend(int pointIndex);

    /**
     * @brief Calculate tangent arc between two line segments
     * @return true if valid arc computed
     */
    bool calculateTangentArc(int pointIndex);

    // === Auto-Arc Operations ===

    /**
     * @brief Check if auto-arc should be inserted at a junction point
     * @param junctionIdx Index of the FIXED point at junction
     * @return true if angle exceeds threshold and arc fits
     */
    bool shouldAutoInsertArc(int junctionIdx) const;

    /**
     * @brief Insert automatic arc at junction point
     * @param junctionIdx Index of the FIXED point at junction
     * @return true if arc was inserted successfully
     */
    bool insertAutomaticArc(int junctionIdx);

    /**
     * @brief Calculate angle at a junction point
     * @param junctionIdx Index of the junction point
     * @return Angle in degrees, or 180 if invalid
     */
    double calculateJunctionAngle(int junctionIdx) const;

    // === Tangent Point Operations (Phase 2 workflow) ===

    /**
     * @brief Add a TANGENT point on an existing segment
     * @param segmentIndex Index of the segment to add point on
     * @param parameter Position along segment [0,1]
     * @return Index of added TANGENT point
     */
    int addTangentPoint(int segmentIndex, double parameter);

    /**
     * @brief Move a TANGENT point along its constrained segment
     * @param pointIndex Index of the TANGENT point
     * @param newParameter New position [0,1] along segment
     * @return true if successful
     */
    bool moveTangentPoint(int pointIndex, double newParameter);

    /**
     * @brief Get all TANGENT point indices
     */
    std::vector<int> tangentPointIndices() const;

    // === Multi-Selection ===

    /**
     * @brief Toggle point selection state
     * @param index Point index
     */
    void togglePointSelection(int index);

    /**
     * @brief Check if a point is selected
     */
    bool isPointSelected(int index) const;

    /**
     * @brief Get all selected point indices
     */
    const std::vector<int>& selectedPoints() const { return m_selectedPoints; }

    /**
     * @brief Clear all selections
     */
    void clearSelection();

    /**
     * @brief Select specific points
     */
    void selectPoints(const std::vector<int>& indices);

    // === Tube Sections ===

    /**
     * @brief Get all tube sections
     */
    const std::vector<TubeSection>& sections() const { return m_sections; }

    /**
     * @brief Add a straight tube section between two selected TANGENT points
     * @return Section ID, or -1 on failure
     */
    int addStraightSection(int startPointIdx, int endPointIdx);

    /**
     * @brief Add an arc tube section between two selected TANGENT points
     * @param radius Arc radius
     * @return Section ID, or -1 on failure
     */
    int addArcSection(int startPointIdx, int endPointIdx, double radius);

    /**
     * @brief Remove a tube section
     */
    bool removeSection(int sectionId);

    /**
     * @brief Clear all sections
     */
    void clearSections();

    // === State ===

    /**
     * @brief Check if centerline is complete (finished drawing)
     */
    bool isComplete() const { return m_isComplete; }

    /**
     * @brief Finish the centerline (fix last point, no new flexible)
     */
    void finish();

    /**
     * @brief Check if geometry needs rebuild
     */
    bool needsRebuild() const { return m_needsRebuild; }

    /**
     * @brief Mark as needing rebuild
     */
    void setNeedsRebuild(bool needs = true) { m_needsRebuild = needs; }

    /**
     * @brief Allow FIXED/TANGENT points to be moved (Shift+Drag mode)
     */
    bool allowFixedPointMove() const { return m_allowFixedPointMove; }
    void setAllowFixedPointMove(bool allow) { m_allowFixedPointMove = allow; }

    /**
     * @brief Clear all points and segments
     */
    void clear();

    // === Export to gp_Pnt vector (for TubeBuilder compatibility) ===
    std::vector<gp_Pnt> toPointVector() const;

    /**
     * @brief Export to TubeBuilder segment format (for WYSIWYG solid generation)
     *
     * Converts internal DrawingSegment format to TubeBuilder's CenterlineSegment format.
     * This ensures the solid geometry matches exactly what is shown in preview.
     *
     * Output format:
     * - LINE segments: p1 = start, p2 = end
     * - ARC segments: p1 = T1 (tangent start), p2 = mid point, p3 = T2 (tangent end)
     *
     * @return Vector of CenterlineSegment for buildSolidPipeFromSegments()
     */
    std::vector<struct CenterlineSegment> toBuilderSegments() const;

    /**
     * @brief Restore centerline from saved CenterlineSegment vector
     *
     * Used for re-editing a previously built tube. Reconstructs points and
     * segments from the builderSegments stored in TubeMember.
     *
     * @param segments Vector of CenterlineSegment from TubeMember::builderSegments
     * @return true if restoration successful
     */
    bool restoreFromBuilderSegments(const std::vector<struct CenterlineSegment>& segments);

signals:
    void pointAdded(int index);
    void pointRemoved(int index);
    void pointMoved(int index);
    void pointStateChanged(int index, PointState newState);
    void segmentsChanged();
    void bendAdded(int pointIndex);
    void bendRemoved(int pointIndex);
    void centerlineChanged();
    void centerlineCompleted();
    void selectionChanged();
    void sectionAdded(int sectionId);
    void sectionRemoved(int sectionId);

    /**
     * @brief Emitted when bend radius input is required before fixing point
     * @param flexiblePointIndex Index of the FLEXIBLE point to be fixed
     * @param calculatedAngle Bend angle in degrees at this junction
     * @param defaultRadius Default bend radius to show in dialog
     */
    void bendRadiusInputRequired(int flexiblePointIndex, double calculatedAngle, double defaultRadius);

private:
    /**
     * @brief Generate unique point ID
     */
    int generatePointId();

    /**
     * @brief Calculate offset position for new flexible point
     */
    gp_Pnt calculateFlexibleOffset(const gp_Pnt& fromPoint, int fromIndex) const;

    /**
     * @brief Validate arc can fit between segments
     */
    bool validateArcFit(int pointIndex, double radius) const;

    // Points and segments
    std::vector<TubeCenterlinePoint> m_points;
    std::vector<DrawingSegment> m_segments;

    // Tube sections (Phase 2 workflow)
    std::vector<TubeSection> m_sections;
    int m_nextSectionId = 1;

    // Multi-selection
    std::vector<int> m_selectedPoints;

    // Tube parameters
    double m_outerDiameter = 50.8;    // 2" default
    double m_wallThickness = 3.0;
    double m_defaultBendRadius = 75.0;

    // Auto-Arc settings
    bool m_autoArcEnabled = true;     // Auto-insert arcs at junctions
    double m_angleThreshold = 10.0;   // Minimum angle (degrees) to trigger arc
    bool m_applyRadiusToAll = false;  // If true, use default radius for all bends without prompting

    // State
    int m_nextPointId = 1;
    bool m_isComplete = false;
    bool m_needsRebuild = true;
    bool m_allowFixedPointMove = false;  // Shift+Drag mode flag

    // Constants
    static constexpr double FLEXIBLE_OFFSET = 100.0;  // mm offset for new flexible point
};
