// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/Sketch.h
#pragma once

#include <TubeCAD/Parametric/IParametricObject.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>
#include <QString>
#include <vector>
#include <memory>
#include <unordered_map>

// Forward declaration for OCCT
class TopoDS_Wire;
class TopoDS_Face;
class TopoDS_Edge;

namespace TubeCAD::Model {

class ISketchEntity;
class SketchPoint;
class SketchLine;
class SketchCircle;
class SketchArc;

struct SketchConstraintRecord {
    int id = 0;
    Solver::ConstraintType type = Solver::ConstraintType::Coincident;
    int entity1Id = -1;
    int entity2Id = -1;
    double value = 0.0;
    int entity3Id = -1;
    int flags = 0;
};

/**
 * @brief 2D Sketch on a plane
 *
 * Contains sketch entities and constraints.
 * Uses SolveSpace for constraint solving.
 */
class Sketch : public Parametric::IParametricObject {
public:
    explicit Sketch(int id, const Geometry::Plane& plane);
    ~Sketch() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "Sketch"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }

    // === Plane & Parametric Host Support (Stage 2A) ===
    const Geometry::Plane& plane() const { return m_plane; }
    void setPlane(const Geometry::Plane& plane);
    void setHostDocument(PartDocument* doc) noexcept { m_document = doc; }
    PartDocument* hostDocument() const noexcept { return m_document; }
    void setHostSupport(const SketchHostSupport& support);
    void clearHostSupport();
    const SketchHostSupport& hostSupport() const noexcept { return m_hostSupport; }
    TopoRefState hostSupportState() const noexcept { return m_hostSupportState; }

    // === Entity Creation ===
    SketchPoint* addPoint(double x, double y);
    SketchLine* addLine(SketchPoint* start, SketchPoint* end);
    SketchLine* addLine(double x1, double y1, double x2, double y2);
    SketchCircle* addCircle(SketchPoint* center, double radius);
    SketchCircle* addCircle(double cx, double cy, double radius);
    SketchArc* addArc(SketchPoint* center, SketchPoint* start, SketchPoint* end);

    // === Entity Management ===
    bool removeEntity(int entityId);
    ISketchEntity* entity(int id) const;
    std::vector<ISketchEntity*> entities() const;
    int entityCount() const { return static_cast<int>(m_entities.size()); }

    // === Point Access ===
    std::vector<SketchPoint*> points() const;
    void setPointPosition(int pointId, double x, double y);
    void setCircleRadius(int circleId, double radius);
    std::vector<SketchLine*> lines() const;
    std::vector<SketchCircle*> circles() const;
    std::vector<SketchArc*> arcs() const;

    // === Constraint Management ===
    int addCoincidentConstraint(int entity1, int entity2);
    int addHorizontalConstraint(int lineId);
    int addVerticalConstraint(int lineId);
    int addPerpendicularConstraint(int line1, int line2);
    int addParallelConstraint(int line1, int line2);
    int addEqualConstraint(int entity1, int entity2);
    int addFixedConstraint(int pointId);
    int addDistanceConstraint(int entity1, int entity2, double distance);
    int addAngleConstraint(int line1, int line2, double angle);
    int addRadiusConstraint(int circleOrArcId, double radius);
    int addTangentConstraint(int entity1, int entity2);
    int addHorizontalDistanceConstraint(int entity1, int entity2, double signedDist, int flags = 0);
    int addVerticalDistanceConstraint(int entity1, int entity2, double signedDist, int flags = 0);
    int addSymmetricConstraint(int point1, int point2, int axisLine);
    int addCollinearConstraint(int line1, int line2);
    int addConcentricConstraint(int entity1, int entity2);
    int addMidpointConstraint(int pointId, int lineId);
    int addPointOnLineConstraint(int pointId, int lineId);
    int addPointOnCircleConstraint(int pointId, int circleOrArcId);

    bool removeConstraint(int constraintId);
    bool updateConstraintValue(int constraintId, double newValue);
    const std::vector<SketchConstraintRecord>& constraints() const { return m_constraints; }
    const SketchConstraintRecord* constraint(int constraintId) const;

    // === Deserialization / Exact-ID Restoration ===
    SketchPoint* addPointWithId(int id, double x, double y, bool construction = false);
    SketchLine* addLineWithId(int id, SketchPoint* start, SketchPoint* end, bool construction = false);
    SketchCircle* addCircleWithId(int id, SketchPoint* center, double radius, bool construction = false);
    SketchArc* addArcWithId(int id, SketchPoint* center, SketchPoint* start, SketchPoint* end, bool construction = false);
    int addConstraintRecord(const SketchConstraintRecord& record);
    void addDimensionInfo(const DimensionInfo& dim);
    void setNextIds(int nextEntity, int nextConstraint, int nextDim);
    void forceSetNextIds(int nextEntity, int nextConstraint, int nextDim);
    int nextEntityId() const { return m_nextEntityId; }
    int nextConstraintId() const { return m_nextConstraintId; }
    int nextDimensionId() const { return m_nextDimensionId; }

    // === Dimension Management (Smart Dimension) ===
    int addSmartDimension(int entityId, double value);
    int addDiameterDimension(int circleEntityId, double diameter);
    int addSmartDimension(int entity1Id, int entity2Id, double value);
    int addConfiguredDimension(const DimensionInfo& spec);
    bool setDimensionDriven(int dimId, bool driven);
    const std::vector<DimensionInfo>& dimensions() const { return m_dimensions; }
    DimensionInfo* dimension(int dimId);
    const DimensionInfo* dimension(int dimId) const;
    bool updateDimensionValue(int dimId, double newValue);
    void setDimensionDisplayPos(int dimId, double x, double y);
    bool removeDimension(int dimId);

    // === Solving & Conflict Diagnostics (Stage 2B Two-Stage SolveSpace) ===
    bool solve();
    int degreesOfFreedom() const;
    bool isFullyConstrained() const { return degreesOfFreedom() == 0; }
    const std::vector<int>& conflictingConstraintIds() const noexcept { return m_conflictingConstraintIds; }
    Solver::ConstraintResult::Status lastSolverStatus() const noexcept { return m_lastSolverStatus; }
    bool lastSolveUsedSecondStage() const noexcept { return m_lastUsedSecondStage; }
    void clearEntitiesAndConstraints();

    // === Geometry Output ===
    bool isClosed() const;
    std::vector<SketchProfile> closedProfiles() const;
    TopoDS_Wire toWire() const;
    TopoDS_Face toFace() const;
    TopoDS_Face toFace(int profileIndex) const;
    TopoDS_Face toFaceForProfile(int profileIndex) const;
    std::vector<TopoDS_Face> toFaces() const;
    std::vector<SketchPoint*> openEndpoints() const;
    bool hasSelfIntersections() const;

private:
    int resolveSolverEntityId(int entityId) const;
    int recordConstraint(Solver::ConstraintType type, int entity1Id, int entity2Id = -1,
                         double value = 0.0, int forcedId = -1, int entity3Id = -1, int flags = 0);
    int createConstraintForDimension(const DimensionInfo& dim, double value);

    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;

    Geometry::Plane m_plane;
    PartDocument* m_document = nullptr;
    SketchHostSupport m_hostSupport;
    TopoRefState m_hostSupportState = TopoRefState::Valid;
    std::vector<std::unique_ptr<ISketchEntity>> m_entities;
    std::unique_ptr<Solver::SketchSolver> m_solver;

    int m_nextEntityId = 1;
    int m_nextConstraintId = 1;
    int m_nextDimensionId = 1;
    std::vector<SketchConstraintRecord> m_constraints;
    std::unordered_map<int, int> m_constraintSolverIds;
    std::vector<int> m_conflictingConstraintIds;
    Solver::ConstraintResult::Status m_lastSolverStatus = Solver::ConstraintResult::Status::OK;
    bool m_lastUsedSecondStage = false;
    std::vector<DimensionInfo> m_dimensions;
};

} // namespace TubeCAD::Model
