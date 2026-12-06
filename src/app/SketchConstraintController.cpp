// src/app/SketchConstraintController.cpp — 2D parametric sketch constraints & dimensions with QUndoStack + CadTransaction
#include "SketchConstraintController.h"
#include "SketchConstraintHelpers.h"

#include "ui/SketchToolbar.h"
#include "viewer/SketchVisualizer.h"

#include <QInputDialog>
#include <QStringList>
#include <QUndoStack>
#include <QWidget>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#endif

SketchConstraintController::SketchConstraintController(QWidget* parentWidget,
                                                       SketchVisualizer* sketchVisualizer,
                                                       SketchToolbar* sketchToolbar,
                                                       ActiveSketchProvider sketchProvider,
                                                       QObject* parent)
    : QObject(parent), m_parentWidget(parentWidget), m_sketchVisualizer(sketchVisualizer)
    , m_sketchToolbar(sketchToolbar), m_sketchProvider(std::move(sketchProvider))
{
}

void SketchConstraintController::setSketchVisualizer(SketchVisualizer* visualizer) { m_sketchVisualizer = visualizer; }
void SketchConstraintController::setSketchToolbar(SketchToolbar* toolbar) { m_sketchToolbar = toolbar; }

void SketchConstraintController::setUndoContext(QUndoStack* undoStack,
                                                TubeCAD::Model::PartDocument* partDocument,
                                                TubeCAD::Workspace::FlightRecorder* recorder,
                                                AfterSketchSyncCallback afterSync)
{
    m_undoStack = undoStack;
    m_partDocument = partDocument;
    m_flightRecorder = recorder;
    m_afterSync = std::move(afterSync);
}

TubeCAD::Model::Sketch* SketchConstraintController::requireActiveSketch(bool requireVisualizer)
{
    TubeCAD::Model::Sketch* sketch = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sketch) {
        emit statusMessage(QStringLiteral("Error: No active sketch"));
        return nullptr;
    }
    return (requireVisualizer && !m_sketchVisualizer) ? nullptr : sketch;
}

bool SketchConstraintController::isSketchStillActive(TubeCAD::Model::Sketch* sketch) const
{
    return sketch && m_sketchProvider && m_sketchProvider() == sketch && m_sketchVisualizer != nullptr;
}

void SketchConstraintController::syncSketchUiAndDependents(TubeCAD::Model::Sketch* sketch, bool clearHighlight)
{
#ifdef TUBECAD_NEW_MODEL
    if (!sketch) return;
    if (m_sketchVisualizer) {
        m_sketchVisualizer->updateAll();
        m_sketchVisualizer->updateDimensions();
        if (clearHighlight) m_sketchVisualizer->clearHighlight();
    }
    if (m_sketchToolbar) {
        const auto& conflicts = sketch->conflictingConstraintIds();
        if (!conflicts.empty()) m_sketchToolbar->updateConflictDiagnostics(conflicts);
        else m_sketchToolbar->updateDOF(sketch->degreesOfFreedom());
    }
    if (m_afterSync) m_afterSync();
    emit sketchConstraintsChanged(sketch->id());
#else
    Q_UNUSED(sketch); Q_UNUSED(clearHighlight);
#endif
}

void SketchConstraintController::emitPostApplyStatus(TubeCAD::Model::Sketch* sketch, int resultId,
                                                     const QString& successMsg, const QString& failureMsg)
{
#ifdef TUBECAD_NEW_MODEL
    if (resultId > 0 && sketch) {
        const auto& bad = sketch->conflictingConstraintIds();
        if (!bad.empty()) {
            QStringList badTags;
            for (int cid : bad) badTags << QStringLiteral("#%1").arg(cid);
            emit statusMessage(
                QStringLiteral("%1 — Over-constrained conflict on constraint(s): %2 (Ctrl+Z or What's Wrong)")
                    .arg(successMsg, badTags.join(QStringLiteral(", "))));
        } else {
            emit statusMessage(successMsg);
        }
    } else if (!failureMsg.isEmpty()) {
        emit statusMessage(failureMsg);
    }
#else
    Q_UNUSED(sketch); Q_UNUSED(resultId); Q_UNUSED(successMsg); Q_UNUSED(failureMsg);
#endif
}

int SketchConstraintController::addConstraintUndoable(TubeCAD::Solver::ConstraintType type, int e1, int e2, double val, const QString& label)
{
    return addConstraint3Undoable(type, e1, e2, -1, val, 0, label);
}

int SketchConstraintController::addConstraint3Undoable(TubeCAD::Solver::ConstraintType type, int e1, int e2, int e3, double val, int flags, const QString& label)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Add Sketch Constraint"), label,
        [=](TubeCAD::Model::Sketch& sk) { return TubeCAD::AppShell::dispatchAddConstraintToSketch(sk, type, e1, e2, e3, val, flags); },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); });
#else
    Q_UNUSED(type); Q_UNUSED(e1); Q_UNUSED(e2); Q_UNUSED(e3); Q_UNUSED(val); Q_UNUSED(flags); Q_UNUSED(label); return -1;
#endif
}

int SketchConstraintController::addSmartDimensionUndoable(int e1, int e2, double val, const QString& label)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Add Smart Dimension"), label,
        [=](TubeCAD::Model::Sketch& sk) { return (e2 >= 0) ? sk.addSmartDimension(e1, e2, val) : sk.addSmartDimension(e1, val); },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); });
#else
    Q_UNUSED(e1); Q_UNUSED(e2); Q_UNUSED(val); Q_UNUSED(label); return -1;
#endif
}

int SketchConstraintController::addConfiguredDimensionUndoable(const TubeCAD::Model::DimensionInfo& spec, const QString& label)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Add Smart Dimension"), label,
        [spec](TubeCAD::Model::Sketch& sk) { return sk.addConfiguredDimension(spec); },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); });
#else
    Q_UNUSED(spec); Q_UNUSED(label); return -1;
#endif
}

int SketchConstraintController::addDiameterDimensionUndoable(int circleId, double diameter, const QString& label)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Add Diameter Dimension"), label, [=](TubeCAD::Model::Sketch& sk) { return sk.addDiameterDimension(circleId, diameter); },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); });
#else
    Q_UNUSED(circleId); Q_UNUSED(diameter); Q_UNUSED(label); return -1;
#endif
}

bool SketchConstraintController::setDimensionDrivenUndoable(int dimId, bool driven)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Toggle Driven Dimension"), driven ? QStringLiteral("Make Dimension #%1 Driven").arg(dimId) : QStringLiteral("Make Dimension #%1 Driving").arg(dimId),
        [=](TubeCAD::Model::Sketch& sk) { return sk.setDimensionDriven(dimId, driven) ? dimId : -1; },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); }) > 0;
#else
    Q_UNUSED(dimId); Q_UNUSED(driven); return false;
#endif
}

bool SketchConstraintController::editDimensionValueUndoable(int dimId, double newValue)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Edit Sketch Dimension"), QStringLiteral("Edit Sketch Dimension #%1").arg(dimId),
        [=](TubeCAD::Model::Sketch& sk) { return sk.updateDimensionValue(dimId, newValue) ? dimId : -1; },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); }) > 0;
#else
    Q_UNUSED(dimId); Q_UNUSED(newValue); return false;
#endif
}

bool SketchConstraintController::editConstraintValueUndoable(int cid, double newValue)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Edit Sketch Constraint"), QStringLiteral("Edit Sketch Constraint #%1").arg(cid),
        [=](TubeCAD::Model::Sketch& sk) { return sk.updateConstraintValue(cid, newValue) ? cid : -1; },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); }) > 0;
#else
    Q_UNUSED(cid); Q_UNUSED(newValue); return false;
#endif
}

bool SketchConstraintController::removeDimensionUndoable(int dimId)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Remove Sketch Dimension"), QStringLiteral("Remove Sketch Dimension #%1").arg(dimId),
        [=](TubeCAD::Model::Sketch& sk) { return sk.removeDimension(dimId) ? dimId : -1; },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); }) > 0;
#else
    Q_UNUSED(dimId); return false;
#endif
}

bool SketchConstraintController::removeConstraintUndoable(int cid)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        QStringLiteral("Remove Sketch Constraint"), QStringLiteral("Remove Sketch Constraint #%1").arg(cid),
        [=](TubeCAD::Model::Sketch& sk) { return sk.removeConstraint(cid) ? cid : -1; },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); }) > 0;
#else
    Q_UNUSED(cid); return false;
#endif
}

bool SketchConstraintController::runCustomSketchMutationUndoable(
    const QString& label, const std::function<bool(TubeCAD::Model::Sketch&)>& mutate)
{
#ifdef TUBECAD_NEW_MODEL
    return TubeCAD::AppShell::executeUndoableSketchMutation(
        this, requireActiveSketch(false), m_undoStack, m_partDocument, m_flightRecorder,
        label, label,
        [mutate](TubeCAD::Model::Sketch& sk) { return (mutate && mutate(sk)) ? 1 : -1; },
        [this](int skId) { syncSketchUiAndDependents(m_partDocument ? m_partDocument->sketch(skId) : (m_sketchProvider ? m_sketchProvider() : nullptr), false); }) > 0;
#else
    Q_UNUSED(label); Q_UNUSED(mutate); return false;
#endif
}

void SketchConstraintController::onCoincidentConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    const auto& sel = m_sketchVisualizer->selectedEntityIds();
    if (sel.size() != 2) { emit statusMessage(QStringLiteral("Coincident: Select exactly 2 points (use Ctrl+Click).")); return; }
    auto it = sel.begin(); const int id1 = *it++, id2 = *it;
    auto* e1 = sketch->entity(id1); auto* e2 = sketch->entity(id2);
    if (!e1 || !e2 || e1->type() != TubeCAD::Model::SketchEntityType::Point || e2->type() != TubeCAD::Model::SketchEntityType::Point) {
        emit statusMessage(QStringLiteral("Coincident: Please select two points.")); return;
    }
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Coincident, id1, id2, 0.0, tr("Coincident Constraint"));
    if (cid > 0 && m_sketchVisualizer) m_sketchVisualizer->clearHighlight();
    emitPostApplyStatus(sketch, cid, QStringLiteral("Added coincident constraint."), QStringLiteral("Failed to add coincident constraint."));
#endif
}

void SketchConstraintController::onHorizontalConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    const int id = m_sketchVisualizer->selectedEntityId();
    auto* e = (id >= 0) ? sketch->entity(id) : nullptr;
    if (!e || e->type() != TubeCAD::Model::SketchEntityType::Line) {
        emit statusMessage(QStringLiteral("Horizontal: Select a line to make horizontal.")); return;
    }
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Horizontal, id, -1, 0.0, tr("Horizontal Constraint"));
    emitPostApplyStatus(sketch, cid, QStringLiteral("Added horizontal constraint to line %1").arg(id), QStringLiteral("Failed to add horizontal constraint."));
#endif
}

void SketchConstraintController::onVerticalConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    const int id = m_sketchVisualizer->selectedEntityId();
    auto* e = (id >= 0) ? sketch->entity(id) : nullptr;
    if (!e || e->type() != TubeCAD::Model::SketchEntityType::Line) {
        emit statusMessage(QStringLiteral("Vertical: Select a line to make vertical.")); return;
    }
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Vertical, id, -1, 0.0, tr("Vertical Constraint"));
    emitPostApplyStatus(sketch, cid, QStringLiteral("Added vertical constraint to line %1").arg(id), QStringLiteral("Failed to add vertical constraint."));
#endif
}

#ifdef TUBECAD_NEW_MODEL
namespace {
bool pickTwoLines(TubeCAD::Model::Sketch* sk, SketchVisualizer* vis, const QString& prefix, int& id1, int& id2, QString& err)
{
    const auto& sel = vis->selectedEntityIds();
    if (sel.size() != 2) { err = QStringLiteral("%1: Select exactly 2 lines (use Ctrl+Click).").arg(prefix); return false; }
    auto it = sel.begin(); id1 = *it++; id2 = *it;
    auto* e1 = sk->entity(id1); auto* e2 = sk->entity(id2);
    if (!e1 || !e2 || e1->type() != TubeCAD::Model::SketchEntityType::Line || e2->type() != TubeCAD::Model::SketchEntityType::Line) {
        err = QStringLiteral("%1: Please select two lines.").arg(prefix); return false;
    }
    return true;
}
} // namespace
#endif

void SketchConstraintController::onParallelConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    int id1 = -1, id2 = -1; QString err;
    if (!pickTwoLines(sketch, m_sketchVisualizer, QStringLiteral("Parallel"), id1, id2, err)) { emit statusMessage(err); return; }
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Parallel, id1, id2, 0.0, tr("Parallel Constraint"));
    if (cid > 0 && m_sketchVisualizer) m_sketchVisualizer->clearHighlight();
    emitPostApplyStatus(sketch, cid, QStringLiteral("Added parallel constraint."), QStringLiteral("Failed to add parallel constraint."));
#endif
}

void SketchConstraintController::onPerpendicularConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    int id1 = -1, id2 = -1; QString err;
    if (!pickTwoLines(sketch, m_sketchVisualizer, QStringLiteral("Perpendicular"), id1, id2, err)) { emit statusMessage(err); return; }
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Perpendicular, id1, id2, 0.0, tr("Perpendicular Constraint"));
    if (cid > 0 && m_sketchVisualizer) m_sketchVisualizer->clearHighlight();
    emitPostApplyStatus(sketch, cid, QStringLiteral("Added perpendicular constraint."), QStringLiteral("Failed to add perpendicular constraint."));
#endif
}

void SketchConstraintController::onEqualConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    const auto& sel = m_sketchVisualizer->selectedEntityIds();
    if (sel.size() != 2) { emit statusMessage(QStringLiteral("Equal: Select exactly 2 entities of same type (use Ctrl+Click).")); return; }
    auto it = sel.begin(); const int id1 = *it++, id2 = *it;
    auto* e1 = sketch->entity(id1); auto* e2 = sketch->entity(id2);
    if (!e1 || !e2 || e1->type() != e2->type() ||
        (e1->type() != TubeCAD::Model::SketchEntityType::Line && e1->type() != TubeCAD::Model::SketchEntityType::Circle)) {
        emit statusMessage(QStringLiteral("Equal: Please select two lines or two circles.")); return;
    }
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Equal, id1, id2, 0.0, tr("Equal Constraint"));
    if (cid > 0 && m_sketchVisualizer) m_sketchVisualizer->clearHighlight();
    emitPostApplyStatus(sketch, cid, QStringLiteral("Added equal constraint."), QStringLiteral("Failed to add equal constraint."));
#endif
}

void SketchConstraintController::onTangentConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    const auto& sel = m_sketchVisualizer->selectedEntityIds();
    if (sel.size() != 2) { emit statusMessage(QStringLiteral("Tangent: Select 2 entities (Line + Circle/Arc or Circle + Circle).")); return; }
    auto it = sel.begin(); const int id1 = *it++, id2 = *it;
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Tangent, id1, id2, 0.0, tr("Tangent Constraint"));
    if (cid > 0 && m_sketchVisualizer) m_sketchVisualizer->clearHighlight();
    emitPostApplyStatus(sketch, cid, QStringLiteral("Added tangent constraint."), QStringLiteral("Tangent requires Line + Circle/Arc or Circle + Circle."));
#endif
}

void SketchConstraintController::onDistanceConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    const int selectedId = m_sketchVisualizer->selectedEntityId();
    auto* entity = (selectedId >= 0) ? sketch->entity(selectedId) : nullptr;
    if (!entity || entity->type() != TubeCAD::Model::SketchEntityType::Line) {
        emit statusMessage(QStringLiteral("Distance: Select a line to set its length.")); return;
    }
    bool ok = false;
    const double dist = QInputDialog::getDouble(m_parentWidget, tr("Distance Constraint"), tr("Enter line length (mm):"), 100.0, 0.1, 10000.0, 2, &ok);
    if (!ok || !isSketchStillActive(sketch)) return;
    auto* fresh = sketch->entity(selectedId);
    if (!fresh || fresh->type() != TubeCAD::Model::SketchEntityType::Line) return;
    auto* ln = static_cast<TubeCAD::Model::SketchLine*>(fresh);
    if (!ln->startPoint() || !ln->endPoint()) return;
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Distance, ln->startPoint()->id(), ln->endPoint()->id(), dist,
                                          tr("Distance Constraint (%1 mm)").arg(dist));
    emitPostApplyStatus(sketch, cid, QStringLiteral("Set line length to %1mm").arg(dist), QString());
#endif
}

void SketchConstraintController::onAngleConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    int id1 = -1, id2 = -1; QString err;
    if (!pickTwoLines(sketch, m_sketchVisualizer, QStringLiteral("Angle"), id1, id2, err)) { emit statusMessage(err); return; }
    bool ok = false;
    const double ang = QInputDialog::getDouble(m_parentWidget, tr("Angle Constraint"), tr("Enter angle (degrees):"), 90.0, 0.0, 360.0, 2, &ok);
    if (!ok || !isSketchStillActive(sketch) || !sketch->entity(id1) || !sketch->entity(id2)) return;
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Angle, id1, id2, ang, tr("Angle Constraint (%1 deg)").arg(ang));
    if (cid > 0 && m_sketchVisualizer) m_sketchVisualizer->clearHighlight();
    emitPostApplyStatus(sketch, cid, QStringLiteral("Added angle constraint: %1 degrees.").arg(ang), QStringLiteral("Failed to add angle constraint."));
#endif
}

void SketchConstraintController::onRadiusConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    const int id = m_sketchVisualizer->selectedEntityId();
    auto* e = (id >= 0) ? sketch->entity(id) : nullptr;
    if (!e || (e->type() != TubeCAD::Model::SketchEntityType::Circle && e->type() != TubeCAD::Model::SketchEntityType::Arc)) {
        emit statusMessage(QStringLiteral("Radius: Select a circle or arc to set its radius.")); return;
    }
    const double initR = (e->type() == TubeCAD::Model::SketchEntityType::Circle)
        ? static_cast<TubeCAD::Model::SketchCircle*>(e)->radius()
        : static_cast<TubeCAD::Model::SketchArc*>(e)->radius();
    bool ok = false;
    const double r = QInputDialog::getDouble(m_parentWidget, tr("Radius Constraint"), tr("Enter radius (mm):"), initR, 0.1, 10000.0, 2, &ok);
    if (!ok || !isSketchStillActive(sketch) || !sketch->entity(id)) return;
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Radius, id, -1, r, tr("Radius Constraint (R%1 mm)").arg(r));
    emitPostApplyStatus(sketch, cid, QStringLiteral("Set radius to %1mm").arg(r), QStringLiteral("Failed to add radius constraint."));
#endif
}

void SketchConstraintController::onFixConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch) return;
    const int id = m_sketchVisualizer->selectedEntityId();
    auto* e = (id >= 0) ? sketch->entity(id) : nullptr;
    if (!e || e->type() != TubeCAD::Model::SketchEntityType::Point) {
        emit statusMessage(QStringLiteral("Fix: Select a point to fix its position.")); return;
    }
    const int cid = addConstraintUndoable(TubeCAD::Solver::ConstraintType::Fixed, id, -1, 0.0, tr("Fix Point"));
    emitPostApplyStatus(sketch, cid, QStringLiteral("Fixed point %1").arg(id), QStringLiteral("Failed to fix point."));
#endif
}

void SketchConstraintController::onEditSelectedDimension()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch || !m_sketchVisualizer) return;
    const int dimId = m_sketchVisualizer->selectedDimensionId();
    auto* dim = (dimId > 0) ? sketch->dimension(dimId) : nullptr;
    if (!dim) { emit statusMessage(QStringLiteral("Edit Dimension: Select a dimension first.")); return; }
    bool ok = false;
    const double val = QInputDialog::getDouble(m_parentWidget, tr("Edit Dimension"), tr("Enter value:"), dim->value, 0.01, 100000.0, 3, &ok);
    if (!ok || !isSketchStillActive(sketch)) return;
    if (editDimensionValueUndoable(dimId, val)) {
        emitPostApplyStatus(sketch, dimId, QStringLiteral("Updated dimension #%1 to %2").arg(dimId).arg(val), QString());
    }
#endif
}

void SketchConstraintController::onDeleteSelectedDimensionOrConstraint()
{
#ifdef TUBECAD_NEW_MODEL
    auto* sketch = requireActiveSketch();
    if (!sketch || !m_sketchVisualizer) return;
    const int dimId = m_sketchVisualizer->selectedDimensionId();
    if (dimId > 0 && removeDimensionUndoable(dimId)) {
        emit statusMessage(QStringLiteral("Removed dimension #%1 (Ctrl+Z to undo)").arg(dimId));
        return;
    }
    if (!sketch->conflictingConstraintIds().empty()) {
        const int conflictCid = sketch->conflictingConstraintIds().back();
        if (removeConstraintUndoable(conflictCid)) {
            emit statusMessage(QStringLiteral("Removed conflicting constraint #%1 (Ctrl+Z to undo)").arg(conflictCid));
        }
    }
#endif
}
