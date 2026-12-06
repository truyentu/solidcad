// src/app/SketchOffsetCanvasDriver.cpp
// Direct-canvas pick, live yellow offset preview & draggable yellow arrow handle for SOLIDWORKS x Onshape Offset 2D.
#include "SketchOffsetCanvasDriver.h"

#include "FusionShellController.h"
#include "SketchFabController.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchChainOffsetOps.h>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <sketch/SketchOffset2DTool.h>
#endif

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QWidget>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

double wrap2Pi(double a)
{
    double r = std::fmod(a, kTwoPi);
    return (r < 0.0) ? (r + kTwoPi) : r;
}

double ccwDelta(double a0, double a1)
{
    double d = wrap2Pi(a1) - wrap2Pi(a0);
    if (d <= 1e-12) d += kTwoPi;
    return d;
}

double distPointToSegPx(const QPointF& p, const QPointF& a, const QPointF& b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (len2 <= 1e-6) return std::hypot(p.x() - a.x(), p.y() - a.y());
    const double t = std::clamp(((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2, 0.0, 1.0);
    const QPointF proj(a.x() + t * ab.x(), a.y() + t * ab.y());
    return std::hypot(p.x() - proj.x(), p.y() - proj.y());
}

} // namespace

class SketchOffsetCanvasDriver::PreviewOverlay final : public QWidget
{
public:
    explicit PreviewOverlay(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("SketchOffsetPreviewOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        if (parent) setGeometry(parent->rect());
        hide();
    }

    bool darkTheme = false;
    bool hasArrow = false;
    bool arrowHovered = false;
    bool arrowDragging = false;
    QPointF arrowStart, arrowTip;
    QString distanceBadge;
    std::vector<std::vector<QPointF>> primaryPolys;
    std::vector<std::vector<QPointF>> secondaryPolys;
    std::vector<std::vector<QPointF>> capPolys;

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (primaryPolys.empty() && secondaryPolys.empty() && capPolys.empty() && !hasArrow) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QColor yellowMain = darkTheme ? QColor(250, 204, 21, 240) : QColor(217, 119, 6, 240);
        const QColor yellowSec  = darkTheme ? QColor(253, 224, 71, 215) : QColor(234, 179, 8, 225);
        const QColor yellowCap  = darkTheme ? QColor(251, 191, 36, 235) : QColor(202, 138, 4, 235);

        auto drawPolys = [&](const std::vector<std::vector<QPointF>>& list, const QPen& pen) {
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            for (const auto& pts : list) {
                if (pts.size() < 2) continue;
                QPainterPath path(pts.front());
                for (size_t i = 1; i < pts.size(); ++i) path.lineTo(pts[i]);
                p.drawPath(path);
            }
        };

        drawPolys(primaryPolys, QPen(yellowMain, 2.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        drawPolys(secondaryPolys, QPen(yellowSec, 2.1, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
        drawPolys(capPolys, QPen(yellowCap, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        if (hasArrow) {
            const QColor arrowCol = (arrowHovered || arrowDragging)
                ? QColor(250, 204, 21, 255)
                : (darkTheme ? QColor(251, 191, 36, 245) : QColor(217, 119, 6, 245));
            const QPointF dir = arrowTip - arrowStart;
            const double len = std::hypot(dir.x(), dir.y());
            if (len >= 4.0) {
                const QPointF u(dir.x() / len, dir.y() / len);
                const QPointF n(-u.y(), u.x());
                const double headLen = 12.0;
                const double headHalfW = 5.5;
                const QPointF shaftEnd = arrowTip - u * (headLen * 0.75);

                p.setPen(QPen(arrowCol, (arrowHovered || arrowDragging) ? 3.2 : 2.5, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(arrowStart, shaftEnd);

                QPolygonF head;
                head << arrowTip
                     << (arrowTip - u * headLen + n * headHalfW)
                     << (arrowTip - u * headLen - n * headHalfW);
                p.setPen(QPen(darkTheme ? QColor(15, 23, 42, 220) : QColor(120, 53, 15, 220), 1.1));
                p.setBrush(arrowCol);
                p.drawPolygon(head);

                // Origin dot
                p.setBrush(arrowCol);
                p.drawEllipse(arrowStart, 3.2, 3.2);
            }

            if (!distanceBadge.isEmpty()) {
                QFont f = font();
                f.setPointSize(9);
                f.setBold(true);
                p.setFont(f);
                const QFontMetrics fm(f);
                const QRect tr = fm.boundingRect(distanceBadge).adjusted(-7, -3, 7, 3);
                QRect pill(static_cast<int>(arrowTip.x()) + 10,
                           static_cast<int>(arrowTip.y()) - tr.height() / 2,
                           tr.width(), tr.height());
                pill.moveLeft(std::clamp(pill.left(), 6, std::max(6, width() - pill.width() - 6)));
                pill.moveTop(std::clamp(pill.top(), 6, std::max(6, height() - pill.height() - 6)));
                p.setPen(QPen(arrowCol, 1.2));
                p.setBrush(darkTheme ? QColor(15, 23, 42, 230) : QColor(255, 251, 235, 240));
                p.drawRoundedRect(pill, 5, 5);
                p.setPen(darkTheme ? QColor(254, 243, 199) : QColor(120, 53, 15));
                p.drawText(pill, Qt::AlignCenter, distanceBadge);
            }
        }
    }
};

SketchOffsetCanvasDriver::SketchOffsetCanvasDriver(VTKViewerWidget* vtkWidget,
                                                   FusionShellController* fusionShell,
                                                   SketchFabController* sketchFab,
                                                   SketchVisualizer* visualizer,
                                                   ActiveSketchProvider sketchProvider,
                                                   QObject* parent)
    : QObject(parent)
    , m_vtkWidget(vtkWidget)
    , m_fusionShell(fusionShell)
    , m_sketchFab(sketchFab)
    , m_visualizer(visualizer)
    , m_sketchProvider(std::move(sketchProvider))
{
    if (m_vtkWidget) {
        m_vtkWidget->installEventFilter(this);
        m_overlay = new PreviewOverlay(m_vtkWidget);
    }

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_sketchFab && m_sketchFab->coordinator()) {
        connect(m_sketchFab->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                this, [this](const QString& cmdId) {
                    m_draggingArrow = false;
                    if (cmdId == QLatin1String("sketch.offset")) {
                        if (auto* t = activeOffsetTool()) {
                            m_lastKnownClosed = t->isCurrentSelectionClosedLoop();
                            syncCardUI(false);
                        }
                        refreshPreview();
                    } else if (m_overlay) {
                        m_hasArrowHandle = false;
                        m_overlay->hide();
                    }
                });
        connect(m_sketchFab, &SketchFabController::sketchGeometryUpdated,
                this, &SketchOffsetCanvasDriver::refreshPreview);
    }
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged,
                    this, [this](const QString& key, const QVariant&) {
                        if (m_syncingCard) return;
                        auto* tool = activeOffsetTool();
                        if (!tool) return;
                        if (key == QLatin1String("select_chain")) {
                            const bool nowClosed = tool->isCurrentSelectionClosedLoop();
                            const bool changed = (nowClosed != m_lastKnownClosed);
                            m_lastKnownClosed = nowClosed;
                            syncCardUI(changed);
                        }
                        refreshPreview();
                    });
            connect(card, &TubeCAD::UI::FloatingCommandCard::selectionChipRemoved,
                    this, [this](int slotIdx, int) {
                        auto* tool = activeOffsetTool();
                        if (!tool || slotIdx != 0) return;
                        const bool prevClosed = tool->isCurrentSelectionClosedLoop();
                        tool->clearSeedEntity();
                        m_lastKnownClosed = tool->isCurrentSelectionClosedLoop();
                        syncCardUI(prevClosed != m_lastKnownClosed);
                        refreshPreview();
                    });
        }
    }
#endif
}

SketchOffsetCanvasDriver::~SketchOffsetCanvasDriver() = default;

void SketchOffsetCanvasDriver::applyTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_overlay) {
        m_overlay->darkTheme = dark;
        m_overlay->update();
    }
}

TubeCAD::App::SketchOffsetTool* SketchOffsetCanvasDriver::activeOffsetTool() const
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_sketchFab || !m_sketchFab->coordinator()) return nullptr;
    if (m_sketchFab->activeCommandId() != QLatin1String("sketch.offset")) return nullptr;
    return dynamic_cast<TubeCAD::App::SketchOffsetTool*>(m_sketchFab->coordinator()->activeTool());
#else
    return nullptr;
#endif
}

bool SketchOffsetCanvasDriver::sketch2DToQt(const Eigen::Vector2d& pt2D, QPointF& outQt) const
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!sk || !ren || !m_vtkWidget || m_vtkWidget->height() <= 0 || !pt2D.allFinite()) return false;
    const auto wp = sk->plane().toWorld3D(pt2D.x(), pt2D.y()) + sk->plane().normal() * 0.08;
    ren->SetWorldPoint(wp.x(), wp.y(), wp.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    outQt = QPointF(dp[0] / dpr, m_vtkWidget->height() - dp[1] / dpr);
    return std::isfinite(outQt.x()) && std::isfinite(outQt.y());
}

bool SketchOffsetCanvasDriver::qtToSketch2D(const QPointF& qtPos, Eigen::Vector2d& out2D) const
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!sk || !ren || !m_vtkWidget || m_vtkWidget->height() <= 0) return false;
    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    const double vx = qtPos.x() * dpr;
    const double vy = (m_vtkWidget->height() - qtPos.y()) * dpr;
    ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld(); double nw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(nw);
    ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld(); double fw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(fw);
    if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return false;
    const Eigen::Vector3d rayO(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
    const Eigen::Vector3d rayD = Eigen::Vector3d(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]) - rayO;
    if (!rayD.allFinite() || rayD.norm() <= 1e-9) return false;
    const Eigen::Vector3d unitD = rayD.normalized();
    const auto& pl = sk->plane();
    const Eigen::Vector3d pn(pl.normal().x(), pl.normal().y(), pl.normal().z());
    const Eigen::Vector3d po(pl.origin().x(), pl.origin().y(), pl.origin().z());
    const double denom = unitD.dot(pn);
    if (std::abs(denom) <= 1e-6) return false;
    const Eigen::Vector3d wp = rayO + unitD * ((po - rayO).dot(pn) / denom);
    const auto [u, v] = pl.toLocal2D(TubeCAD::Geometry::Point3(wp.x(), wp.y(), wp.z()));
    out2D = Eigen::Vector2d(u, v);
    return out2D.allFinite();
}

bool SketchOffsetCanvasDriver::hitTestArrowHandle(const QPointF& qtPos) const
{
    if (!m_hasArrowHandle) return false;
    const double tipDist = std::hypot(qtPos.x() - m_arrowTipPx.x(), qtPos.y() - m_arrowTipPx.y());
    if (tipDist <= 18.0) return true;
    return distPointToSegPx(qtPos, m_arrowStartPx, m_arrowTipPx) <= 10.0;
}

void SketchOffsetCanvasDriver::syncCardUI(bool rebindSchema)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* tool = activeOffsetTool();
    if (!tool || !m_fusionShell || !m_sketchFab || !m_sketchFab->coordinator()) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (!card) return;

    m_syncingCard = true;
    if (rebindSchema) {
        if (const auto desc = m_sketchFab->coordinator()->activeDescriptor(); desc.has_value()) {
            card->bindSchema(*desc, tool->propertySchema());
        }
    } else {
        card->syncPropertyValue(QStringLiteral("offset"), tool->distanceMm());
        card->syncPropertyValue(QStringLiteral("reverse"), tool->isReversed());
    }
    const QString chip = tool->selectionChipLabel();
    card->setSelectionChips(0, chip.isEmpty() ? QStringList{} : QStringList{chip});
    card->setPickSlotCount(0, chip.isEmpty() ? 0 : 1);
    card->setValidationSummary(tool->validate());
    card->setLiveMetric(tool->liveMetricKey(), tool->liveMetricText(), tool->liveMetricSeverity());
    m_syncingCard = false;
#else
    Q_UNUSED(rebindSchema);
#endif
}

void SketchOffsetCanvasDriver::refreshPreview()
{
    if (!m_overlay) return;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* tool = activeOffsetTool();
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!tool || !sk) {
        m_hasArrowHandle = false;
        m_overlay->hide();
        return;
    }

    const auto prev = tool->currentPreview();
    if (!prev.success) {
        m_hasArrowHandle = false;
        m_overlay->primaryPolys.clear();
        m_overlay->secondaryPolys.clear();
        m_overlay->capPolys.clear();
        m_overlay->hasArrow = false;
        m_overlay->hide();
        return;
    }

    auto projectEdges = [&](const std::vector<TubeCAD::Model::ProfileEdge2D>& edges) {
        std::vector<std::vector<QPointF>> out;
        out.reserve(edges.size());
        for (const auto& e : edges) {
            std::vector<QPointF> poly;
            if (e.kind == TubeCAD::Model::ProfileEdgeKind::Line) {
                QPointF a, b;
                if (sketch2DToQt(e.start, a) && sketch2DToQt(e.end, b)) poly = {a, b};
            } else {
                const bool full = (e.kind == TubeCAD::Model::ProfileEdgeKind::FullCircle);
                const double sweep = full ? kTwoPi
                    : (e.ccw ? ccwDelta(e.startAngle, e.endAngle) : -ccwDelta(e.endAngle, e.startAngle));
                const int steps = std::clamp(static_cast<int>(std::ceil(std::abs(sweep) * 18.0 / kPi)), 12, 72);
                poly.reserve(static_cast<size_t>(steps + 1));
                for (int i = 0; i <= steps; ++i) {
                    const double ang = e.startAngle + sweep * (static_cast<double>(i) / steps);
                    QPointF pt;
                    if (sketch2DToQt(e.center + e.radius * Eigen::Vector2d(std::cos(ang), std::sin(ang)), pt)) {
                        poly.push_back(pt);
                    }
                }
            }
            if (poly.size() >= 2) out.push_back(std::move(poly));
        }
        return out;
    };

    m_overlay->setGeometry(m_vtkWidget->rect());
    m_overlay->primaryPolys = projectEdges(prev.primaryEdges);
    m_overlay->secondaryPolys = projectEdges(prev.secondaryEdges);
    m_overlay->capPolys = projectEdges(prev.capEdges);

    // Project yellow direction/distance arrow handle (ensuring a minimum clickable 28 px visual length)
    QPointF aStart, aTip;
    const Eigen::Vector2d tip2D = prev.arrowOrigin + prev.arrowDirection * tool->distanceMm();
    if (sketch2DToQt(prev.arrowOrigin, aStart) && sketch2DToQt(tip2D, aTip)) {
        const QPointF dv = aTip - aStart;
        const double pxLen = std::hypot(dv.x(), dv.y());
        if (pxLen < 28.0 && pxLen > 1e-4) {
            aTip = aStart + dv * (28.0 / pxLen);
        }
        m_arrowStartPx = aStart;
        m_arrowTipPx = aTip;
        m_hasArrowHandle = true;
        m_overlay->hasArrow = true;
        m_overlay->arrowStart = aStart;
        m_overlay->arrowTip = aTip;
        m_overlay->arrowDragging = m_draggingArrow;
        m_overlay->distanceBadge = tool->isBidirectional()
            ? QStringLiteral("\u00B1%1 mm").arg(tool->distanceMm(), 0, 'f', 1)
            : QStringLiteral("%1 mm").arg(tool->distanceMm(), 0, 'f', 1);
    } else {
        m_hasArrowHandle = false;
        m_overlay->hasArrow = false;
    }

    m_overlay->show();
    m_overlay->raise();
    m_overlay->update();
#endif
}

bool SketchOffsetCanvasDriver::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_vtkWidget || !event) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::Resize) {
        if (m_overlay) m_overlay->setGeometry(m_vtkWidget->rect());
        refreshPreview();
        return false;
    }

    auto* tool = activeOffsetTool();
    if (!tool) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::Wheel) {
        refreshPreview();
        return false;
    }

    if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (m_draggingArrow) {
            Eigen::Vector2d pt2D;
            if (qtToSketch2D(me->position(), pt2D)) {
                double proj = (pt2D - m_dragOrigin2D).dot(m_dragUnitDir2D);
                if (proj < -0.25) {
                    m_dragUnitDir2D = -m_dragUnitDir2D;
                    tool->setReverseDirection(!tool->isReversed());
                    proj = -proj;
                }
                const double snapStep = (me->modifiers() & Qt::ShiftModifier) ? 0.1 : 0.5;
                const double dist = std::clamp(std::round(std::max(0.1, proj) / snapStep) * snapStep, 0.1, 500.0);
                tool->setDistanceMm(dist);
                syncCardUI(false);
                refreshPreview();
            }
            return true;
        }
        if (me->buttons() & (Qt::RightButton | Qt::MiddleButton)) {
            refreshPreview();
            return false;
        }
        const bool hov = hitTestArrowHandle(me->position());
        if (m_overlay && m_overlay->arrowHovered != hov) {
            m_overlay->arrowHovered = hov;
            m_overlay->update();
            if (hov) m_vtkWidget->setCursor(Qt::SizeAllCursor);
            else m_vtkWidget->unsetCursor();
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton) return false;

        if (hitTestArrowHandle(me->position())) {
            const auto prev = tool->currentPreview();
            if (prev.success && prev.arrowDirection.norm() > 1e-6) {
                m_draggingArrow = true;
                m_dragOrigin2D = prev.arrowOrigin;
                m_dragUnitDir2D = prev.arrowDirection.normalized();
                if (m_overlay) { m_overlay->arrowDragging = true; m_overlay->update(); }
                return true;
            }
        }

        // Direct canvas curve/chain pick
        const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
        const int vx = static_cast<int>(std::lround(me->position().x() * dpr));
        const int vy = static_cast<int>(std::lround((m_vtkWidget->height() - me->position().y()) * dpr));
        const int hitId = m_visualizer ? m_visualizer->findEntityAtScreenPos(vx, vy, 14.0) : -1;
        auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
        if (hitId >= 0 && sk) {
            const auto* ent = sk->entity(hitId);
            if (ent && (ent->type() == TubeCAD::Model::SketchEntityType::Line ||
                        ent->type() == TubeCAD::Model::SketchEntityType::Arc ||
                        ent->type() == TubeCAD::Model::SketchEntityType::Circle)) {
                const bool prevClosed = tool->isCurrentSelectionClosedLoop();
                tool->setSeedEntity(hitId);
                m_lastKnownClosed = tool->isCurrentSelectionClosedLoop();
                syncCardUI(prevClosed != m_lastKnownClosed);
                refreshPreview();
                emit statusMessage(QStringLiteral("Offset chain selected: %1").arg(tool->selectionChipLabel()));
                return true;
            }
        }

        // Click on empty canvas opposite side -> flip offset direction (SOLIDWORKS UX)
        const auto prev = tool->currentPreview();
        Eigen::Vector2d pt2D;
        if (prev.success && qtToSketch2D(me->position(), pt2D)) {
            if ((pt2D - prev.arrowOrigin).dot(prev.arrowDirection) < -0.5) {
                tool->flipDirection();
                syncCardUI(false);
                refreshPreview();
                emit statusMessage(QStringLiteral("Offset direction reversed."));
                return true;
            }
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton && m_draggingArrow) {
            m_draggingArrow = false;
            if (m_overlay) { m_overlay->arrowDragging = false; m_overlay->update(); }
            refreshPreview();
            return true;
        }
    }

    return QObject::eventFilter(watched, event);
}
