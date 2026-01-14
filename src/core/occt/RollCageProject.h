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

// Forward declarations
class TubeBuilder;

/**
 * @struct TubeMember
 * @brief Represents a single tube in the roll cage
 */
struct TubeMember {
    int id = 0;                          // Unique ID
    QString name;                         // Display name (e.g., "Main Hoop")
    QString partNumber;                   // Part number (e.g., "RC-MAIN-HOOP")

    // Geometry - centerline definition
    std::vector<gp_Pnt> centerlinePoints; // PI points
    std::vector<double> bendRadii;        // Bend radius at each PI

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

    // State flags
    bool isBuilt = false;                 // True if solidShape is valid
    bool isTrimmed = false;               // True if trimmedShape is valid
    bool isVisible = true;                // Visibility in scene
    bool isSelected = false;              // Selection state

    TubeMember() = default;
    TubeMember(int tubeId, const QString& tubeName)
        : id(tubeId), name(tubeName) {}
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

signals:
    void tubeAdded(int tubeId);
    void tubeRemoved(int tubeId);
    void tubeModified(int tubeId);
    void tubeBuilt(int tubeId, bool success);
    void nodesDetected(int nodeCount);
    void intersectionsTrimmed(int count);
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

    // Internal builder
    std::unique_ptr<TubeBuilder> m_tubeBuilder;
};
