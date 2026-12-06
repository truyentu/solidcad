// src/app/SketchFastAssistant.cpp
#include "SketchFastAssistant.h"
#include "SketchFastOverlayDetail.h"

#include "FusionShellController.h"
#include "SketchFabController.h"
#include "SketchSessionController.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchProfileOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWave2Ops.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <sketch/SketchToolState.h>

#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QUndoStack>

#include <vtkCallbackCommand.h>
#include <vtkCamera.h>
#include <vtkCommand.h>
#include <vtkNew.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

SketchFastAssistant::SketchFastAssistant(
    TubeCAD::Model::PartDocument* partDocument, FusionShellController* fusionShell,
    VTKViewerWidget* vtkWidget, SketchSessionController* sketchSession,
    SketchFabController* sketchFab, SketchInteractorStyle* sketchStyle,
    QUndoStack* undoStack, QObject* parent)
    : QObject(parent), m_partDocument(partDocument), m_fusionShell(fusionShell)
    , m_vtkWidget(vtkWidget), m_sketchSession(sketchSession)
    , m_sketchFab(sketchFab), m_sketchStyle(sketchStyle), m_undoStack(undoStack)
{
    if (!m_vtkWidget) return;

    m_trailOverlay = new SketchCanvasHudOverlay(m_vtkWidget);
    if (m_sketchFab && m_sketchFab->profileOverlay()) m_sketchFab->profileOverlay()->setOriginVisible(false);
    m_relBadge = new QLabel(m_vtkWidget);
    m_relBadge->setObjectName(QStringLiteral("SolidWorksSketchRelationBadge"));
    m_relBadge->setStyleSheet(QStringLiteral(
        "QLabel#SolidWorksSketchRelationBadge { background:#fef08a; color:#0f172a; border:1.5px solid #ca8a04; border-radius:4px; padding:1px 5px; font-size:10.5px; font-weight:900; }"));
    m_relBadge->hide();

    m_numericBox = new QFrame(m_vtkWidget);
    m_numericBox->setObjectName(QStringLiteral("SketchOnScreenNumericPopup"));
    m_numericBox->setStyleSheet(QStringLiteral(
        "QFrame#SketchOnScreenNumericPopup { background:rgba(15,23,42,244); border:1.5px solid #38bdf8; border-radius:7px; }"
        "QLabel { background:transparent; color:#bae6fd; font-size:10.5px; font-weight:800; border:none; }"));
    auto* row = new QHBoxLayout(m_numericBox);
    row->setContentsMargins(6, 4, 6, 4);
    row->setSpacing(4);
    m_numTitle = new QLabel(QStringLiteral("L:"), m_numericBox);
    m_val1Edit = new QLineEdit(m_numericBox); m_val1Edit->setFixedWidth(56);
    m_val2Edit = new QLineEdit(m_numericBox); m_val2Edit->setFixedWidth(52);
    resetNumericFieldStyles();
    auto* hint = new QLabel(QStringLiteral("↵"), m_numericBox);
    row->addWidget(m_numTitle); row->addWidget(m_val1Edit); row->addWidget(m_val2Edit); row->addWidget(hint);
    m_numericBox->hide();

    connect(m_val1Edit, &QLineEdit::returnPressed, this, &SketchFastAssistant::commitNumericPopupInput);
    connect(m_val2Edit, &QLineEdit::returnPressed, this, &SketchFastAssistant::commitNumericPopupInput);
    connect(m_val1Edit, &QLineEdit::textEdited, this, [this]() { m_val1Edit->setStyleSheet(sketchValidNumericEditQss()); });
    connect(m_val2Edit, &QLineEdit::textEdited, this, [this]() { m_val2Edit->setStyleSheet(sketchValidNumericEditQss()); });
    m_val1Edit->installEventFilter(this);
    m_val2Edit->installEventFilter(this);

    if (m_sketchSession) {
        connect(m_sketchSession, &SketchSessionController::sketchModeEntered, this, [this]() {
            m_knownLineCount = (m_sketchSession->currentSketch()) ? m_sketchSession->currentSketch()->lines().size() : 0;
            refreshCommittedBadges();
        });
        connect(m_sketchSession, &SketchSessionController::sketchModeExited, this, [this]() {
            clearCustomTool();
            if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) {
                cv->hasSketchOrigin = false;
                cv->committedBadges.clear();
                cv->clearTransientOverlays();
                cv->hide();
            }
        });
    }
    if (m_sketchStyle) {
        connect(m_sketchStyle, &SketchInteractorStyle::toolChanged, this, [this](SketchTool t) {
            if (t != SketchTool::None &&
                !(t == SketchTool::Line && m_customTool == CustomTool::Centerline)) {
                if (m_customTool == CustomTool::PowerTrim && m_fusionShell) m_fusionShell->hideFloatingCommandCard();
                if (m_customTool != CustomTool::None) {
                    m_customTool = CustomTool::None;
                    emit customToolChanged();
                }
            }
            m_hasStartPt = false;
            m_hasSecondPt = false;
            m_numericBox->hide();
            if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) {
                cv->clearTransientOverlays();
            }
            refreshCommittedBadges();
        });
        connect(m_sketchStyle, &SketchInteractorStyle::drawingEnded, this, [this]() {
            if (m_customTool == CustomTool::None || m_customTool == CustomTool::Centerline) {
                m_hasStartPt = false;
                m_hasSecondPt = false;
                if (m_numericBox) m_numericBox->hide();
            }
        });
        connect(m_sketchStyle, &SketchInteractorStyle::sketchModified, this, &SketchFastAssistant::onSketchModifiedAutoRel);
    }
    if (m_sketchFab) {
        connect(m_sketchFab, &SketchFabController::sketchGeometryUpdated, this, &SketchFastAssistant::refreshCommittedBadges);
    }
    if (m_fusionShell) {
        connect(m_fusionShell, &FusionShellController::themeDisplayUpdated,
                this, [this](const QString&) { refreshCommittedBadges(); });
        if (m_fusionShell->viewportHud()) {
            connect(m_fusionShell->viewportHud(), &TubeCAD::UI::ViewportHudOverlay::sketchNumericToggled,
                    this, [this](bool on) {
                m_numericAndAutoRelEnabled = on;
                if (!on) { m_relBadge->hide(); m_numericBox->hide(); }
                refreshCommittedBadges();
            });
        }
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged, this,
                    [this, card](const QString& key, const QVariant& val) {
                if (card->commandId() != QLatin1String("sketch.power_trim")) return;
                if (key == QLatin1String("trimMode")) m_powerTrimClickOnly = (val.toInt() == 1);
                else if (key == QLatin1String("keepAsConstruction")) m_keepTrimmedAsConstruction = val.toBool();
            });
            auto dismissPowerTrim = [this, card]() {
                if (card->commandId() != QLatin1String("sketch.power_trim")) return;
                clearCustomTool();
                if (m_fusionShell) m_fusionShell->hideFloatingCommandCard();
                emit statusMessage(tr("Power Trim finished"));
            };
            connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested, this, dismissPowerTrim);
            connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested, this, dismissPowerTrim);
        }
    }

    if (vtkRenderer* ren = m_vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
        vtkNew<vtkCallbackCommand> cb;
        cb->SetClientData(this);
        cb->SetCallback([](vtkObject*, unsigned long, void* clientData, void*) {
            if (auto* self = static_cast<SketchFastAssistant*>(clientData)) self->refreshCommittedBadges();
        });
        m_cameraObserverTag = ren->GetActiveCamera()->AddObserver(vtkCommand::ModifiedEvent, cb);
    }

    m_vtkWidget->installEventFilter(this);
    qApp->installEventFilter(this);
}

SketchFastAssistant::~SketchFastAssistant()
{
    if (m_cameraObserverTag != 0 && m_vtkWidget) {
        if (vtkRenderer* ren = m_vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
            ren->GetActiveCamera()->RemoveObserver(m_cameraObserverTag);
        }
        m_cameraObserverTag = 0;
    }
    qApp->removeEventFilter(this);
}

void SketchFastAssistant::resetNumericFieldStyles()
{
    if (m_val1Edit) m_val1Edit->setStyleSheet(sketchValidNumericEditQss());
    if (m_val2Edit) m_val2Edit->setStyleSheet(sketchValidNumericEditQss());
}

void SketchFastAssistant::activateCenterlineTool()
{
    if (!m_sketchSession || !m_sketchSession->currentSketch()) return;
    if (m_sketchFab && m_sketchFab->hasActiveTool()) m_sketchFab->cancelActiveTool();
    if (m_customTool == CustomTool::PowerTrim && m_fusionShell) m_fusionShell->hideFloatingCommandCard();
    m_customTool = CustomTool::Centerline;
    m_sketchSession->onSketchLineTool();
    m_hasStartPt = false;
    emit customToolChanged();
    emit statusMessage(tr("Centerline: click start & end points (or type Length + Enter) — auto-flagged as Construction"));
}

void SketchFastAssistant::activateCenterRectTool()
{
    if (!m_sketchSession || !m_sketchSession->currentSketch()) return;
    if (m_sketchFab && m_sketchFab->hasActiveTool()) m_sketchFab->cancelActiveTool();
    if (m_customTool == CustomTool::PowerTrim && m_fusionShell) m_fusionShell->hideFloatingCommandCard();
    if (m_sketchStyle) m_sketchStyle->SetTool(SketchTool::None);
    m_customTool = CustomTool::CenterRect;
    m_hasStartPt = false;
    m_hasSecondPt = false;
    emit customToolChanged();
    emit statusMessage(tr("Center Rectangle: click center point, move to corner (or type Width [Tab] Height [Enter])"));
}

void SketchFastAssistant::activateThreePtRectTool()
{
    if (!m_sketchSession || !m_sketchSession->currentSketch()) return;
    if (m_sketchFab && m_sketchFab->hasActiveTool()) m_sketchFab->cancelActiveTool();
    if (m_customTool == CustomTool::PowerTrim && m_fusionShell) m_fusionShell->hideFloatingCommandCard();
    if (m_sketchStyle) m_sketchStyle->SetTool(SketchTool::None);
    m_customTool = CustomTool::ThreePtRect;
    m_hasStartPt = false;
    m_hasSecondPt = false;
    emit customToolChanged();
    emit statusMessage(tr("3-Point Skewed Rectangle: click P1 -> P2 (edge angle), then P3 (perpendicular width)"));
}

void SketchFastAssistant::activatePowerTrimTool()
{
    if (!m_sketchSession || !m_sketchSession->currentSketch()) return;
    if (m_sketchFab && m_sketchFab->hasActiveTool()) m_sketchFab->cancelActiveTool();
    if (m_sketchStyle) m_sketchStyle->SetTool(SketchTool::None);
    m_customTool = CustomTool::PowerTrim;
    m_hasStartPt = false;
    m_hasSecondPt = false;
    bindPowerTrimCard();
    emit customToolChanged();
    emit statusMessage(tr("Power Trim: hold LMB and drag across segments to trim (hold Shift + click/drag to Extend)"));
}

void SketchFastAssistant::clearCustomTool()
{
    const bool hadCustom = (m_customTool != CustomTool::None);
    const bool wasPowerTrim = (m_customTool == CustomTool::PowerTrim);
    m_customTool = CustomTool::None;
    m_hasStartPt = false;
    m_hasSecondPt = false;
    m_powerTrimDragging = false;
    if (m_relBadge) m_relBadge->hide();
    if (m_numericBox) m_numericBox->hide();
    if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) {
        cv->clearTransientOverlays();
    }
    if (wasPowerTrim && m_fusionShell && m_fusionShell->floatingCommandCard() &&
        m_fusionShell->floatingCommandCard()->commandId() == QLatin1String("sketch.power_trim")) {
        m_fusionShell->hideFloatingCommandCard();
    }
    refreshCommittedBadges();
    if (hadCustom) emit customToolChanged();
}

bool SketchFastAssistant::cursorToSketch2D(const QPoint& qtPos, Eigen::Vector2d& outPt) const
{
    auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!sk || !ren || m_vtkWidget->height() <= 0) return false;

    const double dpr = m_vtkWidget->devicePixelRatioF();
    const double vx = qtPos.x() * dpr;
    const double vy = (m_vtkWidget->height() - qtPos.y()) * dpr;

    ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld();
    double nw[4]; ren->GetWorldPoint(nw);
    ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld();
    double fw[4]; ren->GetWorldPoint(fw);
    if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return false;

    const TubeCAD::Geometry::Point3 p0(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
    const TubeCAD::Geometry::Vector3 dir = (TubeCAD::Geometry::Point3(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]) - p0).normalized();
    const auto& pl = sk->plane();
    const double denom = dir.dot(pl.normal());
    if (std::abs(denom) < 1e-7) return false;
    const double t = (pl.origin() - p0).dot(pl.normal()) / denom;
    const auto [u, v] = pl.toLocal2D(p0 + dir * t);
    outPt = {u, v};
    return true;
}

bool SketchFastAssistant::eventFilter(QObject* watched, QEvent* event)
{
    auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
    if (!sk || !m_vtkWidget) return QObject::eventFilter(watched, event);

    // Tab / Esc handling inside On-Screen Numeric Input fields
    if ((watched == m_val1Edit || watched == m_val2Edit) && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab) {
            QLineEdit* next = (watched == m_val1Edit && m_val2Edit && m_val2Edit->isVisible()) ? m_val2Edit.data() : m_val1Edit.data();
            if (next) { next->setFocus(); next->selectAll(); }
            return true;
        }
        if (ke->key() == Qt::Key_Escape) {
            resetNumericFieldStyles();
            m_numericBox->hide();
            m_vtkWidget->setFocus();
            return true;
        }
    }

    // Global Escape handling for Custom Sketch Tools (CenterRect, ThreePtRect, PowerTrim, Centerline)
    if (m_customTool != CustomTool::None &&
        (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
            if (m_hasStartPt || m_powerTrimDragging) {
                m_hasStartPt = false;
                m_hasSecondPt = false;
                m_powerTrimDragging = false;
                m_numericBox->hide();
                if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) cv->clearTransientOverlays();
                refreshCommittedBadges();
                emit statusMessage(tr("Operation cancelled"));
            } else {
                clearCustomTool();
                if (m_sketchStyle) m_sketchStyle->SetTool(SketchTool::None);
                emit statusMessage(tr("Tool deselected. Click Finish Sketch to exit."));
            }
            return true;
        }
    }

    if (watched == m_vtkWidget) {
        if (event->type() == QEvent::Resize) refreshCommittedBadges();
        if (event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            m_lastMouseQt = me->position().toPoint();
            m_lastShiftHeld = (me->modifiers() & Qt::ShiftModifier);
            cursorToSketch2D(m_lastMouseQt, m_curPt);
            if (m_customTool == CustomTool::PowerTrim && m_powerTrimDragging && !m_powerTrimClickOnly) {
                m_trimScreenTrail.push_back(m_lastMouseQt);
                m_trimSketchTrail.push_back(m_curPt);
                auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data());
                cv->hasCenterRect = false;
                cv->threePtCorners.clear();
                cv->trail = m_trimScreenTrail;
                cv->trailIsExtend = m_lastShiftHeld;
                cv->setGeometry(m_vtkWidget->rect()); cv->show(); cv->raise(); cv->update();
                return true;
            }
            if (m_customTool == CustomTool::CenterRect && m_hasStartPt && m_trailOverlay) {
                auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data());
                cv->trail.clear(); cv->hasCenterRect = true; cv->rectCorner = m_lastMouseQt;
                cv->setGeometry(m_vtkWidget->rect()); cv->show(); cv->raise(); cv->update();
            } else if (m_customTool == CustomTool::ThreePtRect && m_hasStartPt) {
                updateThreePtRectOverlay();
            }
            updateHoverFeedback(m_lastMouseQt, m_lastShiftHeld);
        } else if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_lastMouseQt = me->position().toPoint();
                cursorToSketch2D(m_lastMouseQt, m_curPt);
                if (m_customTool == CustomTool::PowerTrim) {
                    m_powerTrimDragging = true;
                    m_trimScreenTrail = {m_lastMouseQt};
                    m_trimSketchTrail = {m_curPt};
                    return true;
                }
                const auto extCenters = collectExternalConcentricCenters2D();
                const auto snapInf = TubeCAD::Model::SketchFastOps::inferWhileDrawingLine(
                    *sk, m_hasStartPt ? m_startPt : m_curPt, m_curPt, 2.5, (me->modifiers() & Qt::ShiftModifier), extCenters);
                const Eigen::Vector2d effPt = (snapInf.kind != TubeCAD::Model::InferredRelationKind::None)
                    ? snapInf.snappedPoint2D : m_curPt;

                if (m_customTool == CustomTool::CenterRect) {
                    if (!m_hasStartPt) {
                        m_startPt = effPt; m_hasStartPt = true;
                        QPoint sp = m_lastMouseQt;
                        sketch2DToScreen(m_startPt, sp);
                        if (m_trailOverlay) static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())->rectCenter = sp;
                        updateHoverFeedback(m_lastMouseQt, false);
                    } else {
                        if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) cv->clearTransientOverlays();
                        const double w = std::max(1.0, 2.0 * std::abs(m_curPt.x() - m_startPt.x()));
                        const double h = std::max(1.0, 2.0 * std::abs(m_curPt.y() - m_startPt.y()));
                        auto state = m_sketchFab ? m_sketchFab->sketchToolState() : nullptr;
                        auto before = TubeCAD::App::captureSketchSnapshot(*sk);
                        TubeCAD::Model::SketchFastOps::addCenterRectWithDiagonals(*sk, m_startPt, w, h, false);
                        auto after = TubeCAD::App::captureSketchSnapshot(*sk);
                        if (m_undoStack && state) m_undoStack->push(new TubeCAD::App::SketchEntitiesUndoCommand(state, sk->id(), std::move(before), std::move(after), tr("Center Rectangle"), true));
                        m_hasStartPt = false; m_numericBox->hide();
                        m_knownLineCount = sk->lines().size();
                        if (m_sketchFab) m_sketchFab->refreshSketchOverlay(true);
                    }
                    return true;
                }
                if (m_customTool == CustomTool::ThreePtRect) {
                    if (!m_hasStartPt) {
                        m_startPt = effPt; m_hasStartPt = true; m_hasSecondPt = false;
                        emit statusMessage(tr("3-Point Rectangle: click P2 to set base edge length & angle"));
                    } else if (!m_hasSecondPt) {
                        m_secondPt = effPt; m_hasSecondPt = true;
                        emit statusMessage(tr("3-Point Rectangle: click P3 to set perpendicular width"));
                    } else {
                        if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) cv->clearTransientOverlays();
                        auto state = m_sketchFab ? m_sketchFab->sketchToolState() : nullptr;
                        auto before = TubeCAD::App::captureSketchSnapshot(*sk);
                        const auto r = TubeCAD::Model::SketchWave2Ops::addThreePointRectangle(*sk, m_startPt, m_secondPt, effPt, true);
                        if (r.success) {
                            auto after = TubeCAD::App::captureSketchSnapshot(*sk);
                            if (m_undoStack && state) m_undoStack->push(new TubeCAD::App::SketchEntitiesUndoCommand(state, sk->id(), std::move(before), std::move(after), tr("3-Point Rectangle"), true));
                            m_knownLineCount = sk->lines().size();
                            if (m_sketchFab) m_sketchFab->refreshSketchOverlay(true);
                        }
                        m_hasStartPt = false; m_hasSecondPt = false;
                    }
                    return true;
                }
                m_startPt = effPt; m_hasStartPt = true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease && m_customTool == CustomTool::PowerTrim && m_powerTrimDragging) {
            auto* me = static_cast<QMouseEvent*>(event);
            m_powerTrimDragging = false;
            if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) cv->clearTransientOverlays();
            auto state = m_sketchFab ? m_sketchFab->sketchToolState() : nullptr;
            auto before = TubeCAD::App::captureSketchSnapshot(*sk);
            if (me->modifiers() & Qt::ShiftModifier) {
                int extended = 0;
                const Eigen::Vector2d refPt = m_trimSketchTrail.back();
                TubeCAD::Model::SketchLine* bestLn = nullptr;
                double bestD = 4.0;
                for (auto* ln : sk->lines()) {
                    if (!ln || ln->isConstruction() || !ln->startPoint() || !ln->endPoint()) continue;
                    const Eigen::Vector2d p1(ln->startPoint()->x(), ln->startPoint()->y());
                    const Eigen::Vector2d p2(ln->endPoint()->x(), ln->endPoint()->y());
                    const double d = std::min((refPt - p1).norm(), (refPt - p2).norm());
                    if (d < bestD) { bestD = d; bestLn = ln; }
                }
                if (bestLn) {
                    const Eigen::Vector2d sp(bestLn->startPoint()->x(), bestLn->startPoint()->y());
                    const Eigen::Vector2d ep(bestLn->endPoint()->x(), bestLn->endPoint()->y());
                    if (TubeCAD::Model::SketchFabOps::extendLineToNearestBoundary(*sk, bestLn->id(), (refPt - ep).norm() <= (refPt - sp).norm()).success) {
                        ++extended;
                    }
                }
                if (extended > 0) {
                    auto after = TubeCAD::App::captureSketchSnapshot(*sk);
                    if (m_undoStack && state) m_undoStack->push(new TubeCAD::App::SketchEntitiesUndoCommand(state, sk->id(), std::move(before), std::move(after), tr("Power Extend"), true));
                    m_knownLineCount = sk->lines().size();
                    if (m_sketchFab) m_sketchFab->refreshSketchOverlay(true);
                    emit statusMessage(tr("Power Extend: extended segment to boundary"));
                }
            } else if (!m_trimSketchTrail.empty()) {
                const auto res = TubeCAD::Model::SketchFastOps::powerTrimStroke(
                    *sk, m_trimSketchTrail, m_keepTrimmedAsConstruction);
                if (res.success && !res.removedEntityIds.empty()) {
                    auto after = TubeCAD::App::captureSketchSnapshot(*sk);
                    if (m_undoStack && state) m_undoStack->push(new TubeCAD::App::SketchEntitiesUndoCommand(state, sk->id(), std::move(before), std::move(after), tr("Power Trim (%1)").arg(res.removedEntityIds.size()), true));
                    m_knownLineCount = sk->lines().size();
                    if (m_sketchFab) m_sketchFab->refreshSketchOverlay(true);
                    emit statusMessage(tr("Power Trim: trimmed %1 segment(s)%2")
                        .arg(res.removedEntityIds.size())
                        .arg(m_keepTrimmedAsConstruction ? tr(" (kept as construction)") : QString()));
                }
            }
            refreshCommittedBadges();
            return true;
        }
    }

    if ((event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) &&
        m_numericAndAutoRelEnabled &&
        QApplication::focusWidget() != m_val1Edit && QApplication::focusWidget() != m_val2Edit &&
        qobject_cast<QLineEdit*>(QApplication::focusWidget()) == nullptr) {
        auto* ke = static_cast<QKeyEvent*>(event);
        const QString txt = ke->text();
        if (ke->modifiers() == Qt::NoModifier && !txt.isEmpty() &&
            (txt[0].isDigit() || txt[0] == QLatin1Char('.') || (m_hasStartPt && txt[0] == QLatin1Char('-')))) {
            if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
            if (!m_numericBox->isVisible()) updateHoverFeedback(m_lastMouseQt, false);
            if (m_numericBox->isVisible()) {
                resetNumericFieldStyles();
                m_val1Edit->setText(txt);
                m_val1Edit->setFocus();
                m_val1Edit->setCursorPosition(txt.size());
                return true;
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

void SketchFastAssistant::updateHoverFeedback(const QPoint& qtPos, bool shiftHeld)
{
    auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
    if (!sk || !m_numericAndAutoRelEnabled) return;

    const SketchTool st = m_sketchStyle ? m_sketchStyle->GetTool() : SketchTool::None;
    const bool isLine = (st == SketchTool::Line || m_customTool == CustomTool::Centerline);
    const bool isCircle = (st == SketchTool::Circle);
    const bool isRect = (st == SketchTool::Rectangle || m_customTool == CustomTool::CenterRect || m_customTool == CustomTool::ThreePtRect);

    const Eigen::Vector2d sPt = m_hasStartPt ? m_startPt : m_curPt;
    const auto inf = TubeCAD::Model::SketchFastOps::inferWhileDrawingLine(
        *sk, sPt, m_curPt, 2.5, shiftHeld, collectExternalConcentricCenters2D());

    if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) {
        QPoint ws, we;
        cv->hasWakeLine = inf.hasWakeLine && (isLine || isRect) &&
                          sketch2DToScreen(inf.wakeStart2D, ws) && sketch2DToScreen(inf.wakeEnd2D, we);
        if (cv->hasWakeLine) { cv->wakeStart = ws; cv->wakeEnd = we; cv->setGeometry(m_vtkWidget->rect()); cv->show(); }
        cv->update();
    }

    if (inf.kind != TubeCAD::Model::InferredRelationKind::None && (isLine || isCircle || isRect)) {
        m_relBadge->setText(inf.badgeLabel);
        m_relBadge->adjustSize();
        m_relBadge->move(qtPos.x() + 16, std::max(8, qtPos.y() - 26));
        m_relBadge->show(); m_relBadge->raise();
    } else {
        m_relBadge->hide();
    }

    if ((isLine || isCircle || st == SketchTool::Rectangle || m_customTool == CustomTool::CenterRect) && m_hasStartPt) {
        if (QApplication::focusWidget() != m_val1Edit && QApplication::focusWidget() != m_val2Edit) {
            resetNumericFieldStyles();
            const double dx = m_curPt.x() - m_startPt.x(), dy = m_curPt.y() - m_startPt.y();
            if (isLine) {
                m_numTitle->setText(QStringLiteral("L / ∠:"));
                m_val1Edit->setText(QString::number(std::hypot(dx, dy), 'f', 1));
                m_val2Edit->setText(QString::number(std::atan2(dy, dx) * 180.0 / 3.14159265, 'f', 0));
                m_val2Edit->show();
            } else if (isCircle) {
                m_numTitle->setText(QStringLiteral("Ø:"));
                m_val1Edit->setText(QString::number(2.0 * std::hypot(dx, dy), 'f', 1));
                m_val2Edit->hide();
            } else {
                m_numTitle->setText(QStringLiteral("W × H:"));
                const double scale = (m_customTool == CustomTool::CenterRect) ? 2.0 : 1.0;
                m_val1Edit->setText(QString::number(std::max(1.0, scale * std::abs(dx)), 'f', 1));
                m_val2Edit->setText(QString::number(std::max(1.0, scale * std::abs(dy)), 'f', 1));
                m_val2Edit->show();
            }
        }
        m_numericBox->adjustSize();
        m_numericBox->move(std::clamp(qtPos.x() + 18, 8, std::max(8, m_vtkWidget->width() - m_numericBox->width() - 8)),
                           std::clamp(qtPos.y() + 14, 8, std::max(8, m_vtkWidget->height() - m_numericBox->height() - 8)));
        m_numericBox->show(); m_numericBox->raise();
    }
}
