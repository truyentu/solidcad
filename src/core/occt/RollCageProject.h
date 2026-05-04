/**
 * @file RollCageProject.h
 * @brief Roll Cage project container with multi-tube management
 */

#pragma once

#include <QObject>
#include <QString>
#include <vector>
#include <memory>

#include <TopoDS_Shape.hxx>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>

#include "TubeBuilder.h"  // For CenterlineSegment

// Forward declarations
class TubeBuilder;
class DatumManager;

/**
 * @enum TubeState
 * @brief State of a tube in the workflow
 */
enum class TubeState {
    DRAWING,    // Actively being drawn - centerline editable
    FINISHED,   // Centerline complete, ready to build
    BUILT,      // Solid geometry generated
    TRIMMED     // Intersections cut (notched)
};

// Helper for state names (for UI/debug)
inline QString tubeStateToString(TubeState state) {
    switch (state) {
        case TubeState::DRAWING:  return QStringLiteral("Drawing");
        case TubeState::FINISHED: return QStringLiteral("Finished");
        case TubeState::BUILT:    return QStringLiteral("Built");
        case TubeState::TRIMMED:  return QStringLiteral("Trimmed");
    }
    return QStringLiteral("Unknown");
}

/**
 * @struct TubeNotchBoundaryLoop
 * @brief Explicit tube-surface notch boundary imported from external CAD payloads
 */
struct TubeNotchBoundaryLoop {
    QString id;
    QString sourceFeature;
    QString extraction;
    std::vector<gp_Pnt> points;
};

struct TubeCutterSegment {
    QString type;
    gp_Pnt p1;
    gp_Pnt p2;
    gp_Pnt p3;
    gp_Pnt center;
    gp_Dir normal{0, 0, 1};
    double radiusMm = 0.0;
    std::vector<gp_Pnt> points;
};

struct TubeCutterContour {
    QString id;
    QString sourceSketch;
    bool closed = false;
    std::vector<TubeCutterSegment> segments;
};

struct TubeCutExtrudeIntent {
    QString notchId;
    QString sourceFeature;
    QString sourceSolidWorksFeature;
    QString endCondition;
    double depthMm = 0.0;
    gp_Dir direction{0, 0, 1};
    QString warning;
    std::vector<TubeCutterContour> contours;
};

/**
 * @struct TubeMember
 * @brief Represents a single tube in the roll cage
 */
struct TubeMember {
    int id = 0;                          // Unique ID
    QString name;                         // Display name (e.g., "Main Hoop")
    QString partNumber;                   // Part number (e.g., "RC-MAIN-HOOP")

    // Geometry - centerline definition
    std::vector<gp_Pnt> centerlinePoints; // PI points (legacy)
    std::vector<double> bendRadii;        // Bend radius at each PI (legacy)
    std::vector<CenterlineSegment> builderSegments;  // Segments for WYSIWYG build (Option B)
    std::vector<TubeNotchBoundaryLoop> explicitNotchLoops; // Imported cut-boundary loops from SolidWorks payloads
    std::vector<TubeCutExtrudeIntent> explicitCutExtrudes; // Imported SolidWorks cut-extrude cutter intent

    // Tube dimensions
    double outerDiameter = 50.8;          // OD in mm (default 2")
    double wallThickness = 3.0;           // Wall thickness in mm

    // Material
    QString materialId;                   // Reference to material database
    QString profileId;                    // Reference to profile database

    // Built geometry
    TopoDS_Shape solidShape;              // Original OCCT solid
    TopoDS_Shape trimmedShape;            // After intersection trimming

    // Computed values
    double cutLength = 0;                 // Total cut length (mm)
    double weight = 0;                    // Weight (kg)
    int bendCount = 0;                    // Number of bends

    // State management (Phase 1)
    TubeState state = TubeState::DRAWING; // Current workflow state
    int creationOrder = 0;                // Order of creation (for equal diameter trim)

    // State flags (legacy - kept for compatibility)
    bool isBuilt = false;                 // True if solidShape is valid
    bool isTrimmed = false;               // True if trimmedShape is valid
    bool isVisible = true;                // Visibility in scene
    bool isSelected = false;              // Selection state

    // Convenience methods for state checking
    bool isDrawing() const { return state == TubeState::DRAWING; }
    bool isFinished() const { return state == TubeState::FINISHED; }
    bool hasGeometry() const { return state >= TubeState::BUILT; }
    bool canEdit() const { return state <= TubeState::FINISHED; }
    bool editRequiresRebuild() const { return state >= TubeState::BUILT; }

    // Safe cleanup for OCCT objects (prevents CRT mismatch crash on Windows)
    void nullifyShapes() {
        solidShape.Nullify();
        trimmedShape.Nullify();
    }

    TubeMember() = default;
    TubeMember(int tubeId, const QString& tubeName)
        : id(tubeId), name(tubeName) {}

    // Destructor that safely cleans up OCCT shapes
    ~TubeMember() {
        nullifyShapes();
    }

    // Move constructor
    TubeMember(TubeMember&& other) noexcept
        : id(other.id)
        , name(std::move(other.name))
        , partNumber(std::move(other.partNumber))
        , centerlinePoints(std::move(other.centerlinePoints))
        , bendRadii(std::move(other.bendRadii))
        , builderSegments(std::move(other.builderSegments))
        , explicitNotchLoops(std::move(other.explicitNotchLoops))
        , explicitCutExtrudes(std::move(other.explicitCutExtrudes))
        , outerDiameter(other.outerDiameter)
        , wallThickness(other.wallThickness)
        , materialId(std::move(other.materialId))
        , profileId(std::move(other.profileId))
        , solidShape(std::move(other.solidShape))
        , trimmedShape(std::move(other.trimmedShape))
        , cutLength(other.cutLength)
        , weight(other.weight)
        , bendCount(other.bendCount)
        , state(other.state)
        , creationOrder(other.creationOrder)
        , isBuilt(other.isBuilt)
        , isTrimmed(other.isTrimmed)
        , isVisible(other.isVisible)
        , isSelected(other.isSelected)
    {
        // Nullify source shapes to prevent double-free
        other.solidShape.Nullify();
        other.trimmedShape.Nullify();
    }

    // Move assignment
    TubeMember& operator=(TubeMember&& other) noexcept {
        if (this != &other) {
            // Clean up existing shapes first
            nullifyShapes();

            id = other.id;
            name = std::move(other.name);
            partNumber = std::move(other.partNumber);
            centerlinePoints = std::move(other.centerlinePoints);
            bendRadii = std::move(other.bendRadii);
            builderSegments = std::move(other.builderSegments);
            explicitNotchLoops = std::move(other.explicitNotchLoops);
            explicitCutExtrudes = std::move(other.explicitCutExtrudes);
            outerDiameter = other.outerDiameter;
            wallThickness = other.wallThickness;
            materialId = std::move(other.materialId);
            profileId = std::move(other.profileId);
            solidShape = std::move(other.solidShape);
            trimmedShape = std::move(other.trimmedShape);
            cutLength = other.cutLength;
            weight = other.weight;
            bendCount = other.bendCount;
            state = other.state;
            creationOrder = other.creationOrder;
            isBuilt = other.isBuilt;
            isTrimmed = other.isTrimmed;
            isVisible = other.isVisible;
            isSelected = other.isSelected;

            // Nullify source shapes
            other.solidShape.Nullify();
            other.trimmedShape.Nullify();
        }
        return *this;
    }

    // Copy constructor
    TubeMember(const TubeMember& other)
        : id(other.id)
        , name(other.name)
        , partNumber(other.partNumber)
        , centerlinePoints(other.centerlinePoints)
        , bendRadii(other.bendRadii)
        , builderSegments(other.builderSegments)
        , explicitNotchLoops(other.explicitNotchLoops)
        , explicitCutExtrudes(other.explicitCutExtrudes)
        , outerDiameter(other.outerDiameter)
        , wallThickness(other.wallThickness)
        , materialId(other.materialId)
        , profileId(other.profileId)
        , solidShape(other.solidShape)
        , trimmedShape(other.trimmedShape)
        , cutLength(other.cutLength)
        , weight(other.weight)
        , bendCount(other.bendCount)
        , state(other.state)
        , creationOrder(other.creationOrder)
        , isBuilt(other.isBuilt)
        , isTrimmed(other.isTrimmed)
        , isVisible(other.isVisible)
        , isSelected(other.isSelected)
    {}

    // Copy assignment
    TubeMember& operator=(const TubeMember& other) {
        if (this != &other) {
            nullifyShapes();

            id = other.id;
            name = other.name;
            partNumber = other.partNumber;
            centerlinePoints = other.centerlinePoints;
            bendRadii = other.bendRadii;
            builderSegments = other.builderSegments;
            explicitNotchLoops = other.explicitNotchLoops;
            explicitCutExtrudes = other.explicitCutExtrudes;
            outerDiameter = other.outerDiameter;
            wallThickness = other.wallThickness;
            materialId = other.materialId;
            profileId = other.profileId;
            solidShape = other.solidShape;
            trimmedShape = other.trimmedShape;
            cutLength = other.cutLength;
            weight = other.weight;
            bendCount = other.bendCount;
            state = other.state;
            creationOrder = other.creationOrder;
            isBuilt = other.isBuilt;
            isTrimmed = other.isTrimmed;
            isVisible = other.isVisible;
            isSelected = other.isSelected;
        }
        return *this;
    }
};

/**
 * @struct CageNode
 * @brief Represents an intersection point where tubes meet
 */
struct CageNode {
    int id = 0;                           // Unique ID
    gp_Pnt position;                      // Node position
    std::vector<int> connectedTubeIds;    // IDs of tubes connected here
    std::vector<gp_Dir> tubeDirections;   // Direction of each tube at node
    std::vector<double> connectionAngles; // Angles between adjacent tubes

    // Node type
    bool isEndpoint = false;              // True if only 1 tube connects
    bool requiresGusset = false;          // True if gusset plate needed

    // Computed geometry
    TopoDS_Shape gussetPlate;             // Generated gusset (if any)

    CageNode() : position(0, 0, 0) {}
};

/**
 * @class RollCageProject
 * @brief Container for a complete roll cage design
 *
 * Manages multiple tubes, detects intersections, and handles
 * trimming/coping operations.
 */
class RollCageProject : public QObject
{
    Q_OBJECT

public:
    explicit RollCageProject(QObject* parent = nullptr);
    ~RollCageProject() override;

    // === Project Metadata ===
    QString projectName() const { return m_projectName; }
    void setProjectName(const QString& name) { m_projectName = name; }

    QString author() const { return m_author; }
    void setAuthor(const QString& author) { m_author = author; }

    QString vehicleModel() const { return m_vehicleModel; }
    void setVehicleModel(const QString& model) { m_vehicleModel = model; }

    QString regulation() const { return m_regulation; }
    void setRegulation(const QString& reg) { m_regulation = reg; }

    // === Tube Management ===

    /**
     * @brief Add a new tube to the project
     * @param name Display name for the tube
     * @return ID of the new tube
     */
    int addTube(const QString& name);

    /**
     * @brief Add a tube with full specification
     */
    int addTube(const TubeMember& tube);

    /**
     * @brief Get tube by ID
     * @return Pointer to tube, or nullptr if not found
     */
    TubeMember* getTube(int id);
    const TubeMember* getTube(int id) const;

    /**
     * @brief Get tube by index
     */
    TubeMember* getTubeAt(int index);
    const TubeMember* getTubeAt(int index) const;

    /**
     * @brief Find tube index by ID
     * @return Index, or -1 if not found
     */
    int findTubeIndex(int id) const;

    /**
     * @brief Remove a tube
     * @return true if removed
     */
    bool removeTube(int id);

    /**
     * @brief Remove all tubes
     */
    void clearAllTubes();

    /**
     * @brief Get number of tubes
     */
    int tubeCount() const { return static_cast<int>(m_tubes.size()); }

    /**
     * @brief Get all tubes (read-only)
     */
    const std::vector<TubeMember>& tubes() const { return m_tubes; }

    /**
     * @brief Get all tubes (modifiable)
     */
    std::vector<TubeMember>& tubes() { return m_tubes; }

    // === Node Detection ===

    /**
     * @brief Automatically detect intersection nodes
     * @param tolerance Distance tolerance for considering points coincident (mm)
     *
     * Scans all tube endpoints and finds where tubes meet.
     */
    void detectNodes(double tolerance = 5.0);

    /**
     * @brief Get all detected nodes
     */
    const std::vector<CageNode>& nodes() const { return m_nodes; }

    /**
     * @brief Clear all nodes
     */
    void clearNodes() { m_nodes.clear(); }

    /**
     * @brief Get node count
     */
    int nodeCount() const { return static_cast<int>(m_nodes.size()); }

    // === Build Operations ===

    /**
     * @brief Build solid geometry for a single tube
     * @param tubeId ID of the tube to build
     * @return true if successful
     */
    bool buildTube(int tubeId);

    /**
     * @brief Build solid geometry for all tubes
     * @return true if all succeeded
     */
    bool buildAllTubes();

    /**
     * @brief Trim all intersections
     *
     * For each node, determines header/branch relationships
     * and trims branch tubes to fit header tubes.
     * @return true if all trims succeeded
     */
    bool trimAllIntersections();

    /**
     * @brief Rebuild everything (tubes + trims)
     */
    bool rebuild();

    // === Validation ===

    /**
     * @brief Check if project is valid for export
     */
    bool validate(QString& errorMessage) const;

    /**
     * @brief Get last error message
     */
    QString lastError() const { return m_lastError; }

    // === Export ===

    /**
     * @brief Export all tubes to STEP file
     */
    bool exportSTEP(const QString& path) const;

    /**
     * @brief Export a single tube to STEP file
     * @param tubeId ID of tube to export
     * @param path Output file path
     * @return true if successful
     */
    bool exportSingleTubeSTEP(int tubeId, const QString& path) const;

    /**
     * @brief Export a single tube to STL file
     * @param tubeId ID of tube to export
     * @param path Output file path
     * @return true if successful
     */
    bool exportSingleTubeSTL(int tubeId, const QString& path) const;

    /**
     * @brief Export a single tube to IGES file
     * @param tubeId ID of tube to export
     * @param path Output file path
     * @return true if successful
     */
    bool exportSingleTubeIGES(int tubeId, const QString& path) const;

    /**
     * @brief Export all tubes to STL file
     */
    bool exportSTL(const QString& path) const;

    /**
     * @brief Export all tubes to IGES file
     */
    bool exportIGES(const QString& path) const;

    /**
     * @brief Export all tubes to a folder (individual files + assembly)
     * @param folderPath Destination folder path
     * @param format Export format: "STEP", "STL", or "IGES"
     * @return true if all exports succeeded
     */
    bool exportToFolder(const QString& folderPath, const QString& format) const;

    /**
     * @brief Export BOM to CSV
     */
    bool exportBOM(const QString& path) const;

    /**
     * @brief Save project to JSON
     */
    bool saveProject(const QString& path) const;

    /**
     * @brief Load project from JSON
     */
    bool loadProject(const QString& path);

    // === Datum Geometry ===

    /**
     * @brief Get the datum manager
     */
    DatumManager* datumManager() { return m_datumManager.get(); }
    const DatumManager* datumManager() const { return m_datumManager.get(); }

    /**
     * @brief Mirror a tube across a datum plane
     * @param tubeId ID of tube to mirror
     * @param planeId ID of datum plane to mirror across
     * @return ID of the new mirrored tube, or -1 on failure
     */
    int mirrorTube(int tubeId, int planeId);

    // === Weld Gap Settings ===

    /**
     * @brief Set weld gap (gap between branch and header after coping)
     * @param gap Gap in mm (typical: 1.0 - 3.0 mm)
     */
    void setWeldGap(double gap) { m_weldGap = gap; }
    double weldGap() const { return m_weldGap; }

signals:
    void tubeAdded(int tubeId);
    void tubeRemoved(int tubeId);
    void tubeModified(int tubeId);
    void tubeBuilt(int tubeId, bool success);
    void tubeTrimmed(int tubeId, bool success);
    void nodesDetected(int nodeCount);
    void intersectionsTrimmed(int count);
    void allTubesTrimmed(bool success);
    void projectModified();
    void errorOccurred(const QString& error);

private:
    /**
     * @brief Merge nearby nodes into single nodes
     */
    void mergeNearbyNodes(double tolerance);

    /**
     * @brief Calculate angles between tubes at a node
     */
    void calculateNodeAngles(CageNode& node);

    /**
     * @brief Determine if a node requires a gusset plate
     */
    bool needsGusset(const CageNode& node) const;

    /**
     * @brief Trim a single branch tube with header
     */
    bool trimBranchWithHeader(TubeMember& branch, const TubeMember& header);

    /**
     * @brief Generate unique tube ID
     */
    int generateTubeId();

    // Project metadata
    QString m_projectName;
    QString m_author;
    QString m_vehicleModel;
    QString m_regulation;  // "FIA", "SCCA", "NASA", "Custom"

    // Tubes and nodes
    std::vector<TubeMember> m_tubes;
    std::vector<CageNode> m_nodes;

    // State
    int m_nextTubeId = 1;
    QString m_lastError;
    double m_weldGap = 1.5;  // Default weld gap in mm

    // Constants
    static constexpr double DIAMETER_TOLERANCE = 0.01;  // mm - for equal diameter comparison

    // Internal builder
    std::unique_ptr<TubeBuilder> m_tubeBuilder;

    // Datum geometry manager
    std::unique_ptr<DatumManager> m_datumManager;
};
