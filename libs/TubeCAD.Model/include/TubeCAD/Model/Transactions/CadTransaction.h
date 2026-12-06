// libs/TubeCAD.Model/include/TubeCAD/Model/Transactions/CadTransaction.h
// Layer 2 Canonical CadTransaction AST & Reversible Executor (ZERO VTK/QtGui/QtWidgets, ZERO ghost features).
#pragma once

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QJsonObject>
#include <QString>

#include <memory>
#include <optional>
#include <unordered_map>
#include <variant>
#include <vector>

namespace TubeCAD::Model {

enum class CadActorKind {
    UserCard,
    Instant3D,
    SketchInteractive,
    AiCoPilot,
    MacroTubeScript
};

QString cadActorKindToString(CadActorKind actor);
CadActorKind cadActorKindFromString(const QString& s);

struct SketchStateSnapshot {
    struct PointRec { int id = -1; double x = 0.0; double y = 0.0; bool construction = false; };
    struct LineRec { int id = -1; int startId = -1; int endId = -1; bool construction = false; };
    struct CircleRec { int id = -1; int centerId = -1; double radius = 0.0; bool construction = false; };
    struct ArcRec { int id = -1; int centerId = -1; int startId = -1; int endId = -1; bool construction = false; };

    std::vector<PointRec> points;
    std::vector<LineRec> lines;
    std::vector<CircleRec> circles;
    std::vector<ArcRec> arcs;
    std::vector<SketchConstraintRecord> constraints;
    std::vector<DimensionInfo> dimensions;
    int nextEntityId = 1;
    int nextConstraintId = 1;
    int nextDimensionId = 1;

    static SketchStateSnapshot capture(const Sketch& sketch);
    static void restore(Sketch& sketch, const SketchStateSnapshot& snap, bool runSolve = true);
    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject& obj, SketchStateSnapshot& out, QString* errorOut = nullptr);
};

enum class SketchSubOpKind {
    AddConstraint,
    RemoveConstraint,
    UpdateConstraintValue,
    AddSmartDimension,
    AddDiameterDimension,
    UpdateDimensionValue,
    RemoveDimension,
    MovePoint,
    RemoveEntity
};

struct SketchSubOp {
    SketchSubOpKind kind = SketchSubOpKind::AddConstraint;
    Solver::ConstraintType constraintType = Solver::ConstraintType::Coincident;
    int targetId = -1;
    int entity1Id = -1;
    int entity2Id = -1;
    double value = 0.0;
    double valueY = 0.0;

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject& obj, SketchSubOp& out, QString* errorOut = nullptr);
};

struct CreateFeatureOp {
    int featureId = -1;     // <= 0 auto-allocates from PartDocument::nextObjectId()
    QString typeId;         // Canonical FeatureRegistry typeId, e.g. "solid.extrude"
    QString name;
    ParamBag params;
};

struct UpdateFeatureParamsOp {
    int featureId = -1;
    ParamBag beforeParams;
    ParamBag afterParams;
};

struct DeleteFeatureOp {
    std::vector<int> featureIds; // Ordered child-first -> parent-last IDs
};

struct SetSuppressedOp {
    int featureId = -1;
    bool beforeSuppressed = false;
    bool afterSuppressed = true;
};

struct SetRollbackIndexOp {
    int beforeRollbackIndex = -1;
    int afterRollbackIndex = -1;
};

struct PatchSketchOp {
    int sketchId = -1;
    QString summary;
    std::vector<SketchSubOp> subOps;
    std::optional<SketchStateSnapshot> beforeSnapshot;
    std::optional<SketchStateSnapshot> afterSnapshot;
};

struct CreateDatumPlaneOp {
    int planeId = -1; // <= 0 or < -10 symbolic auto-allocates
    QString name;
    Geometry::Plane plane = Geometry::Plane::XY();
};

struct CreateSketchOp {
    int sketchId = -1; // <= 0 symbolic auto-allocates
    QString name;
    QString supportKind = QStringLiteral("Plane"); // "Plane" | "ReferencePlane" | "SolidFace"
    Geometry::Plane plane = Geometry::Plane::XY();
    int referencePlaneId = 0;
    QString referencePlaneName;
    int hostFeatureId = -1;
    TopoRef hostFaceRef;
    QString hostFaceHandle;
    bool flipNormal = false;
    SketchStateSnapshot initialSnapshot;
};

struct WorkspaceDomainOp {
    QString domainTypeId; // e.g. "tube.bent_member", "tube.cut_weld_member", "tube.notch", "tube.corner_gusset"
    QString name;
    ParamBag params;
};

using CadOp = std::variant<
    CreateFeatureOp,
    UpdateFeatureParamsOp,
    DeleteFeatureOp,
    SetSuppressedOp,
    SetRollbackIndexOp,
    PatchSketchOp,
    CreateDatumPlaneOp,
    CreateSketchOp,
    WorkspaceDomainOp>;

struct CadTransaction {
    QString txId;
    int schemaVersion = 1;
    CadActorKind actor = CadActorKind::UserCard;
    QString intentSummary;
    bool dragCoalesced = false;
    std::vector<CadOp> ops;

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject& obj, CadTransaction& out, QString* errorOut = nullptr);
};

class ExecutedCadTransaction {
public:
    ExecutedCadTransaction();
    ~ExecutedCadTransaction();
    ExecutedCadTransaction(ExecutedCadTransaction&&) noexcept;
    ExecutedCadTransaction& operator=(ExecutedCadTransaction&&) noexcept;

    bool isValid() const noexcept;
    const CadTransaction& transaction() const noexcept;
    const QString& stateHashBefore() const noexcept;
    const QString& stateHashAfter() const noexcept;
    const std::vector<int>& createdFeatureIds() const noexcept;
    const std::vector<int>& createdTubeMemberIds() const noexcept;
    const std::unordered_map<int, int>& symbolicIdMap() const noexcept;

    bool undo(CadWorkspaceContext& ctx, QString* errorOut = nullptr);
    bool redo(CadWorkspaceContext& ctx, QString* errorOut = nullptr);

private:
    friend class CadTransactionExecutor;
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

class CadTransactionExecutor {
public:
    static QString computeDocumentStateHash(const PartDocument& doc);
    static bool execute(const CadTransaction& tx,
                        CadWorkspaceContext& ctx,
                        ExecutedCadTransaction& outExecuted,
                        QString* errorOut = nullptr);
};

} // namespace TubeCAD::Model
