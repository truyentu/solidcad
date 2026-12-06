// src/app/SketchSmartDimensionDriver.cpp
// Non-blocking multi-entity Smart Dimension FSM, screen-space preview overlay & inline expression editing.
#include "SketchSmartDimensionDriver.h"

#include "SketchConstraintController.h"
#include "SketchInlineDimModifyPill.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"

#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QWidget>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

class SketchSmartDimensionDriver::PreviewOverlayWidget final : public QWidget
{
public:
    explicit PreviewOverlayWidget(QWidget* parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        if (parent) setGeometry(parent->rect());
        hide();
    }

    bool darkTheme = false;
    bool locked = false;
    bool hasLines = false;
    bool isAngle = false;
    QPointF a1, a2, d1, d2, txtPos;
    std::vector<QPointF> arcPts;
    QString label;
    QString badgeTag;

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (!hasLines || label.isEmpty()) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QColor lineCol = darkTheme ? QColor(56, 189, 248, 225) : QColor(29, 78, 216, 225);
        const QColor extCol  = darkTheme ? QColor(148, 163, 184, 180) : QColor(100, 116, 139, 180);

        if (isAngle && arcPts.size() >= 2) {
            p.setPen(QPen(extCol, 1.1, Qt::DashLine));
            p.drawLine(a1, arcPts.front());
            p.drawLine(a1, arcPts.back());
            QPainterPath path(arcPts.front());
            for (size_t i = 1; i < arcPts.size(); ++i) path.lineTo(arcPts[i]);
            p.setPen(QPen(lineCol, 1.8));
            p.drawPath(path);
        } else {
            p.setPen(QPen(extCol, 1.1, Qt::DashLine));
            p.drawLine(a1, d1);
            p.drawLine(a2, d2);
            p.setPen(QPen(lineCol, 1.8));
            p.drawLine(d1, d2);
        }

        // Floating pill label at cursor
        QFont f = font();
        f.setPointSize(10);
        f.setBold(true);
        p.setFont(f);
        const QString fullText = badgeTag.isEmpty() ? label : (label + QStringLiteral("  ") + badgeTag);
        const QFontMetrics fm(f);
        const QRect textRc = fm.boundingRect(fullText).adjusted(-8, -4, 8, 4);
        QRect pillRc(static_cast<int>(txtPos.x()) - textRc.width() / 2,
                     static_cast<int>(txtPos.y()) - textRc.height() - 10,
                     textRc.width(), textRc.height());
        pillRc.moveLeft(std::clamp(pillRc.left(), 6, std::max(6, width() - pillRc.width() - 6)));
        pillRc.moveTop(std::clamp(pillRc.top(), 6, std::max(6, height() - pillRc.height() - 6)));

        p.setPen(QPen(lineCol, 1.2));
        p.setBrush(darkTheme ? QColor(15, 23, 42, 230) : QColor(255, 255, 255, 238));
        p.drawRoundedRect(pillRc, 6, 6);
        p.setPen(darkTheme ? QColor(241, 245, 249) : QColor(15, 23, 42));
        p.drawText(pillRc, Qt::AlignCenter, fullText);
    }
};

SketchSmartDimensionDriver::SketchSmartDimensionDriver(QWidget* viewportHost,
                                                       SketchInteractorStyle* style,
                                                       SketchVisualizer* visualizer,
                                                       ActiveSketchProvider sketchProvider,
                                                       SketchConstraintController* constraintCtrl,
                                                       QObject* parent)
    : QObject(parent)
    , m_viewportHost(viewportHost)
    , m_style(style)
    , m_visualizer(visualizer)
    , m_constraintCtrl(constraintCtrl)
    , m_sketchProvider(std::move(sketchProvider))
{
    if (m_viewportHost) {
        m_viewportHost->installEventFilter(this);
        m_previewOverlay = new PreviewOverlayWidget(m_viewportHost);
        m_inlinePill = new SketchInlineDimModifyPill(m_viewportHost);
        connect(m_inlinePill, &SketchInlineDimModifyPill::valueConfirmed,
                this, &SketchSmartDimensionDriver::onInlineValueConfirmed);
        connect(m_inlinePill, &SketchInlineDimModifyPill::cancelled,
                this, &SketchSmartDimensionDriver::onInlineCancelled);
        connect(m_inlinePill, &SketchInlineDimModifyPill::overDefinedActionChosen,
                this, [this](SketchInlineDimModifyPill::OverDefinedAction a) {
                    onOverDefinedAction(static_cast<int>(a));
                });
    }

    if (m_style) {
        m_style->setSmartDimensionDriverHooks(
            [this](int sx, int sy, double ux, double uy, bool shift) { return handleLeftClick(sx, sy, ux, uy, shift); },
            [this](int sx, int sy, double ux, double uy, bool shift) { handleMouseMove(sx, sy, ux, uy, shift); },
            [this]() { return handleRightClick(); },
            [this]() { return cancelCurrentStep(); },
            [this]() { return hasPendingOperation(); },
            [this](int dimId, int sx, int sy) { return handleDoubleClickDimension(dimId, sx, sy); });
    }
}

SketchSmartDimensionDriver::~SketchSmartDimensionDriver() = default;

void SketchSmartDimensionDriver::applyTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_previewOverlay) m_previewOverlay->darkTheme = dark;
    if (m_inlinePill) m_inlinePill->applyTheme(dark);
}

QPoint SketchSmartDimensionDriver::vtkToQtPoint(int vtkX, int vtkY) const
{
    if (!m_viewportHost) return QPoint(vtkX, vtkY);
    const double dpr = std::max(1.0, m_viewportHost->devicePixelRatioF());
    const int qx = static_cast<int>(std::lround(vtkX / dpr));
    const int qy = m_viewportHost->height() - static_cast<int>(std::lround(vtkY / dpr));
    return QPoint(qx, qy);
}

bool SketchSmartDimensionDriver::sketch2DToQt(double u, double v, QPointF& outQt) const
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    vtkRenderer* ren = m_style ? m_style->GetDefaultRenderer() : nullptr;
    if (!sk || !ren || !m_viewportHost) return false;
    const auto wp = sk->plane().toWorld3D(u, v) + sk->plane().normal() * 0.05;
    ren->SetWorldPoint(wp.x(), wp.y(), wp.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    const double dpr = std::max(1.0, m_viewportHost->devicePixelRatioF());
    outQt = QPointF(dp[0] / dpr, m_viewportHost->height() - dp[1] / dpr);
    return std::isfinite(outQt.x()) && std::isfinite(outQt.y());
}

bool SketchSmartDimensionDriver::handleLeftClick(int screenX, int screenY, double sketchX, double sketchY, bool shiftHeld)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk || !m_visualizer) return false;
    const QPoint qtPos = vtkToQtPoint(screenX, screenY);
    m_lastQtPos = qtPos;

    if (m_state == State::InlineModifyOpen || m_state == State::ConflictChoice) {
        if (m_inlinePill) m_inlinePill->dismiss();
        resetToIdle(true);
    }

    // Check existing dimension click when Idle
    if (m_state == State::Idle) {
        const int dimHit = m_visualizer->findDimensionAtScreenPos(screenX, screenY);
        if (dimHit >= 0) {
            m_visualizer->setDimensionSelected(dimHit, true);
            return true;
        }
    }

    // Prioritize points before curves so endpoint-to-endpoint / point-line picking works effortlessly
    int hitId = m_visualizer->findPointAtScreenPos(screenX, screenY, m_style ? m_style->GetPointSnapTolerance() : 14.0);
    if (hitId < 0) {
        hitId = m_visualizer->findEntityAtScreenPos(screenX, screenY, m_style ? m_style->GetPointSnapTolerance() : 14.0);
    }

    if (m_state == State::Idle) {
        if (hitId < 0) {
            m_visualizer->clearHighlight();
            m_visualizer->setDimensionSelected(-1, false);
            return true;
        }
        return pickEntityForTest(hitId, sketchX, sketchY, shiftHeld);
    }

    if (m_state == State::Picked1_Previewing) {
        if (hitId >= 0 && hitId != m_entity1Id) {
            return pickEntityForTest(hitId, sketchX, sketchY, shiftHeld);
        }
        // Empty-canvas click places 1-entity dimension & opens inline modify pill!
        return placeAtCursorForTest(sketchX, sketchY, qtPos);
    }

    if (m_state == State::Picked2_Previewing) {
        return placeAtCursorForTest(sketchX, sketchY, qtPos);
    }

    return false;
}

bool SketchSmartDimensionDriver::pickEntityForTest(int entityId, double clickX, double clickY, bool shiftHeld)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk || !sk->entity(entityId)) return false;

    if (m_state == State::Idle) {
        m_entity1Id = entityId;
        m_entity2Id = -1;
        m_entity1ClickX = clickX;
        m_entity1ClickY = clickY;
        m_entity1ShiftHeld = shiftHeld;
        m_anchorMode1 = 0;
        m_anchorMode2 = 0;
        m_lockedOrientation = TubeCAD::Model::SmartDimOrientation::Auto;
        m_state = State::Picked1_Previewing;
        if (m_visualizer) {
            m_visualizer->setHoverEntity(-1);
            m_visualizer->highlightEntity(entityId);
        }
        refreshPreviewAt(clickX, clickY, m_lastQtPos);
        emit statusMessage(QStringLiteral("Smart Dimension: Click 2nd entity or click empty space to place (RMB locks orientation)"));
        return true;
    }

    if (m_state == State::Picked1_Previewing && entityId != m_entity1Id) {
        m_entity2Id = entityId;
        m_anchorMode1 = TubeCAD::Model::SketchSmartDimensionOps::detectRimAnchorMode(
            *sk, m_entity1Id, m_entity1ClickX, m_entity1ClickY, m_entity2Id, m_entity1ShiftHeld);
        m_anchorMode2 = TubeCAD::Model::SketchSmartDimensionOps::detectRimAnchorMode(
            *sk, m_entity2Id, clickX, clickY, m_entity1Id, shiftHeld);
        m_lockedOrientation = TubeCAD::Model::SmartDimOrientation::Auto;
        m_state = State::Picked2_Previewing;
        if (m_visualizer) {
            m_visualizer->setHoverEntity(-1);
            m_visualizer->addToSelection(entityId);
        }
        refreshPreviewAt(clickX, clickY, m_lastQtPos);
        emit statusMessage(QStringLiteral("Smart Dimension: Move cursor to choose quadrant/type, then click to place"));
        return true;
    }

    return false;
}

void SketchSmartDimensionDriver::handleMouseMove(int screenX, int screenY, double sketchX, double sketchY, bool)
{
    if (m_state != State::Picked1_Previewing && m_state != State::Picked2_Previewing) return;
    updateCursorForTest(sketchX, sketchY, vtkToQtPoint(screenX, screenY));
}

void SketchSmartDimensionDriver::updateCursorForTest(double sketchX, double sketchY, const QPoint& qtPos)
{
    m_lastQtPos = qtPos;
    refreshPreviewAt(sketchX, sketchY, qtPos);
}

void SketchSmartDimensionDriver::refreshPreviewAt(double sketchX, double sketchY, const QPoint& qtPos)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) return;

    m_preview = TubeCAD::Model::SketchSmartDimensionOps::classifyPreview(
        *sk, m_entity1Id, m_entity2Id, sketchX, sketchY, m_lockedOrientation, m_anchorMode1, m_anchorMode2);

    if (!m_previewOverlay) return;
    if (!m_preview.valid) {
        m_previewOverlay->hasLines = false;
        m_previewOverlay->hide();
        return;
    }

    m_previewOverlay->locked = isOrientationLocked();
    m_previewOverlay->label = m_preview.labelText;
    if (isOrientationLocked()) m_previewOverlay->badgeTag = QStringLiteral("[LOCK]");
    else if (m_preview.isDiametralCrossed) m_previewOverlay->badgeTag = QStringLiteral("[\u00D8 2\u00D7]");
    else if (m_anchorMode1 > 0 || m_anchorMode2 > 0) m_previewOverlay->badgeTag = QStringLiteral("[RIM]");
    else m_previewOverlay->badgeTag.clear();

    m_previewOverlay->txtPos = qtPos;
    m_previewOverlay->isAngle = (m_preview.type == TubeCAD::Model::DimensionType::Angle);
    m_previewOverlay->arcPts.clear();

    bool ok = false;
    if (m_previewOverlay->isAngle && m_preview.arcRadius > 1e-4) {
        ok = sketch2DToQt(m_preview.vertexX, m_preview.vertexY, m_previewOverlay->a1);
        constexpr int kSegs = 20;
        for (int i = 0; i <= kSegs && ok; ++i) {
            const double a = m_preview.arcStartRad + m_preview.arcSweepRad * (static_cast<double>(i) / kSegs);
            QPointF pt;
            if (sketch2DToQt(m_preview.vertexX + m_preview.arcRadius * std::cos(a),
                             m_preview.vertexY + m_preview.arcRadius * std::sin(a), pt)) {
                m_previewOverlay->arcPts.push_back(pt);
            }
        }
    } else {
        ok = sketch2DToQt(m_preview.anchor1X, m_preview.anchor1Y, m_previewOverlay->a1) &&
             sketch2DToQt(m_preview.anchor2X, m_preview.anchor2Y, m_previewOverlay->a2) &&
             sketch2DToQt(m_preview.dimLine1X, m_preview.dimLine1Y, m_previewOverlay->d1) &&
             sketch2DToQt(m_preview.dimLine2X, m_preview.dimLine2Y, m_previewOverlay->d2);
    }

    m_previewOverlay->hasLines = ok;
    if (ok) {
        if (m_viewportHost) m_previewOverlay->setGeometry(m_viewportHost->rect());
        m_previewOverlay->show();
        m_previewOverlay->raise();
        m_previewOverlay->update();
    } else {
        m_previewOverlay->hide();
    }
}

bool SketchSmartDimensionDriver::handleRightClick()
{
    if (m_state != State::Picked1_Previewing && m_state != State::Picked2_Previewing) return false;
    if (!m_preview.valid) return false;

    if (m_lockedOrientation != TubeCAD::Model::SmartDimOrientation::Auto) {
        m_lockedOrientation = TubeCAD::Model::SmartDimOrientation::Auto;
        emit statusMessage(QStringLiteral("Smart Dimension: Orientation unlocked (Auto)"));
    } else {
        if (m_preview.type == TubeCAD::Model::DimensionType::HorizontalDistance)
            m_lockedOrientation = TubeCAD::Model::SmartDimOrientation::Horizontal;
        else if (m_preview.type == TubeCAD::Model::DimensionType::VerticalDistance)
            m_lockedOrientation = TubeCAD::Model::SmartDimOrientation::Vertical;
        else
            m_lockedOrientation = TubeCAD::Model::SmartDimOrientation::Aligned;
        emit statusMessage(QStringLiteral("Smart Dimension: Orientation locked (RMB again to unlock)"));
    }
    refreshPreviewAt(m_preview.textX, m_preview.textY, m_lastQtPos);
    return true;
}

bool SketchSmartDimensionDriver::placeAtCursorForTest(double sketchX, double sketchY, const QPoint& qtPos)
{
    refreshPreviewAt(sketchX, sketchY, qtPos);
    if (!m_preview.valid) return false;
    m_editingDimId = -1;
    openInlinePillForPlacement(qtPos);
    return true;
}

void SketchSmartDimensionDriver::openInlinePillForPlacement(const QPoint& qtPos)
{
    m_state = State::InlineModifyOpen;
    if (m_inlinePill) {
        m_inlinePill->openForDimension(m_preview.type, m_preview.measuredValue, QString(), qtPos, false);
    }
}

bool SketchSmartDimensionDriver::handleDoubleClickDimension(int dimId, int screenX, int screenY)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    const auto* dim = (sk && dimId > 0) ? sk->dimension(dimId) : nullptr;
    if (!dim || !m_inlinePill) return false;

    m_editingDimId = dimId;
    m_beforeEditValue = dim->value;
    m_state = State::InlineModifyOpen;
    m_inlinePill->openForDimension(dim->type, dim->value, dim->expression, vtkToQtPoint(screenX, screenY), true);
    return true;
}

bool SketchSmartDimensionDriver::submitInlineExpressionForTest(const QString& expr)
{
    return m_inlinePill && m_inlinePill->submitExpression(expr);
}

void SketchSmartDimensionDriver::onInlineValueConfirmed(double evaluatedValue, const QString& rawExpr)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) { resetToIdle(); return; }

    if (m_editingDimId > 0) {
        const int editId = m_editingDimId;
        if (auto* d = sk->dimension(editId)) d->expression = rawExpr;
        bool solved = false;
        if (m_constraintCtrl) {
            m_constraintCtrl->editDimensionValueUndoable(editId, evaluatedValue);
            solved = sk->conflictingConstraintIds().empty();
        } else {
            solved = sk->updateDimensionValue(editId, evaluatedValue);
        }
        if (m_visualizer) { m_visualizer->updateAll(); m_visualizer->updateDimensions(); }
        if (!solved && !sk->conflictingConstraintIds().empty()) {
            m_lastCommittedDimId = editId;
            m_state = State::ConflictChoice;
            if (m_inlinePill) m_inlinePill->showOverDefinedChoice(QStringLiteral("Edited dimension caused conflict!"));
            return;
        }
        emit dimensionCommitted(editId);
        resetToIdle();
        return;
    }

    TubeCAD::Model::DimensionInfo spec;
    spec.type = m_preview.type;
    spec.entity1Id = m_preview.entity1Id;
    spec.entity2Id = m_preview.entity2Id;
    spec.value = evaluatedValue;
    spec.displayX = m_preview.textX;
    spec.displayY = m_preview.textY;
    spec.offsetDistance = 0.0;
    spec.constraintSign = m_preview.constraintSign;
    spec.angleSupplementary = m_preview.angleSupplementary;
    spec.anchorMode1 = m_preview.anchorMode1;
    spec.anchorMode2 = m_preview.anchorMode2;
    spec.expression = rawExpr;

    int newDimId = -1;
    if (m_constraintCtrl) {
        newDimId = m_constraintCtrl->addConfiguredDimensionUndoable(spec, QStringLiteral("Smart Dimension"));
    } else {
        newDimId = sk->addConfiguredDimension(spec);
        if (newDimId > 0) sk->solve();
    }

    if (m_visualizer) { m_visualizer->updateAll(); m_visualizer->updateDimensions(); }
    if (newDimId <= 0) {
        emit statusMessage(QStringLiteral("Smart Dimension: Could not create dimension for selected entities."));
        resetToIdle();
        return;
    }

    if (!sk->conflictingConstraintIds().empty()) {
        m_lastCommittedDimId = newDimId;
        m_state = State::ConflictChoice;
        if (m_inlinePill) {
            m_inlinePill->showOverDefinedChoice(
                QStringLiteral("Over-defined sketch! Make #%1 Driven (Reference) or Undo?").arg(newDimId));
        }
        return;
    }

    emit dimensionCommitted(newDimId);
    if (m_style) emit m_style->sketchModified();
    resetToIdle();
}

void SketchSmartDimensionDriver::onInlineCancelled()
{
    resetToIdle(true);
}

void SketchSmartDimensionDriver::onOverDefinedAction(int actionInt)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    const auto action = static_cast<SketchInlineDimModifyPill::OverDefinedAction>(actionInt);
    if (sk && m_lastCommittedDimId > 0) {
        if (action == SketchInlineDimModifyPill::OverDefinedAction::MakeDriven) {
            if (m_constraintCtrl) m_constraintCtrl->setDimensionDrivenUndoable(m_lastCommittedDimId, true);
            else { sk->setDimensionDriven(m_lastCommittedDimId, true); sk->solve(); }
            emit statusMessage(QStringLiteral("Converted dimension #%1 to Driven (Reference).").arg(m_lastCommittedDimId));
        } else if (action == SketchInlineDimModifyPill::OverDefinedAction::Undo) {
            if (m_editingDimId > 0) {
                if (m_constraintCtrl) m_constraintCtrl->editDimensionValueUndoable(m_editingDimId, m_beforeEditValue);
                else sk->updateDimensionValue(m_editingDimId, m_beforeEditValue);
            } else {
                if (m_constraintCtrl) m_constraintCtrl->removeDimensionUndoable(m_lastCommittedDimId);
                else { sk->removeDimension(m_lastCommittedDimId); sk->solve(); }
            }
            emit statusMessage(QStringLiteral("Reverted over-defined dimension."));
        } else {
            emit statusMessage(QStringLiteral("Kept over-defined dimension (conflicts highlighted in red)."));
        }
        if (m_visualizer) { m_visualizer->updateAll(); m_visualizer->updateDimensions(); }
        if (m_style) emit m_style->sketchModified();
    }
    resetToIdle(true);
}

bool SketchSmartDimensionDriver::cancelCurrentStep()
{
    if (m_state == State::Idle) return false;
    if (m_inlinePill) m_inlinePill->dismiss();
    resetToIdle(true);
    return true;
}

void SketchSmartDimensionDriver::resetToIdle(bool clearVisHighlight)
{
    m_state = State::Idle;
    m_entity1Id = -1;
    m_entity2Id = -1;
    m_anchorMode1 = 0;
    m_anchorMode2 = 0;
    m_editingDimId = -1;
    m_lastCommittedDimId = -1;
    m_lockedOrientation = TubeCAD::Model::SmartDimOrientation::Auto;
    m_preview = {};
    if (m_previewOverlay) {
        m_previewOverlay->hasLines = false;
        m_previewOverlay->hide();
    }
    if (clearVisHighlight && m_visualizer) m_visualizer->clearHighlight();
}

bool SketchSmartDimensionDriver::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_viewportHost && event && event->type() == QEvent::Resize && m_previewOverlay) {
        m_previewOverlay->setGeometry(m_viewportHost->rect());
    }
    return QObject::eventFilter(watched, event);
}
