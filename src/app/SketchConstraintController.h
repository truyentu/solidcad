/**
 * @file SketchConstraintController.h
 * @brief Controller for 2D parametric sketch constraints & dimensions with full QUndoStack + CadTransaction support
 */

#pragma once

#include <TubeCAD/Solver/Sketch/ConstraintTypes.h>

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QUndoStack;
class QWidget;
class SketchToolbar;
class SketchVisualizer;

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
struct DimensionInfo;
} // namespace TubeCAD::Model

namespace TubeCAD::Workspace {
class FlightRecorder;
} // namespace TubeCAD::Workspace

class SketchConstraintController : public QObject
{
    Q_OBJECT

public:
    using ActiveSketchProvider = std::function<TubeCAD::Model::Sketch*()>;
    using AfterSketchSyncCallback = std::function<void()>;

    SketchConstraintController(QWidget* parentWidget,
                               SketchVisualizer* sketchVisualizer,
                               SketchToolbar* sketchToolbar,
                               ActiveSketchProvider sketchProvider,
                               QObject* parent = nullptr);
    ~SketchConstraintController() override = default;

    void setSketchVisualizer(SketchVisualizer* visualizer);
    void setSketchToolbar(SketchToolbar* toolbar);
    void setUndoContext(QUndoStack* undoStack,
                        TubeCAD::Model::PartDocument* partDocument,
                        TubeCAD::Workspace::FlightRecorder* recorder = nullptr,
                        AfterSketchSyncCallback afterSync = {});

    // === Programmatic / Undoable Constraint & Dimension APIs (Stage 2B + Stage B-1) ===
    int addConstraintUndoable(TubeCAD::Solver::ConstraintType type,
                              int entity1Id,
                              int entity2Id = -1,
                              double value = 0.0,
                              const QString& label = QString());
    int addConstraint3Undoable(TubeCAD::Solver::ConstraintType type,
                               int entity1Id,
                               int entity2Id,
                               int entity3Id,
                               double value = 0.0,
                               int flags = 0,
                               const QString& label = QString());
    int addSmartDimensionUndoable(int entity1Id,
                                  int entity2Id,
                                  double value,
                                  const QString& label = QString());
    int addConfiguredDimensionUndoable(const TubeCAD::Model::DimensionInfo& spec,
                                       const QString& label = QString());
    int addDiameterDimensionUndoable(int circleEntityId,
                                     double diameter,
                                     const QString& label = QString());
    bool setDimensionDrivenUndoable(int dimId, bool driven);
    bool editDimensionValueUndoable(int dimId, double newValue);
    bool editConstraintValueUndoable(int constraintId, double newValue);
    bool removeDimensionUndoable(int dimId);
    bool removeConstraintUndoable(int constraintId);
    bool runCustomSketchMutationUndoable(const QString& label,
                                         const std::function<bool(TubeCAD::Model::Sketch&)>& mutate);

public slots:
    void onCoincidentConstraint();
    void onHorizontalConstraint();
    void onVerticalConstraint();
    void onParallelConstraint();
    void onPerpendicularConstraint();
    void onEqualConstraint();
    void onTangentConstraint();
    void onDistanceConstraint();
    void onAngleConstraint();
    void onRadiusConstraint();
    void onFixConstraint();
    void onEditSelectedDimension();
    void onDeleteSelectedDimensionOrConstraint();

signals:
    void statusMessage(const QString& message);
    void sketchConstraintsChanged(int sketchId);

private:
    TubeCAD::Model::Sketch* requireActiveSketch(bool requireVisualizer = true);
    bool isSketchStillActive(TubeCAD::Model::Sketch* sketch) const;
    void syncSketchUiAndDependents(TubeCAD::Model::Sketch* sketch, bool clearHighlight);
    void emitPostApplyStatus(TubeCAD::Model::Sketch* sketch,
                             int resultId,
                             const QString& successMsg,
                             const QString& failureMsg);

    QPointer<QWidget> m_parentWidget;
    QPointer<SketchVisualizer> m_sketchVisualizer;
    QPointer<SketchToolbar> m_sketchToolbar;
    QPointer<QUndoStack> m_undoStack;
    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    TubeCAD::Workspace::FlightRecorder* m_flightRecorder = nullptr;
    ActiveSketchProvider m_sketchProvider;
    AfterSketchSyncCallback m_afterSync;
};
