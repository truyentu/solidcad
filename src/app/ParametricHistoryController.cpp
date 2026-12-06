// src/app/ParametricHistoryController.cpp
#include "ParametricHistoryController.h"

#include "FusionShellController.h"
#include "SolidToolController.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/SketchBasedFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>

#include <BRepAdaptor_Surface.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Pln.hxx>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QStringList>
#include <QUndoCommand>
#include <QUndoStack>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {
class HistoryFunctionalUndoCmd : public QUndoCommand {
public:
    HistoryFunctionalUndoCmd(const QString& text, std::function<void()> doFn, std::function<void()> undoFn)
        : QUndoCommand(text), m_do(std::move(doFn)), m_undo(std::move(undoFn)) {}
    void redo() override { if (m_do) m_do(); }
    void undo() override { if (m_undo) m_undo(); }
private:
    std::function<void()> m_do;
    std::function<void()> m_undo;
};
} // namespace

ParametricHistoryController::ParametricHistoryController(
    TubeCAD::Model::PartDocument* partDocument, FeatureTreeWidget* featureTree,
    FusionShellController* fusionShell, SolidToolController* solidController,
    VTKViewerWidget* vtkWidget, QUndoStack* undoStack, QObject* parent)
    : QObject(parent), m_partDocument(partDocument), m_featureTree(featureTree)
    , m_fusionShell(fusionShell), m_solidController(solidController)
    , m_vtkWidget(vtkWidget), m_undoStack(undoStack)
{
    if (m_featureTree) {
        connect(m_featureTree, &FeatureTreeWidget::featureDoubleClicked, this, [this](TubeCAD::Model::IFeature* f) {
            if (f) openEditFeatureCard(f->id());
        });
        connect(m_featureTree, &FeatureTreeWidget::editFeatureRequested, this, &ParametricHistoryController::openEditFeatureCard);
        connect(m_featureTree, &FeatureTreeWidget::editSketchPlaneRequested, this, &ParametricHistoryController::openEditSketchPlaneDialog);
        connect(m_featureTree, &FeatureTreeWidget::suppressFeature, this, &ParametricHistoryController::toggleSuppressFeature);
        connect(m_featureTree, &FeatureTreeWidget::deleteFeatureRequested, this, &ParametricHistoryController::requestDeleteFeatureWithCheck);
        connect(m_featureTree, &FeatureTreeWidget::rollbackToFeatureRequested, this, &ParametricHistoryController::rollbackToFeature);
        connect(m_featureTree, &FeatureTreeWidget::rollToEndRequested, this, &ParametricHistoryController::rollToEnd);
        connect(m_featureTree, &FeatureTreeWidget::whatsWrongRequested, this, &ParametricHistoryController::showWhatsWrongDialog);
        connect(m_featureTree, &FeatureTreeWidget::featureSelected, this, [this](TubeCAD::Model::IFeature* f) {
            if (!f || !m_partDocument) return;
            m_featureTree->highlightDependencyChain(
                TubeCAD::Model::PartHistoryOps::directParentsOf(*m_partDocument, f->id()),
                TubeCAD::Model::PartHistoryOps::allDownstreamDependentsOf(*m_partDocument, f->id()));
        });
    }
    if (m_fusionShell) {
        if (auto* tl = m_fusionShell->timelineBar()) {
            connect(tl, &TubeCAD::UI::ParametricTimelineBar::nodeActivated, this, &ParametricHistoryController::timelineNodeSelected);
            connect(tl, &TubeCAD::UI::ParametricTimelineBar::nodeDoubleClicked, this, [this](const QString& nid) {
                if (nid.startsWith(QLatin1String("feature_"))) {
                    openEditFeatureCard(nid.mid(8).toInt());
                } else if (nid.startsWith(QLatin1String("sketch_")) && m_partDocument) {
                    if (auto* sk = m_partDocument->sketch(nid.mid(7).toInt())) emit timelineSketchEditRequested(sk);
                }
            });
            connect(tl, &TubeCAD::UI::ParametricTimelineBar::nodeContextMenuRequested,
                    this, &ParametricHistoryController::showTimelineContextMenu);
            connect(tl, &TubeCAD::UI::ParametricTimelineBar::rollbackHandleClicked, this, &ParametricHistoryController::rollToEnd);
            connect(tl, &TubeCAD::UI::ParametricTimelineBar::rollbackOrdinalDragged, this, &ParametricHistoryController::rollbackToOrdinal);
        }
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged, this, &ParametricHistoryController::onEditCardPropertyChanged);
            connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested, this, &ParametricHistoryController::commitEditFeatureCard);
            connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested, this, &ParametricHistoryController::cancelEditFeatureCard);
        }
    }
    if (m_partDocument) {
        connect(m_partDocument, &TubeCAD::Model::PartDocument::recomputeFinished,
                this, &ParametricHistoryController::syncTreeAndTimelineState);
    }
    qApp->installEventFilter(this);
}

ParametricHistoryController::~ParametricHistoryController()
{
    qApp->removeEventFilter(this);
}

bool ParametricHistoryController::eventFilter(QObject* watched, QEvent* event)
{
    if (m_editingFeatureId >= 0 && event &&
        (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
            cancelEditFeatureCard();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void ParametricHistoryController::openEditSketchPlaneDialog(TubeCAD::Model::Sketch* sketch)
{
    if (!sketch || !m_partDocument) return;
    QDialog dlg(m_vtkWidget);
    dlg.setWindowTitle(tr("Edit Sketch Plane — %1").arg(sketch->name()));
    auto* lay = new QVBoxLayout(&dlg);
    auto* combo = new QComboBox(&dlg);

    struct RehostTarget {
        int refPlaneId = 0;
        int hostFeatureId = -1;
        TubeCAD::Model::TopoRef faceRef;
        TubeCAD::Geometry::Plane fallbackPlane = TubeCAD::Geometry::Plane::XY();
    };
    std::vector<RehostTarget> targets;
    auto addTarget = [&](const QString& label, const RehostTarget& t) {
        combo->addItem(label, static_cast<int>(targets.size()));
        targets.push_back(t);
    };
    addTarget(tr("Front Plane (XY)"), {-1, -1, {}, TubeCAD::Geometry::Plane::XY()});
    addTarget(tr("Top Plane (XZ)"), {-2, -1, {}, TubeCAD::Geometry::Plane::XZ()});
    addTarget(tr("Right Plane (YZ)"), {-3, -1, {}, TubeCAD::Geometry::Plane::YZ()});
    for (const auto& rp : m_partDocument->referencePlanes()) {
        if (!rp.isDefault) addTarget(rp.name, {rp.id, -1, {}, rp.plane});
    }
    // Expose planar 3D faces of upstream solid bodies with persistent TopoRef v2 attachment (excluding downstream dependents)
    const auto downstream = TubeCAD::Model::PartHistoryOps::allDownstreamDependentsOf(*m_partDocument, sketch->id());
    for (const auto& b : m_partDocument->bodyRegistry().activeBodies()) {
        if (b.shape.IsNull()) continue;
        if (std::find(downstream.begin(), downstream.end(), b.sourceFeatureId) != downstream.end()) continue;
        const auto* hostFeat = m_partDocument->feature(b.sourceFeatureId);
        const TopoDS_Shape& ownerShape = (hostFeat && hostFeat->hasShape()) ? hostFeat->shape() : b.shape;
        int fIdx = 0;
        for (TopExp_Explorer exp(b.shape, TopAbs_FACE); exp.More(); exp.Next(), ++fIdx) {
            const auto face = TopoDS::Face(exp.Current());
            BRepAdaptor_Surface surf(face);
            if (surf.GetType() != GeomAbs_Plane) continue;
            const gp_Pln gpPl = surf.Plane();
            gp_Dir n = gpPl.Axis().Direction();
            if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
            const gp_Pnt loc = gpPl.Location();
            const gp_Dir xDir = gpPl.XAxis().Direction();
            const auto fRef = TubeCAD::Model::TopoRefResolver::captureFaceRef(
                b.bodyId, b.sourceFeatureId, TubeCAD::Model::TopoRole::GenericFace, -1,
                face, ownerShape, hostFeat ? hostFeat->shapeHistory() : nullptr);
            addTarget(
                tr("%1 · Planar Face #%2").arg(b.name).arg(fIdx + 1),
                {0, b.sourceFeatureId, fRef, TubeCAD::Geometry::Plane(
                    TubeCAD::Geometry::Point3(loc.X(), loc.Y(), loc.Z()),
                    TubeCAD::Geometry::Vector3(n.X(), n.Y(), n.Z()),
                    TubeCAD::Geometry::Vector3(xDir.X(), xDir.Y(), xDir.Z()))});
            if (fIdx >= 64) break;
        }
    }
    auto* flipChk = new QCheckBox(tr("Flip Plane Normal"), &dlg);
    auto* btnRow = new QHBoxLayout();
    auto* okB = new QPushButton(tr("Reattach && Rebuild"), &dlg);
    auto* cancelB = new QPushButton(tr("Cancel"), &dlg);
    connect(okB, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(cancelB, &QPushButton::clicked, &dlg, &QDialog::reject);
    btnRow->addStretch(1); btnRow->addWidget(okB); btnRow->addWidget(cancelB);
    lay->addWidget(new QLabel(tr("Select new host plane or planar 3D face for %1:").arg(sketch->name()), &dlg));
    lay->addWidget(combo); lay->addWidget(flipChk); lay->addLayout(btnRow);
    if (dlg.exec() != QDialog::Accepted) return;

    const int chosenIdx = std::clamp(combo->currentData().toInt(), 0, static_cast<int>(targets.size()) - 1);
    const RehostTarget chosen = targets[static_cast<size_t>(chosenIdx)];
    const auto oldSupport = sketch->hostSupport();
    const auto oldPl = sketch->plane();
    const int skId = sketch->id();
    const bool flip = flipChk->isChecked();

    auto applyNew = [this, skId, chosen, flip]() {
        if (!m_partDocument) return;
        if (chosen.refPlaneId != 0) {
            TubeCAD::Model::PartHistoryOps::reattachSketchToReferencePlane(*m_partDocument, skId, chosen.refPlaneId, flip);
        } else if (chosen.hostFeatureId >= 0 && chosen.faceRef.isValidRef()) {
            if (!TubeCAD::Model::PartHistoryOps::reattachSketchToSolidFace(*m_partDocument, skId, chosen.hostFeatureId, chosen.faceRef, flip)) {
                TubeCAD::Model::PartHistoryOps::reattachSketchPlane(*m_partDocument, skId, chosen.fallbackPlane, flip);
            }
        } else {
            TubeCAD::Model::PartHistoryOps::reattachSketchPlane(*m_partDocument, skId, chosen.fallbackPlane, flip);
        }
        if (m_solidController) m_solidController->forceRefreshViews();
    };
    auto applyOld = [this, skId, oldSupport, oldPl]() {
        if (!m_partDocument) return;
        if (auto* sk = m_partDocument->sketch(skId)) sk->setPlane(oldPl);
        if (oldSupport.kind == TubeCAD::Model::SketchHostKind::ReferencePlane) {
            if (!TubeCAD::Model::PartHistoryOps::reattachSketchToReferencePlane(*m_partDocument, skId, oldSupport.referencePlaneId, oldSupport.flipNormal)) {
                if (auto* sk = m_partDocument->sketch(skId)) { sk->setHostSupport(oldSupport); m_partDocument->syncSketchDependencies(); m_partDocument->markDirty(skId); m_partDocument->recompute(); }
            }
        } else if (oldSupport.kind == TubeCAD::Model::SketchHostKind::SolidFace && oldSupport.faceRef.isValidRef()) {
            if (!TubeCAD::Model::PartHistoryOps::reattachSketchToSolidFace(*m_partDocument, skId, oldSupport.hostFeatureId, oldSupport.faceRef, oldSupport.flipNormal)) {
                if (auto* sk = m_partDocument->sketch(skId)) { sk->setHostSupport(oldSupport); m_partDocument->syncSketchDependencies(); m_partDocument->markDirty(skId); m_partDocument->recompute(); }
            }
        } else {
            TubeCAD::Model::PartHistoryOps::reattachSketchPlane(*m_partDocument, skId, oldPl, false);
        }
        if (m_solidController) m_solidController->forceRefreshViews();
    };
    if (m_undoStack) m_undoStack->push(new HistoryFunctionalUndoCmd(tr("Edit Sketch Plane"), applyNew, applyOld));
    else applyNew();
    emit statusMessage(tr("Re-attached '%1' to '%2' and rebuilt downstream features").arg(sketch->name(), combo->currentText()));
}

void ParametricHistoryController::toggleSuppressFeature(int featureId, bool suppress)
{
    if (!m_partDocument) return;
    auto* f = m_partDocument->feature(featureId);
    if (!f) return;
    const QString label = suppress ? tr("Suppress %1").arg(f->name()) : tr("Unsuppress %1").arg(f->name());
    if (m_undoStack) {
        TubeCAD::Model::CadTransaction tx;
        tx.txId = QStringLiteral("tx_sup_%1_%2").arg(featureId).arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        tx.intentSummary = label;
        tx.ops.push_back(TubeCAD::Model::SetSuppressedOp{featureId, f->isSuppressed(), suppress});
        QPointer<SolidToolController> sc(m_solidController);
        QPointer<ParametricHistoryController> self(this);
        m_undoStack->push(new TubeCAD::App::CadTransactionUndoCommand(
            m_partDocument, std::move(tx), label, m_flightRecorder, [sc, self]() {
                if (sc) sc->forceRefreshViews();
                if (self) self->syncTreeAndTimelineState();
            }));
    } else {
        f->setSuppressed(suppress);
        m_partDocument->markDirty(featureId);
        m_partDocument->recompute();
        if (m_solidController) m_solidController->forceRefreshViews();
        syncTreeAndTimelineState();
    }
}

void ParametricHistoryController::requestDeleteFeatureWithCheck(int featureId)
{
    if (!m_partDocument) return;
    auto* f = m_partDocument->feature(featureId);
    if (!f) return;
    const auto children = TubeCAD::Model::PartHistoryOps::allDownstreamDependentsOf(*m_partDocument, featureId);
    int childFeatureCount = 0;
    for (int cid : children) {
        if (m_partDocument->feature(cid) != nullptr) ++childFeatureCount;
    }
    QString msg = tr("Delete feature '%1'?").arg(f->name());
    if (childFeatureCount > 0) {
        msg += tr("\n\n%1 dependent child feature(s) will also be removed.").arg(childFeatureCount);
    }
    if (QMessageBox::question(m_vtkWidget, tr("Confirm Delete Feature"), msg) != QMessageBox::Yes) return;
    deleteFeaturesUndoably(featureId);
}

void ParametricHistoryController::deleteFeaturesUndoably(int featureId)
{
    if (!m_partDocument) return;
    auto* f = m_partDocument->feature(featureId);
    if (!f) return;
    if (m_editingFeatureId == featureId) cancelEditIfActive();
    const auto children = TubeCAD::Model::PartHistoryOps::allDownstreamDependentsOf(*m_partDocument, featureId);
    std::vector<int> orderedIds;
    for (auto it = children.rbegin(); it != children.rend(); ++it) {
        if (m_partDocument->feature(*it) != nullptr) orderedIds.push_back(*it);
    }
    orderedIds.push_back(featureId);

    const QString label = tr("Delete %1").arg(f->name());
    if (m_undoStack) {
        TubeCAD::Model::CadTransaction tx;
        tx.txId = QStringLiteral("tx_del_%1_%2").arg(featureId).arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        tx.intentSummary = label;
        tx.ops.push_back(TubeCAD::Model::DeleteFeatureOp{std::move(orderedIds)});
        QPointer<SolidToolController> sc(m_solidController);
        QPointer<ParametricHistoryController> self(this);
        m_undoStack->push(new TubeCAD::App::CadTransactionUndoCommand(
            m_partDocument, std::move(tx), label, m_flightRecorder, [sc, self]() {
                if (sc) sc->forceRefreshViews();
                if (self) self->syncTreeAndTimelineState();
            }));
    } else {
        for (int fid : orderedIds) m_partDocument->removeFeature(fid);
        m_partDocument->recompute();
        if (m_solidController) m_solidController->forceRefreshViews();
        syncTreeAndTimelineState();
    }
    emit statusMessage(tr("%1 completed (press Ctrl+Z to undo)").arg(label));
}

void ParametricHistoryController::rollbackToOrdinal(int featureOrdinal)
{
    if (!m_partDocument) return;
    m_partDocument->setRollbackIndex(featureOrdinal);
    if (m_solidController) m_solidController->forceRefreshViews();
    syncTreeAndTimelineState();
    if (featureOrdinal < 0) {
        emit statusMessage(tr("Rollback Bar moved to end of Feature History"));
    } else {
        emit statusMessage(tr("Rolled back history to ordinal %1 — new features insert here").arg(featureOrdinal));
    }
}

void ParametricHistoryController::rollbackToFeature(int featureId)
{
    if (!m_partDocument) return;
    const auto& feats = m_partDocument->features();
    for (size_t i = 0; i < feats.size(); ++i) {
        if (feats[i] && feats[i]->id() == featureId) {
            m_partDocument->setRollbackIndex(static_cast<int>(i + 1));
            if (m_solidController) m_solidController->forceRefreshViews();
            syncTreeAndTimelineState();
            emit statusMessage(tr("Rolled back history after '%1' — new features insert here").arg(feats[i]->name()));
            return;
        }
    }
}

void ParametricHistoryController::rollToEnd()
{
    rollbackToOrdinal(-1);
}

void ParametricHistoryController::showWhatsWrongDialog(int focusFeatureId)
{
    Q_UNUSED(focusFeatureId);
    if (!m_partDocument) return;
    const auto diags = TubeCAD::Model::PartHistoryOps::collectWhatIsWrongDiagnostics(*m_partDocument);
    if (diags.empty()) {
        QMessageBox::information(m_vtkWidget, tr("What's Wrong"), tr("All parametric sketches & features rebuilt cleanly with 0 warnings/errors."));
        return;
    }
    QDialog dlg(m_vtkWidget);
    dlg.setWindowTitle(tr("What's Wrong — Rebuild & Solver Diagnostics"));
    auto* lay = new QVBoxLayout(&dlg);
    for (const auto& d : diags) {
        auto* row = new QHBoxLayout();
        row->addWidget(new QLabel(QStringLiteral("⚠ [%1] %2 — %3").arg(d.code, d.featureName, d.message), &dlg), 1);
        if (d.featureType == QLatin1String("Sketch")) {
            auto* editSkBtn = new QPushButton(tr("Edit Sketch…"), &dlg);
            connect(editSkBtn, &QPushButton::clicked, &dlg, [this, &dlg, sid = d.featureId]() {
                dlg.accept();
                if (m_partDocument) if (auto* sk = m_partDocument->sketch(sid)) emit timelineSketchEditRequested(sk);
            });
            row->addWidget(editSkBtn);
            if (!d.conflictingConstraintIds.empty()) {
                const int badCid = d.conflictingConstraintIds.back();
                auto* fixBtn = new QPushButton(tr("Remove #%1").arg(badCid), &dlg);
                connect(fixBtn, &QPushButton::clicked, &dlg, [this, &dlg, sid = d.featureId, badCid]() {
                    dlg.accept();
                    if (!m_partDocument) return;
                    auto* sk = m_partDocument->sketch(sid);
                    if (!sk) return;
                    const auto beforeSnap = TubeCAD::Model::SketchStateSnapshot::capture(*sk);
                    if (!sk->removeConstraint(badCid)) return;
                    sk->solve();
                    const auto afterSnap = TubeCAD::Model::SketchStateSnapshot::capture(*sk);
                    if (m_undoStack) {
                        TubeCAD::Model::SketchStateSnapshot::restore(*sk, beforeSnap);
                        TubeCAD::Model::CadTransaction tx;
                        tx.txId = QStringLiteral("tx_fix_sk_%1_%2").arg(sid).arg(badCid);
                        tx.actor = TubeCAD::Model::CadActorKind::SketchInteractive;
                        tx.intentSummary = tr("Remove Conflicting Constraint #%1").arg(badCid);
                        tx.ops.push_back(TubeCAD::Model::PatchSketchOp{sid, tx.intentSummary, {}, beforeSnap, afterSnap});
                        QPointer<SolidToolController> sc(m_solidController);
                        QPointer<ParametricHistoryController> self(this);
                        m_undoStack->push(new TubeCAD::App::CadTransactionUndoCommand(
                            m_partDocument, std::move(tx), tx.intentSummary, m_flightRecorder, [sc, self]() {
                                if (sc) sc->forceRefreshViews();
                                if (self) self->syncTreeAndTimelineState();
                            }));
                    } else {
                        m_partDocument->markDirty(sid); m_partDocument->recompute();
                        if (m_solidController) m_solidController->forceRefreshViews();
                        syncTreeAndTimelineState();
                    }
                });
                row->addWidget(fixBtn);
            }
        } else {
            auto* editBtn = new QPushButton(tr("Edit / Re-pick…"), &dlg);
            connect(editBtn, &QPushButton::clicked, &dlg, [this, &dlg, fid = d.featureId]() { dlg.accept(); openEditFeatureCard(fid); });
            auto* supBtn = new QPushButton(tr("Suppress"), &dlg);
            connect(supBtn, &QPushButton::clicked, &dlg, [this, &dlg, fid = d.featureId]() { dlg.accept(); toggleSuppressFeature(fid, true); });
            row->addWidget(editBtn); row->addWidget(supBtn);
        }
        lay->addLayout(row);
    }
    dlg.exec();
}

void ParametricHistoryController::showBrowserContextMenu(const QString& browserId, const QPoint& globalPos)
{
    if (!m_partDocument || browserId.isEmpty()) return;
    if (browserId.startsWith(QLatin1String("sketch_")) || browserId.startsWith(QLatin1String("feature_"))) {
        showTimelineContextMenu(browserId, globalPos);
        return;
    }
    if (browserId.startsWith(QLatin1String("body_"))) {
        const int bid = browserId.mid(5).toInt();
        for (const auto& b : m_partDocument->bodyRegistry().activeBodies()) {
            if (b.bodyId == bid && b.sourceFeatureId >= 0) {
                showTimelineContextMenu(QStringLiteral("feature_%1").arg(b.sourceFeatureId), globalPos);
                return;
            }
        }
    }
}

void ParametricHistoryController::showTimelineContextMenu(const QString& nodeId, const QPoint& globalPos)
{
    if (nodeId.startsWith(QLatin1String("sketch_")) && m_partDocument) {
        const int sid = nodeId.mid(7).toInt();
        if (auto* skPtr = m_partDocument->sketch(sid)) {
            QMenu menu;
            menu.addAction(tr("Edit Sketch…"), this, [this, skPtr]() { emit timelineSketchEditRequested(skPtr); });
            menu.addAction(tr("Edit Sketch Plane…"), this, [this, skPtr]() { openEditSketchPlaneDialog(skPtr); });
            if (!skPtr->conflictingConstraintIds().empty() || !skPtr->isValid()) {
                menu.addAction(tr("What's Wrong…"), this, [this, sid]() { showWhatsWrongDialog(sid); });
            }
            menu.addAction(tr("Hide / Show Sketch"), this, [this, sid]() { emit sketchToggleVisibilityRequested(sid); });
            menu.exec(globalPos);
        }
        return;
    }
    if (!nodeId.startsWith(QLatin1String("feature_")) || !m_partDocument) return;
    const int fid = nodeId.mid(8).toInt();
    auto* f = m_partDocument->feature(fid);
    if (!f) return;
    QMenu menu;
    menu.addAction(tr("Edit Feature…"), this, [this, fid]() { openEditFeatureCard(fid); });
    if (auto* sbf = dynamic_cast<TubeCAD::Model::SketchBasedFeature*>(f); sbf && sbf->sketch()) {
        auto* skPtr = sbf->sketch();
        menu.addAction(tr("Edit Sketch Plane… (%1)").arg(skPtr->name()), this, [this, skPtr]() {
            openEditSketchPlaneDialog(skPtr);
        });
    }
    const auto featureWarnText = [](const TubeCAD::Model::IFeature* feat) -> QString {
        if (!feat) return {};
        if (!feat->isValid() || !feat->errorMessage().isEmpty()) {
            return feat->errorMessage().isEmpty() ? QStringLiteral("Feature rebuild failed.") : feat->errorMessage();
        }
        if (const auto* fil = dynamic_cast<const TubeCAD::Model::FilletFeature*>(feat); fil && fil->unresolvedEdgeRefCount() > 0) {
            return QStringLiteral("WARN_MISSING_TOPOREF: %1 edge ref(s) unresolved.").arg(fil->unresolvedEdgeRefCount());
        }
        if (const auto* ch = dynamic_cast<const TubeCAD::Model::ChamferFeature*>(feat); ch && ch->unresolvedEdgeRefCount() > 0) {
            return QStringLiteral("WARN_MISSING_TOPOREF: %1 edge ref(s) unresolved.").arg(ch->unresolvedEdgeRefCount());
        }
        return {};
    };
    if (!featureWarnText(f).isEmpty()) {
        menu.addAction(tr("What's Wrong…"), this, [this, fid]() { showWhatsWrongDialog(fid); });
        if (m_reattachRefHandler) {
            menu.addAction(tr("Re-attach Reference…"), this, [this, fid]() { m_reattachRefHandler(fid); });
        }
    }
    menu.addSeparator();
    menu.addAction(tr("Rollback to Here"), this, [this, fid]() { rollbackToFeature(fid); });
    menu.addAction(tr("Roll to End"), this, &ParametricHistoryController::rollToEnd);
    menu.addSeparator();
    menu.addAction(f->isSuppressed() ? tr("Unsuppress") : tr("Suppress"), this, [this, fid, sup = f->isSuppressed()]() { toggleSuppressFeature(fid, !sup); });
    menu.addAction(tr("Delete…"), this, [this, fid]() { requestDeleteFeatureWithCheck(fid); });
    menu.exec(globalPos);
}

void ParametricHistoryController::syncTreeAndTimelineState()
{
    if (!m_partDocument) return;
    if (m_featureTree) m_featureTree->setRollbackVisualState(m_partDocument);
    if (m_fusionShell && m_fusionShell->timelineBar()) {
        auto* tl = m_fusionShell->timelineBar();
        for (auto* sk : m_partDocument->sketches()) {
            if (!sk) continue;
            const QString snid = QStringLiteral("sketch_%1").arg(sk->id());
            const auto& bad = sk->conflictingConstraintIds();
            if (!bad.empty()) {
                QStringList ids;
                for (int cid : bad) ids << QStringLiteral("#%1").arg(cid);
                tl->setNodeWarning(snid, true, QStringLiteral("ERR_SKETCH_CONFLICT: %1").arg(ids.join(QStringLiteral(", "))));
            } else {
                tl->setNodeWarning(snid, !sk->isValid(), sk->errorMessage());
            }
        }
        const auto& feats = m_partDocument->features();
        std::vector<int> orderedIds;
        orderedIds.reserve(feats.size());
        for (auto* f : feats) {
            if (!f) continue;
            orderedIds.push_back(f->id());
            const QString nid = QStringLiteral("feature_%1").arg(f->id());
            tl->setNodeSuppressed(nid, f->isSuppressed());
            QString warnMsg = f->errorMessage();
            bool hasWarn = !f->isValid() || !warnMsg.isEmpty();
            if (!hasWarn) {
                if (const auto* fil = dynamic_cast<const TubeCAD::Model::FilletFeature*>(f); fil && fil->unresolvedEdgeRefCount() > 0) {
                    hasWarn = true;
                    warnMsg = QStringLiteral("WARN_MISSING_TOPOREF: %1 edge ref(s) missing").arg(fil->unresolvedEdgeRefCount());
                } else if (const auto* ch = dynamic_cast<const TubeCAD::Model::ChamferFeature*>(f); ch && ch->unresolvedEdgeRefCount() > 0) {
                    hasWarn = true;
                    warnMsg = QStringLiteral("WARN_MISSING_TOPOREF: %1 edge ref(s) missing").arg(ch->unresolvedEdgeRefCount());
                }
            }
            tl->setNodeWarning(nid, hasWarn, warnMsg);
        }
        tl->syncFeatureOrder(orderedIds);
        tl->setRollbackPosition(m_partDocument->rollbackIndex(), static_cast<int>(feats.size()));
    }
}
