/**
 * @file SketchActiveToolIndicator.cpp
 * @brief Self-contained SOLIDWORKS Sketch 2D active tool Ribbon highlight, Pencil+Glyph cursor & HUD pill
 */

#include "SketchActiveToolIndicator.h"

#include "FusionRibbonSpecs.h"
#include "viewer/SketchInteractorStyle.h"

#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>

#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QWidget>

#include <algorithm>
#include <utility>

SketchActiveToolIndicator::SketchActiveToolIndicator(
    QWidget* viewportWidget,
    TubeCAD::UI::WorkflowRibbonBar* ribbonBar,
    SketchInteractorStyle* sketchStyle,
    QObject* parent)
    : QObject(parent)
    , m_viewport(viewportWidget)
    , m_ribbon(ribbonBar)
    , m_sketchStyle(sketchStyle)
{
    if (m_viewport) {
        m_hudPill = new QFrame(m_viewport);
        m_hudPill->setObjectName(QStringLiteral("swSketchActiveToolPill"));
        m_hudPill->setAttribute(Qt::WA_StyledBackground, true);
        m_hudPill->setStyleSheet(QStringLiteral(
            "#swSketchActiveToolPill {"
            "  background-color: rgba(15, 23, 42, 236);"
            "  border: 1.5px solid #38BDF8;"
            "  border-radius: 7px;"
            "}"
            "#swSketchActiveToolPill QLabel {"
            "  background: transparent; border: none;"
            "  color: #F8FAFC; font-size: 11px; font-weight: 700; padding: 1px 4px;"
            "}"
            "#swSketchActiveToolPill QPushButton {"
            "  background-color: rgba(51, 65, 85, 210); color: #BAE6FD;"
            "  border: 1px solid #475569; border-radius: 4px;"
            "  font-size: 10px; font-weight: 800; padding: 1px 6px;"
            "}"
            "#swSketchActiveToolPill QPushButton:hover {"
            "  background-color: #EF4444; color: #FFFFFF; border-color: #FCA5A5;"
            "}"));

        auto* row = new QHBoxLayout(m_hudPill);
        row->setContentsMargins(8, 3, 6, 3);
        row->setSpacing(6);
        m_pillLabel = new QLabel(QString(), m_hudPill);
        m_pillCloseBtn = new QPushButton(QStringLiteral("Esc ✕"), m_hudPill);
        m_pillCloseBtn->setToolTip(tr("Exit active Sketch tool and return to Select mode (Esc)"));
        connect(m_pillCloseBtn, &QPushButton::clicked, this, [this]() {
            deactivateActiveTool();
            emit statusMessage(tr("Tool deselected — Select / Drag mode active"));
        });
        row->addWidget(m_pillLabel);
        row->addWidget(m_pillCloseBtn);
        m_hudPill->hide();

        m_viewport->installEventFilter(this);
    }

#ifdef TUBECAD_NEW_MODEL
    if (m_sketchStyle) {
        connect(m_sketchStyle, &SketchInteractorStyle::toolChanged, this, [this](SketchTool) { syncUi(); });
    }
#endif
}

SketchActiveToolIndicator::~SketchActiveToolIndicator()
{
    if (m_viewport) {
        m_viewport->removeEventFilter(this);
        if (m_appliedCustomCursor) m_viewport->unsetCursor();
    }
}

void SketchActiveToolIndicator::setExtraToolHooks(
    std::function<QString()> extraCmdResolver,
    std::function<void()> extraDeactivateFn,
    std::function<bool()> deleteWithUndoFn)
{
    m_extraCmdResolver = std::move(extraCmdResolver);
    m_extraDeactivateFn = std::move(extraDeactivateFn);
    m_deleteWithUndoFn = std::move(deleteWithUndoFn);
}

void SketchActiveToolIndicator::setInSketchMode(bool active)
{
    m_inSketchMode = active;
    syncUi();
}

bool SketchActiveToolIndicator::isHudPillVisible() const
{
    return m_hudPill != nullptr && !m_hudPill->isHidden();
}

QString SketchActiveToolIndicator::hudPillText() const
{
    return m_pillLabel ? m_pillLabel->text() : QString();
}

bool SketchActiveToolIndicator::shouldToggleOffOnRetrigger(
    const QString& currentActiveCmd, const QString& triggeredCmd)
{
    if (currentActiveCmd.isEmpty() || triggeredCmd.isEmpty()) return false;
    if (triggeredCmd == QLatin1String("sketch.rect_flyout")) return false;
    return currentActiveCmd == triggeredCmd;
}

void SketchActiveToolIndicator::deactivateActiveTool()
{
    if (m_extraDeactivateFn) m_extraDeactivateFn();
#ifdef TUBECAD_NEW_MODEL
    if (m_sketchStyle && m_sketchStyle->GetTool() != SketchTool::None) {
        m_sketchStyle->SetTool(SketchTool::None);
    }
#endif
    syncUi();
}

QString SketchActiveToolIndicator::resolveAuthoritativeCommandId() const
{
    if (!m_inSketchMode) return QString();
    if (m_extraCmdResolver) {
        const QString extCmd = m_extraCmdResolver();
        if (!extCmd.isEmpty()) return extCmd;
    }
#ifdef TUBECAD_NEW_MODEL
    if (m_sketchStyle) {
        switch (m_sketchStyle->GetTool()) {
        case SketchTool::Line:           return QStringLiteral("sketch.line");
        case SketchTool::Rectangle:      return QStringLiteral("sketch.rect");
        case SketchTool::Circle:         return QStringLiteral("sketch.circle");
        case SketchTool::Arc:            return QStringLiteral("sketch.arc");
        case SketchTool::Trim:           return QStringLiteral("sketch.power_trim");
        case SketchTool::Offset:         return QStringLiteral("sketch.offset");
        case SketchTool::SmartDimension: return QStringLiteral("sketch.dim");
        case SketchTool::None:           break;
        }
    }
#endif
    return QString();
}

QString SketchActiveToolIndicator::mapCommandToRibbonButtonId(const QString& cmd)
{
    if (cmd == QLatin1String("sketch.rect") ||
        cmd == QLatin1String("sketch.center_rect") ||
        cmd == QLatin1String("sketch.three_pt_rect")) {
        return QStringLiteral("sketch.rect_flyout");
    }
    if (cmd == QLatin1String("sketch.trim")) {
        return QStringLiteral("sketch.power_trim");
    }
    return cmd;
}

QString SketchActiveToolIndicator::formatHudToolPrompt(const QString& cmd)
{
    if (cmd == QLatin1String("sketch.line"))               return QStringLiteral("✏ Line  ·  Click start → end (RMB end chain)");
    if (cmd == QLatin1String("sketch.centerline"))         return QStringLiteral("✏ Centerline  ·  Click start → end (Construction)");
    if (cmd == QLatin1String("sketch.circle"))             return QStringLiteral("✏ Circle  ·  Click center → radius (or type Ø)");
    if (cmd == QLatin1String("sketch.rect"))               return QStringLiteral("✏ Corner Rectangle  ·  Click 2 opposite corners");
    if (cmd == QLatin1String("sketch.center_rect"))        return QStringLiteral("✏ Center Rectangle  ·  Click center → corner");
    if (cmd == QLatin1String("sketch.three_pt_rect"))      return QStringLiteral("✏ 3-Point Rectangle  ·  Click P1 → P2 → P3");
    if (cmd == QLatin1String("sketch.arc"))                return QStringLiteral("✏ Centerpoint Arc  ·  Center → start → end");
    if (cmd == QLatin1String("sketch.slot"))               return QStringLiteral("✏ Obround Slot  ·  Configure in card → OK");
    if (cmd == QLatin1String("sketch.polygon"))            return QStringLiteral("✏ Regular Polygon  ·  Configure in card → OK");
    if (cmd == QLatin1String("sketch.power_trim"))         return QStringLiteral("✂ Power Trim  ·  Hold LMB & scrub (Shift = Extend)");
    if (cmd == QLatin1String("sketch.fillet_2d"))          return QStringLiteral("╭ Fillet 2D  ·  Select corner/lines → OK");
    if (cmd == QLatin1String("sketch.chamfer_2d"))         return QStringLiteral("⟋ Chamfer 2D  ·  Select corner/lines → OK");
    if (cmd == QLatin1String("sketch.offset"))             return QStringLiteral("⧉ Offset Entities  ·  Set distance → OK");
    if (cmd == QLatin1String("sketch.mirror_2d"))          return QStringLiteral("◫ Mirror 2D  ·  Select entities + CLine → OK");
    if (cmd == QLatin1String("sketch.pattern_2d"))         return QStringLiteral("⊞ Pattern 2D  ·  Configure instances → OK");
    if (cmd == QLatin1String("sketch.mouse_hole"))         return QStringLiteral("◔ Corner Relief  ·  Select corner → OK");
    if (cmd == QLatin1String("sketch.convert_entities"))   return QStringLiteral("⤓ Convert 3D Entities  ·  Click 3D edges → OK");
    if (cmd == QLatin1String("sketch.intersection_curve")) return QStringLiteral("⊗ Intersection Curve  ·  Slice 3D bodies → OK");
    if (cmd == QLatin1String("sketch.smart_fit_stl"))      return QStringLiteral("∿ Fit STL Section  ·  Convert slice → OK");
    if (cmd == QLatin1String("sketch.dim"))                return QStringLiteral("↔ Smart Dimension  ·  Click entity (Ø for Circle)");
    return QString();
}

QCursor SketchActiveToolIndicator::buildSketchToolCursor(const QString& cmd)
{
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    p.setPen(QPen(QColor(15, 23, 42, 235), 3.0, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(1.0, 6.0), QPointF(11.0, 6.0));
    p.drawLine(QPointF(6.0, 1.0), QPointF(6.0, 11.0));
    p.setPen(QPen(QColor(255, 255, 255), 1.4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(1.5, 6.0), QPointF(10.5, 6.0));
    p.drawLine(QPointF(6.0, 1.5), QPointF(6.0, 10.5));

    QPainterPath nib;
    nib.moveTo(QPointF(7.5, 7.5));
    nib.lineTo(QPointF(12.5, 9.2));
    nib.lineTo(QPointF(9.2, 12.5));
    nib.closeSubpath();
    p.setPen(QPen(QColor(15, 23, 42), 1.1));
    p.setBrush(QColor(253, 224, 71));
    p.drawPath(nib);

    QPainterPath body;
    body.moveTo(QPointF(12.5, 9.2));
    body.lineTo(QPointF(18.5, 15.2));
    body.lineTo(QPointF(15.2, 18.5));
    body.lineTo(QPointF(9.2, 12.5));
    body.closeSubpath();
    p.setBrush(QColor(245, 158, 11));
    p.drawPath(body);

    const QRectF badge(15.5, 15.5, 15.0, 15.0);
    p.setPen(QPen(QColor(56, 189, 248), 1.3));
    p.setBrush(QColor(15, 23, 42, 235));
    p.drawRoundedRect(badge, 3.5, 3.5);

    p.setPen(QPen(QColor(125, 211, 252), 1.7, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    if (cmd == QLatin1String("sketch.circle")) {
        p.drawEllipse(QPointF(23.0, 23.0), 4.6, 4.6);
    } else if (cmd == QLatin1String("sketch.line") || cmd == QLatin1String("sketch.centerline")) {
        if (cmd == QLatin1String("sketch.centerline")) {
            p.setPen(QPen(QColor(251, 191, 36), 1.6, Qt::DashLine));
        }
        p.drawLine(QPointF(18.5, 27.5), QPointF(27.5, 18.5));
    } else if (cmd.contains(QLatin1String("rect"))) {
        p.drawRect(QRectF(18.5, 19.5, 9.0, 7.0));
    } else if (cmd == QLatin1String("sketch.arc") || cmd == QLatin1String("sketch.fillet_2d")) {
        p.drawArc(QRectF(18.0, 18.0, 10.0, 10.0), 0 * 16, 150 * 16);
    } else if (cmd == QLatin1String("sketch.dim")) {
        p.setPen(QPen(QColor(251, 191, 36), 1.7));
        p.drawLine(QPointF(18.0, 23.0), QPointF(28.0, 23.0));
        p.drawLine(QPointF(18.0, 20.0), QPointF(18.0, 26.0));
        p.drawLine(QPointF(28.0, 20.0), QPointF(28.0, 26.0));
    } else if (cmd == QLatin1String("sketch.power_trim")) {
        p.setPen(QPen(QColor(249, 115, 22), 1.8));
        p.drawLine(QPointF(18.5, 18.5), QPointF(27.5, 27.5));
        p.drawLine(QPointF(27.5, 18.5), QPointF(18.5, 27.5));
    } else {
        p.drawEllipse(QPointF(23.0, 23.0), 3.5, 3.5);
        p.drawLine(QPointF(23.0, 18.0), QPointF(23.0, 28.0));
    }
    p.end();

    return QCursor(pm, 6, 6);
}

void SketchActiveToolIndicator::syncUi()
{
    m_activeCommandId = resolveAuthoritativeCommandId();
    const QString ribbonBtnId = mapCommandToRibbonButtonId(m_activeCommandId);

#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_ribbon || m_ribbonCheckedSyncFn) {
        auto syncBtn = [&](const QString& id) {
            const bool checked = m_inSketchMode && !ribbonBtnId.isEmpty() && id == ribbonBtnId;
            if (m_ribbonCheckedSyncFn) {
                m_ribbonCheckedSyncFn(id, checked);
            } else if (m_ribbon) {
                if (QToolButton* btn = m_ribbon->actionButton(id)) {
                    const QSignalBlocker blocker(btn);
                    btn->setChecked(checked);
                }
            }
        };
        for (const auto& s : TubeCAD::AppShell::kRibbonSpecs) {
            if (s.tab != TubeCAD::App::WorkflowTab::Sketch2D || !s.checkable) continue;
            syncBtn(QString::fromUtf8(s.id));
        }
        for (const char* extraId : {"sketch.add_relation", "sketch.arc_3pt", "sketch.point", "sketch.split", "sketch.check_gaps"}) {
            syncBtn(QString::fromLatin1(extraId));
        }
    }
#endif

    if (m_viewport) {
        if (m_inSketchMode && !m_activeCommandId.isEmpty()) {
            m_viewport->setCursor(buildSketchToolCursor(m_activeCommandId));
            m_appliedCustomCursor = true;
        } else if (m_appliedCustomCursor) {
            m_viewport->unsetCursor();
            m_appliedCustomCursor = false;
        }
    }

    if (m_hudPill && m_pillLabel) {
        const QString prompt = m_inSketchMode ? formatHudToolPrompt(m_activeCommandId) : QString();
        if (!prompt.isEmpty()) {
            m_pillLabel->setText(prompt);
            m_hudPill->adjustSize();
            repositionHudPill();
            m_hudPill->show();
            m_hudPill->raise();
        } else {
            m_hudPill->hide();
        }
    }
}

void SketchActiveToolIndicator::repositionHudPill()
{
    if (!m_viewport || !m_hudPill) return;
    const int x = std::max(12, (m_viewport->width() - m_hudPill->width()) / 2);
    const int y = 50;
    m_hudPill->move(x, y);
}

bool SketchActiveToolIndicator::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_viewport && event) {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Show) {
            if (isHudPillVisible()) repositionHudPill();
        }
#ifdef TUBECAD_NEW_MODEL
        if (m_inSketchMode && m_sketchStyle &&
            (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) &&
            qobject_cast<QLineEdit*>(QApplication::focusWidget()) == nullptr) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if ((ke->key() == Qt::Key_Delete || ke->key() == Qt::Key_Backspace) &&
                !m_sketchStyle->HasPendingOperation()) {
                if (event->type() == QEvent::ShortcutOverride) {
                    event->accept();
                    return true;
                }
                if (m_deleteWithUndoFn && m_deleteWithUndoFn()) {
                    return true;
                }
                if (m_sketchStyle->deleteSelectedSketchItems() > 0) {
                    return true;
                }
            }
        }
#endif
    }
    return QObject::eventFilter(watched, event);
}
