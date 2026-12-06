// src/app/SketchFastOverlay.cpp
// INS-SW-02: Screen-space committed auto-relation badges, inference wake lines, Rect flyout & Power Trim card.
#include "SketchFastAssistant.h"
#include "SketchFastOverlayDetail.h"

#include "FusionShellController.h"
#include "SketchFabController.h"
#include "SketchSessionController.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <sketch/SketchToolState.h>

#include <QActionGroup>
#include <QCursor>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <QToolButton>
#include <QUndoStack>

#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

void SketchCanvasHudOverlay::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Clip out interactive sibling HUD/popups (ViewCube, ViewportHud, FloatingCommandCard, [S] Bar, Spacebar, [D] Pill)
    if (QWidget* par = parentWidget()) {
        QRegion clipReg(rect());
        for (QObject* ch : par->children()) {
            auto* w = qobject_cast<QWidget*>(ch);
            if (w && w != this && !w->isHidden() && !w->testAttribute(Qt::WA_TransparentForMouseEvents)) {
                clipReg -= w->geometry();
            }
        }
        p.setClipRegion(clipReg);
    }

    // 0. Zoom-invariant, scan-unoccluded SOLIDWORKS Red 2D Sketch Origin (0,0) (+X longer, +Y, origin ring)
    if (hasSketchOrigin) {
        const QColor haloCol = darkViewport ? QColor(15, 23, 42, 220) : QColor(255, 255, 255, 225);
        const QColor redCol = darkViewport ? QColor(251, 55, 88) : QColor(220, 38, 38);
        auto drawAxis = [&](const QPointF& tip, const QString& tag) {
            QPointF d = tip - originCenterPx;
            const double len = std::hypot(d.x(), d.y());
            if (len < 6.0) return;
            d /= len;
            const QPointF n(-d.y(), d.x());
            p.setPen(QPen(haloCol, 5.0, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(originCenterPx, tip);
            p.setPen(QPen(redCol, 2.5, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(originCenterPx, tip);

            QPainterPath head;
            head.moveTo(tip + d * 2.0);
            head.lineTo(tip - d * 9.5 + n * 4.6);
            head.lineTo(tip - d * 9.5 - n * 4.6);
            head.closeSubpath();
            p.setPen(QPen(haloCol, 1.4));
            p.setBrush(redCol);
            p.drawPath(head);

            QFont af = font(); af.setPixelSize(10); af.setBold(true);
            p.setFont(af);
            const QPointF lblC = tip + d * 10.0;
            const QRectF lblR(lblC.x() - 8.0, lblC.y() - 7.0, 16.0, 14.0);
            p.setPen(haloCol);
            for (int ox = -1; ox <= 1; ++ox) for (int oy = -1; oy <= 1; ++oy)
                if (ox != 0 || oy != 0) p.drawText(lblR.translated(ox, oy), Qt::AlignCenter, tag);
            p.setPen(redCol);
            p.drawText(lblR, Qt::AlignCenter, tag);
        };
        drawAxis(originXTipPx, QStringLiteral("X"));
        drawAxis(originYTipPx, QStringLiteral("Y"));

        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(haloCol, 4.4));
        p.drawEllipse(originCenterPx, 5.5, 5.5);
        p.setPen(QPen(redCol, 2.2));
        p.drawEllipse(originCenterPx, 5.5, 5.5);
        p.setPen(Qt::NoPen);
        p.setBrush(redCol);
        p.drawEllipse(originCenterPx, 2.2, 2.2);
    }

    // 1. Committed relation badges are rendered interactively by SketchRelationBadgeOverlay (B1-S2)

    // 2. Active inference wake guideline
    if (hasWakeLine) {
        p.setPen(QPen(QColor(14, 165, 233, 210), 1.5, Qt::DashLine));
        p.drawLine(wakeStart, wakeEnd);
    }

    // 3. Center Rectangle live wireframe + dashed construction diagonals
    if (hasCenterRect) {
        const int dx = std::abs(rectCorner.x() - rectCenter.x());
        const int dy = std::abs(rectCorner.y() - rectCenter.y());
        const QRect r(rectCenter.x() - dx, rectCenter.y() - dy, 2 * dx, 2 * dy);
        p.setPen(QPen(QColor(2, 132, 199, 235), 2.0));
        p.setBrush(QColor(56, 189, 248, 36));
        p.drawRect(r);
        p.setPen(QPen(QColor(245, 158, 11, 210), 1.3, Qt::DashLine));
        p.drawLine(r.topLeft(), r.bottomRight());
        p.drawLine(r.topRight(), r.bottomLeft());
    }

    // 4. 3-Point Skewed Rectangle live wireframe
    if (threePtCorners.size() == 2) {
        p.setPen(QPen(QColor(2, 132, 199, 235), 2.0));
        p.drawLine(threePtCorners[0], threePtCorners[1]);
    } else if (threePtCorners.size() == 4) {
        QPolygon poly;
        for (const QPoint& c : threePtCorners) poly << c;
        p.setPen(QPen(QColor(2, 132, 199, 235), 2.0));
        p.setBrush(QColor(56, 189, 248, 36));
        p.drawPolygon(poly);
        p.setPen(QPen(QColor(245, 158, 11, 200), 1.2, Qt::DashLine));
        p.drawLine(threePtCorners[0], threePtCorners[2]);
        p.drawLine(threePtCorners[1], threePtCorners[3]);
    }

    // 5. Power Trim / Extend scrub trail
    if (trail.size() >= 2) {
        const QColor trailCol = trailIsExtend ? QColor(34, 197, 94, 225) : QColor(249, 115, 22, 225);
        p.setPen(QPen(trailCol, 3.0, Qt::DashLine, Qt::RoundCap));
        for (size_t i = 1; i < trail.size(); ++i) p.drawLine(trail[i - 1], trail[i]);
    }
}

bool SketchFastAssistant::sketch2DToScreen(const Eigen::Vector2d& pt2D, QPoint& outQtPos) const
{
    auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!sk || !ren || m_vtkWidget->height() <= 0 || !pt2D.allFinite()) return false;
    const auto w = sk->plane().toWorld3D(pt2D.x(), pt2D.y());
    ren->SetWorldPoint(w.x(), w.y(), w.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    outQtPos = QPoint(
        static_cast<int>(std::lround(dp[0] / dpr)),
        m_vtkWidget->height() - static_cast<int>(std::lround(dp[1] / dpr)));
    return m_vtkWidget->rect().adjusted(-20, -20, 20, 20).contains(outQtPos);
}

std::vector<Eigen::Vector2d> SketchFastAssistant::collectExternalConcentricCenters2D() const
{
    std::vector<Eigen::Vector2d> centers;
    auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
    auto st = m_sketchFab ? m_sketchFab->sketchToolState() : nullptr;
    if (!sk || !st) return centers;
    const auto& pl = sk->plane();
    if (st->externalPointsProvider) {
        for (const auto& pt : st->externalPointsProvider()) {
            const auto [u, v] = pl.toLocal2D({pt.pos.x(), pt.pos.y(), pt.pos.z()});
            centers.emplace_back(u, v);
        }
    }
    if (st->externalAxesProvider) {
        for (const auto& ax : st->externalAxesProvider()) {
            const TubeCAD::Geometry::Point3 p1(ax.p1.x(), ax.p1.y(), ax.p1.z());
            const TubeCAD::Geometry::Vector3 dir(ax.p2.x() - ax.p1.x(), ax.p2.y() - ax.p1.y(), ax.p2.z() - ax.p1.z());
            if (dir.length() <= 1e-6) continue;
            const TubeCAD::Geometry::Vector3 du = dir.normalized();
            const double denom = du.dot(pl.normal());
            if (std::abs(denom) > 1e-5) {
                const double t = (pl.origin() - p1).dot(pl.normal()) / denom;
                const auto [u, v] = pl.toLocal2D(p1 + du * t);
                centers.emplace_back(u, v);
            }
        }
    }
    return centers;
}

void SketchFastAssistant::refreshCommittedBadges()
{
    auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data());
    if (!cv || !m_vtkWidget) return;
    cv->committedBadges.clear();
    cv->showCommittedBadges = m_numericAndAutoRelEnabled;
    cv->hasSketchOrigin = false;

    auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    if (!sk) {
        if (!cv->hasActiveDrawingOverlay()) cv->hide();
        else cv->update();
        emit committedBadgesRefreshRequested();
        return;
    }

    if (ren && m_vtkWidget->height() > 0) {
        double bg[3] = {0.9, 0.9, 0.9};
        ren->GetBackground(bg);
        cv->darkViewport = m_fusionShell
            ? m_fusionShell->currentThemeDisplayName().contains(QLatin1String("Dark"), Qt::CaseInsensitive)
            : ((0.299 * bg[0] + 0.587 * bg[1] + 0.114 * bg[2]) < 0.42);
        const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
        auto projPt = [&](double u, double v) -> QPointF {
            const auto w = sk->plane().toWorld3D(u, v);
            ren->SetWorldPoint(w.x(), w.y(), w.z(), 1.0);
            ren->WorldToDisplay();
            double dp[3] = {0.0, 0.0, 0.0};
            ren->GetDisplayPoint(dp);
            return QPointF(dp[0] / dpr, static_cast<double>(m_vtkWidget->height()) - (dp[1] / dpr));
        };
        const QPointF oPx = projPt(0.0, 0.0);
        if (QRectF(m_vtkWidget->rect()).adjusted(-70.0, -70.0, 70.0, 70.0).contains(oPx)) {
            QPointF du = projPt(10.0, 0.0) - oPx, dv = projPt(0.0, 10.0) - oPx;
            const double lu = std::hypot(du.x(), du.y()), lv = std::hypot(dv.x(), dv.y());
            du = (lu > 1e-3) ? (du / lu) : QPointF(1.0, 0.0);
            dv = (lv > 1e-3) ? (dv / lv) : QPointF(0.0, -1.0);
            cv->originCenterPx = oPx;
            cv->originXTipPx = oPx + du * 48.0;
            cv->originYTipPx = oPx + dv * 38.0;
            cv->hasSketchOrigin = true;
        }
    }

    cv->setGeometry(m_vtkWidget->rect());
    if (cv->hasActiveDrawingOverlay()) {
        cv->show();
        cv->raise();
        if (m_relBadge && m_relBadge->isVisible()) m_relBadge->raise();
        if (m_numericBox && m_numericBox->isVisible()) m_numericBox->raise();
        cv->update();
    } else {
        cv->hide();
    }
    emit committedBadgesRefreshRequested();
}

void SketchFastAssistant::updateThreePtRectOverlay()
{
    auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data());
    if (!cv || !m_vtkWidget) return;
    cv->threePtCorners.clear();
    if (m_customTool != CustomTool::ThreePtRect || !m_hasStartPt) return;

    QPoint s1, s2;
    if (!sketch2DToScreen(m_startPt, s1)) return;
    if (!m_hasSecondPt) {
        if (sketch2DToScreen(m_curPt, s2)) cv->threePtCorners = {s1, s2};
    } else {
        const Eigen::Vector2d edge = m_secondPt - m_startPt;
        const double len = edge.norm();
        if (len > 1e-4) {
            const Eigen::Vector2d u = edge / len;
            const Eigen::Vector2d n(-u.y(), u.x());
            const double wProj = (m_curPt - m_secondPt).dot(n);
            const Eigen::Vector2d p3 = m_secondPt + n * wProj;
            const Eigen::Vector2d p4 = m_startPt + n * wProj;
            QPoint sp2, sp3, sp4;
            if (sketch2DToScreen(m_secondPt, sp2) && sketch2DToScreen(p3, sp3) && sketch2DToScreen(p4, sp4)) {
                cv->threePtCorners = {s1, sp2, sp3, sp4};
            }
        }
    }
    cv->setGeometry(m_vtkWidget->rect());
    cv->show();
    cv->raise();
    cv->update();
}

void SketchFastAssistant::showRectangleFlyoutMenu()
{
    if (!m_sketchSession || !m_sketchSession->currentSketch()) return;
    if (!m_rectFlyoutMenu) {
        m_rectFlyoutMenu = new QMenu(m_vtkWidget);
        m_rectFlyoutMenu->setObjectName(QStringLiteral("SolidWorksRectFlyoutMenu"));
        m_rectFlyoutMenu->setStyleSheet(QStringLiteral(
            "QMenu { background:#0f172a; color:#f8fafc; border:1px solid #38bdf8; border-radius:6px; padding:4px; font-weight:700; font-size:11px; }"
            "QMenu::item { padding:6px 14px; border-radius:4px; }"
            "QMenu::item:selected { background:#0284c7; color:white; }"));
        connect(m_rectFlyoutMenu, &QMenu::aboutToHide, this, &SketchFastAssistant::customToolChanged);
    }
    m_rectFlyoutMenu->clear();

    const SketchTool st = m_sketchStyle ? m_sketchStyle->GetTool() : SketchTool::None;
    const bool rectActive = (m_customTool == CustomTool::CenterRect ||
                             m_customTool == CustomTool::ThreePtRect ||
                             st == SketchTool::Rectangle);
    auto* aCenter = m_rectFlyoutMenu->addAction(
        QStringLiteral("%1⊡  Center Rectangle (With Diagonals)")
            .arg(m_customTool == CustomTool::CenterRect ? QStringLiteral("✓ ") : QStringLiteral("   ")),
        this, &SketchFastAssistant::activateCenterRectTool);
    auto* aCorner = m_rectFlyoutMenu->addAction(
        QStringLiteral("%1▭  Corner Rectangle (2-Point)")
            .arg(st == SketchTool::Rectangle && m_customTool == CustomTool::None ? QStringLiteral("✓ ") : QStringLiteral("   ")),
        this, [this]() {
            clearCustomTool();
            if (m_sketchSession) m_sketchSession->onSketchRectangleTool();
            emit statusMessage(tr("Corner Rectangle: click two opposite corners"));
        });
    auto* aThree = m_rectFlyoutMenu->addAction(
        QStringLiteral("%1▱  3-Point Skewed Rectangle")
            .arg(m_customTool == CustomTool::ThreePtRect ? QStringLiteral("✓ ") : QStringLiteral("   ")),
        this, &SketchFastAssistant::activateThreePtRectTool);
    if (rectActive) {
        m_rectFlyoutMenu->addSeparator();
        m_rectFlyoutMenu->addAction(QStringLiteral("✕  Exit Rectangle Tool (Esc)"), this, [this]() {
            clearCustomTool();
            if (m_sketchStyle) m_sketchStyle->SetTool(SketchTool::None);
            emit statusMessage(tr("Tool deselected — Select / Drag mode active"));
        });
    }
    Q_UNUSED(aCenter); Q_UNUSED(aCorner); Q_UNUSED(aThree);

    QPoint popupGlobal = QCursor::pos();
    if (m_fusionShell && m_fusionShell->ribbonBar()) {
        if (auto* btn = m_fusionShell->ribbonBar()->actionButton(QStringLiteral("sketch.rect_flyout"))) {
            popupGlobal = btn->mapToGlobal(QPoint(0, btn->height() + 2));
        }
    }
    m_rectFlyoutMenu->popup(popupGlobal);
}

void SketchFastAssistant::bindPowerTrimCard()
{
    if (!m_fusionShell || !m_fusionShell->floatingCommandCard()) return;
    auto* card = m_fusionShell->floatingCommandCard();
    TubeCAD::App::CommandDescriptor desc;
    desc.id = QStringLiteral("sketch.power_trim");
    desc.label = QStringLiteral("Power Trim");
    desc.tab = TubeCAD::App::WorkflowTab::Sketch2D;
    desc.ribbonGroup = QStringLiteral("Modify");
    desc.iconPath = QStringLiteral("sk_trim");
    desc.tooltip = QStringLiteral("Power Trim drag scrub or Trim to Closest click; Shift+click/drag extends");
    desc.requiresSketchMode = true;

    TubeCAD::App::PropertySchema schema;
    schema.addField(TubeCAD::App::SegmentedToggleField{
        QStringLiteral("trimMode"), QStringLiteral("Trim Method"),
        {QStringLiteral("Power Trim (Drag)"), QStringLiteral("Trim Closest (Click)")},
        m_powerTrimClickOnly ? 1 : 0});
    schema.addField(TubeCAD::App::CheckboxField{
        QStringLiteral("keepAsConstruction"),
        QStringLiteral("Keep Trimmed as Construction"),
        m_keepTrimmedAsConstruction});
    schema.addField(TubeCAD::App::LiveMetricBanner{
        QStringLiteral("ptrim_hint"), QStringLiteral("Power Trim"),
        TubeCAD::App::DiagnosticSeverity::Info,
        QStringLiteral("Hold LMB to scrub segments • Hold Shift to Extend to boundary")});

    card->bindSchema(desc, schema);
    card->setValidationSummary(TubeCAD::App::ValidationSummary::ok());
    m_fusionShell->showFloatingCommandCard();
}

void SketchFastAssistant::commitNumericPopupInput()
{
    auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
    if (!sk) return;
    bool ok1 = false, ok2 = false;
    const double v1 = m_val1Edit->text().toDouble(&ok1);
    const double v2 = m_val2Edit->text().toDouble(&ok2);
    const SketchTool st = m_sketchStyle ? m_sketchStyle->GetTool() : SketchTool::None;
    const bool isRect = (m_customTool == CustomTool::CenterRect || st == SketchTool::Rectangle);

    if (!ok1 || !std::isfinite(v1) || v1 <= 0.01) {
        m_val1Edit->setStyleSheet(sketchInvalidNumericEditQss());
        m_val1Edit->setFocus(); m_val1Edit->selectAll();
        emit statusMessage(tr("Invalid dimension — enter a positive value > 0 mm"));
        return;
    }
    if (isRect && m_val2Edit->isVisible() && (!ok2 || !std::isfinite(v2) || v2 <= 0.01)) {
        m_val2Edit->setStyleSheet(sketchInvalidNumericEditQss());
        m_val2Edit->setFocus(); m_val2Edit->selectAll();
        emit statusMessage(tr("Invalid height — enter a positive value > 0 mm"));
        return;
    }

    const Eigen::Vector2d savedStartPt = m_startPt;
    if (m_sketchStyle && m_sketchStyle->HasPendingOperation()) m_sketchStyle->CancelOperation();

    m_suppressAutoRelReentry = true;
    auto state = m_sketchFab ? m_sketchFab->sketchToolState() : nullptr;
    auto before = TubeCAD::App::captureSketchSnapshot(*sk);

    if (st == SketchTool::Circle) {
        TubeCAD::Model::SketchFastOps::addCircleWithNumericInput(*sk, savedStartPt, v1, true, false);
        m_hasStartPt = false;
    } else if (isRect) {
        const double h = (ok2 && v2 > 0.01) ? v2 : v1;
        if (m_customTool == CustomTool::CenterRect) {
            TubeCAD::Model::SketchFastOps::addCenterRectWithDiagonals(*sk, savedStartPt, v1, h, true);
        } else {
            const double sx = (m_curPt.x() - savedStartPt.x() < -1e-4) ? -1.0 : 1.0;
            const double sy = (m_curPt.y() - savedStartPt.y() < -1e-4) ? -1.0 : 1.0;
            auto* p0 = sk->addPoint(savedStartPt.x(), savedStartPt.y());
            auto* p1 = sk->addPoint(savedStartPt.x() + sx * v1, savedStartPt.y());
            auto* p2 = sk->addPoint(savedStartPt.x() + sx * v1, savedStartPt.y() + sy * h);
            auto* p3 = sk->addPoint(savedStartPt.x(), savedStartPt.y() + sy * h);
            auto* lB = sk->addLine(p0, p1);
            auto* lR = sk->addLine(p1, p2);
            auto* lT = sk->addLine(p2, p3);
            auto* lL = sk->addLine(p3, p0);
            sk->addHorizontalConstraint(lB->id()); sk->addHorizontalConstraint(lT->id());
            sk->addVerticalConstraint(lR->id());   sk->addVerticalConstraint(lL->id());
            sk->addSmartDimension(lB->id(), v1);
            sk->addSmartDimension(lR->id(), h);
            sk->solve();
        }
        m_hasStartPt = false;
    } else {
        const double ang = (ok2 && std::isfinite(v2)) ? v2 : 0.0;
        TubeCAD::Model::SketchFastOps::addLineWithNumericInput(
            *sk, savedStartPt, v1, ang, true, m_customTool == CustomTool::Centerline);
        const double rad = ang * 3.14159265358979323846 / 180.0;
        m_startPt = Eigen::Vector2d(savedStartPt.x() + v1 * std::cos(rad), savedStartPt.y() + v1 * std::sin(rad));
    }

    auto after = TubeCAD::App::captureSketchSnapshot(*sk);
    if (m_undoStack && state) m_undoStack->push(new TubeCAD::App::SketchEntitiesUndoCommand(state, sk->id(), std::move(before), std::move(after), tr("Numeric Sketch Input"), true));
    m_knownLineCount = sk->lines().size();
    m_suppressAutoRelReentry = false;
    resetNumericFieldStyles();
    m_numericBox->hide();
    if (auto* cv = static_cast<SketchCanvasHudOverlay*>(m_trailOverlay.data())) cv->clearTransientOverlays();
    m_vtkWidget->setFocus();
    if (m_sketchFab) m_sketchFab->refreshSketchOverlay(true);
}

void SketchFastAssistant::onSketchModifiedAutoRel()
{
    if (m_suppressAutoRelReentry) return;
    auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
    if (!sk) return;
    const auto lines = sk->lines();
    if (lines.size() == m_knownLineCount + 1) {
        auto* newest = lines.back();
        if (m_customTool == CustomTool::Centerline) newest->setConstruction(true);
        if (m_numericAndAutoRelEnabled && !m_lastShiftHeld && newest->startPoint() && newest->endPoint()) {
            const auto p0 = newest->startPoint()->position();
            const auto p1 = newest->endPoint()->position();
            const auto inf = TubeCAD::Model::SketchFastOps::inferWhileDrawingLine(
                *sk, {p0.x(), p0.y()}, {p1.x(), p1.y()}, 3.0, false, collectExternalConcentricCenters2D());
            if (inf.kind != TubeCAD::Model::InferredRelationKind::None) {
                m_suppressAutoRelReentry = true;
                TubeCAD::Model::SketchFastOps::commitInferredLineRelation(*sk, newest->id(), inf);
                m_suppressAutoRelReentry = false;
            }
        }
    }
    m_knownLineCount = lines.size();
    refreshCommittedBadges();
}
