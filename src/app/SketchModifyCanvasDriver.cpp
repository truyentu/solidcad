// src/app/SketchModifyCanvasDriver.cpp
// Direct Canvas Pick + Live Yellow Preview for Fillet 2D, Chamfer 2D, Mirror 2D & Pattern 2D (clickable Skip dots).
#include "SketchModifyCanvasDriver.h"

#include "FusionShellController.h"
#include "SketchFabController.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <sketch/SketchWave2Tools.h>
#endif

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

bool sharedCornerVertex(const TubeCAD::Model::SketchLine* l1,
                        const TubeCAD::Model::SketchLine* l2,
                        Eigen::Vector2d& outCorner,
                        Eigen::Vector2d& outOther1,
                        Eigen::Vector2d& outOther2)
{
    if (!l1 || !l2 || l1 == l2 || l1->isConstruction() || l2->isConstruction()) return false;
    if (!l1->startPoint() || !l1->endPoint() || !l2->startPoint() || !l2->endPoint()) return false;
    const Eigen::Vector2d a0(l1->startPoint()->x(), l1->startPoint()->y());
    const Eigen::Vector2d a1(l1->endPoint()->x(), l1->endPoint()->y());
    const Eigen::Vector2d b0(l2->startPoint()->x(), l2->startPoint()->y());
    const Eigen::Vector2d b1(l2->endPoint()->x(), l2->endPoint()->y());
    const Eigen::Vector2d cands[4][4] = {
        {a0, a1, b0, b1}, {a0, a1, b1, b0}, {a1, a0, b0, b1}, {a1, a0, b1, b0}
    };
    for (const auto& pr : cands) {
        if ((pr[0] - pr[2]).norm() <= 1e-3) {
            const Eigen::Vector2d v1 = pr[1] - pr[0], v2 = pr[3] - pr[0];
            if (v1.norm() > 1e-4 && v2.norm() > 1e-4) {
                const Eigen::Vector2d t1 = v1.normalized(), t2 = v2.normalized();
                if (std::abs(t1.x() * t2.y() - t1.y() * t2.x()) > 1e-4) {
                    outCorner = pr[0]; outOther1 = pr[1]; outOther2 = pr[3];
                    return true;
                }
            }
        }
    }
    return false;
}

Eigen::Vector2d reflectPoint(const Eigen::Vector2d& p, const Eigen::Vector2d& a, const Eigen::Vector2d& u)
{
    return a + 2.0 * (p - a).dot(u) * u - (p - a);
}

Eigen::Vector2d rotateAround(const Eigen::Vector2d& p, const Eigen::Vector2d& c, double rad)
{
    const Eigen::Vector2d d = p - c;
    const double cs = std::cos(rad), sn = std::sin(rad);
    return {c.x() + d.x() * cs - d.y() * sn, c.y() + d.x() * sn + d.y() * cs};
}

} // namespace

class SketchModifyCanvasDriver::ModifyPreviewOverlay final : public QWidget
{
public:
    explicit ModifyPreviewOverlay(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("SketchModifyPreviewOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        if (parent) setGeometry(parent->rect());
        hide();
    }

    bool darkTheme = false;
    std::vector<std::vector<QPointF>> yellowPolys;
    std::vector<QPointF> virtualSharps;
    std::vector<SkipDotHandle> skipDots;

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (yellowPolys.empty() && virtualSharps.empty() && skipDots.empty()) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QColor yellowCol = darkTheme ? QColor(250, 204, 21, 240) : QColor(217, 119, 6, 240);
        p.setPen(QPen(yellowCol, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        for (const auto& poly : yellowPolys) {
            if (poly.size() < 2) continue;
            QPainterPath path(poly.front());
            for (size_t i = 1; i < poly.size(); ++i) path.lineTo(poly[i]);
            p.drawPath(path);
        }

        // Virtual Sharp orange markers
        p.setPen(QPen(QColor(249, 115, 22, 235), 1.6));
        for (const QPointF& vs : virtualSharps) {
            p.drawLine(vs + QPointF(-5, -5), vs + QPointF(5, 5));
            p.drawLine(vs + QPointF(5, -5), vs + QPointF(-5, 5));
        }

        // Pattern Skip dots (amber = active instance; crimson with X = skipped!)
        for (const auto& dot : skipDots) {
            const QColor col = dot.skipped ? QColor(239, 68, 68, 245) : QColor(245, 158, 11, 240);
            p.setPen(QPen(darkTheme ? QColor(15, 23, 42) : QColor(255, 255, 255), 1.5));
            p.setBrush(col);
            p.drawEllipse(dot.screenPos, 6.0, 6.0);
            if (dot.skipped) {
                p.setPen(QPen(Qt::white, 1.5));
                p.drawLine(dot.screenPos + QPointF(-3, -3), dot.screenPos + QPointF(3, 3));
                p.drawLine(dot.screenPos + QPointF(3, -3), dot.screenPos + QPointF(-3, 3));
            }
        }
    }
};

SketchModifyCanvasDriver::SketchModifyCanvasDriver(VTKViewerWidget* vtkWidget,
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
        m_overlay = new ModifyPreviewOverlay(m_vtkWidget);
    }
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_sketchFab && m_sketchFab->coordinator()) {
        connect(m_sketchFab->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                this, [this](const QString& cmdId) {
                    if (isManagedCommand(cmdId)) refreshPreview();
                    else if (m_overlay) { m_skipDots.clear(); m_overlay->hide(); }
                });
        connect(m_sketchFab, &SketchFabController::sketchGeometryUpdated,
                this, &SketchModifyCanvasDriver::refreshPreview);
    }
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged,
                    this, [this](const QString&, const QVariant&) { refreshPreview(); });
        }
    }
#endif
}

SketchModifyCanvasDriver::~SketchModifyCanvasDriver() = default;

void SketchModifyCanvasDriver::applyTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_overlay) { m_overlay->darkTheme = dark; m_overlay->update(); }
}

bool SketchModifyCanvasDriver::isManagedCommand(const QString& cmdId) const
{
    return cmdId == QLatin1String("sketch.fillet_2d") ||
           cmdId == QLatin1String("sketch.chamfer_2d") ||
           cmdId == QLatin1String("sketch.mirror_2d") ||
           cmdId == QLatin1String("sketch.pattern_2d");
}

std::vector<std::pair<int, int>> SketchModifyCanvasDriver::findAllLineCorners(const TubeCAD::Model::Sketch& sk)
{
    std::vector<std::pair<int, int>> corners;
    const auto lines = sk.lines();
    for (size_t i = 0; i < lines.size(); ++i) {
        for (size_t j = i + 1; j < lines.size(); ++j) {
            Eigen::Vector2d c, o1, o2;
            if (sharedCornerVertex(lines[i], lines[j], c, o1, o2)) {
                corners.emplace_back(lines[i]->id(), lines[j]->id());
            }
        }
    }
    return corners;
}

int SketchModifyCanvasDriver::findCornerNear2D(const TubeCAD::Model::Sketch& sk,
                                               const std::vector<std::pair<int, int>>& corners,
                                               const Eigen::Vector2d& pt2D,
                                               double tolMm,
                                               Eigen::Vector2d* outVertex)
{
    int bestIdx = -1;
    double bestDist = tolMm;
    for (size_t i = 0; i < corners.size(); ++i) {
        Eigen::Vector2d c, o1, o2;
        auto* l1 = dynamic_cast<const TubeCAD::Model::SketchLine*>(sk.entity(corners[i].first));
        auto* l2 = dynamic_cast<const TubeCAD::Model::SketchLine*>(sk.entity(corners[i].second));
        if (!sharedCornerVertex(l1, l2, c, o1, o2)) continue;
        const double d = (pt2D - c).norm();
        if (d < bestDist) {
            bestDist = d;
            bestIdx = static_cast<int>(i);
            if (outVertex) *outVertex = c;
        }
    }
    return bestIdx;
}

QString SketchModifyCanvasDriver::formatSkippedSet(const std::set<int>& skipped)
{
    QStringList parts;
    for (int idx : skipped) {
        if (idx > 0) parts << QString::number(idx);
    }
    return parts.join(QStringLiteral(", "));
}

std::set<int> SketchModifyCanvasDriver::toggleSkipInstance(const std::set<int>& current, int flatIndex)
{
    std::set<int> out = current;
    if (flatIndex <= 0) return out;
    if (auto it = out.find(flatIndex); it != out.end()) out.erase(it);
    else out.insert(flatIndex);
    return out;
}

bool SketchModifyCanvasDriver::sketch2DToQt(const Eigen::Vector2d& pt2D, QPointF& outQt) const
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

bool SketchModifyCanvasDriver::qtToSketch2D(const QPointF& qtPos, Eigen::Vector2d& out2D) const
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!sk || !ren || !m_vtkWidget || m_vtkWidget->height() <= 0) return false;
    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    const double vx = qtPos.x() * dpr, vy = (m_vtkWidget->height() - qtPos.y()) * dpr;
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

void SketchModifyCanvasDriver::syncCardValidation()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_fusionShell || !m_sketchFab || !m_sketchFab->coordinator()) return;
    auto* tool = m_sketchFab->coordinator()->activeTool();
    auto* card = m_fusionShell->floatingCommandCard();
    if (!tool || !card) return;
    card->setValidationSummary(tool->validate());
    if (auto* m = dynamic_cast<const TubeCAD::App::ISketchToolMetrics*>(tool)) {
        card->setLiveMetric(m->liveMetricKey(), m->liveMetricText(), m->liveMetricSeverity());
    }
#endif
}

void SketchModifyCanvasDriver::appendYellowPoly(std::vector<QPointF> poly)
{
    if (m_overlay && poly.size() >= 2) m_overlay->yellowPolys.push_back(std::move(poly));
}

void SketchModifyCanvasDriver::appendVirtualSharp(const QPointF& pt)
{
    if (m_overlay) m_overlay->virtualSharps.push_back(pt);
}

void SketchModifyCanvasDriver::syncSkipDotsToOverlay()
{
    if (m_overlay) m_overlay->skipDots = m_skipDots;
}

// buildFilletChamferPreview, buildMirrorPreview & buildPatternPreview -> SketchModifyPreviewBuilders.cpp

void SketchModifyCanvasDriver::refreshPreview()
{
    if (!m_overlay) return;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk || !m_sketchFab || !isManagedCommand(m_sketchFab->activeCommandId())) {
        m_skipDots.clear();
        m_overlay->hide();
        return;
    }

    m_overlay->setGeometry(m_vtkWidget->rect());
    m_overlay->yellowPolys.clear();
    m_overlay->virtualSharps.clear();
    m_overlay->skipDots.clear();
    m_skipDots.clear();

    const QString cmd = m_sketchFab->activeCommandId();
    if (cmd == QLatin1String("sketch.fillet_2d") || cmd == QLatin1String("sketch.chamfer_2d")) buildFilletChamferPreview(*sk);
    else if (cmd == QLatin1String("sketch.mirror_2d")) buildMirrorPreview(*sk);
    else if (cmd == QLatin1String("sketch.pattern_2d")) buildPatternPreview(*sk);

    if (!m_overlay->yellowPolys.empty() || !m_overlay->virtualSharps.empty() || !m_overlay->skipDots.empty()) {
        m_overlay->show(); m_overlay->raise(); m_overlay->update();
    } else {
        m_overlay->hide();
    }
#endif
}

bool SketchModifyCanvasDriver::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_vtkWidget || !event) return QObject::eventFilter(watched, event);
    if (event->type() == QEvent::Resize || event->type() == QEvent::Wheel) { refreshPreview(); return false; }

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_sketchFab || !isManagedCommand(m_sketchFab->activeCommandId())) return QObject::eventFilter(watched, event);
    if (event->type() != QEvent::MouseButtonPress) return QObject::eventFilter(watched, event);
    auto* me = static_cast<QMouseEvent*>(event);
    if (me->button() != Qt::LeftButton) return false;

    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) return false;
    const QString cmd = m_sketchFab->activeCommandId();
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(me->position(), pt2D)) return false;

    if (cmd == QLatin1String("sketch.fillet_2d") || cmd == QLatin1String("sketch.chamfer_2d")) {
        auto* tool = dynamic_cast<TubeCAD::App::SketchFilletChamfer2DTool*>(m_sketchFab->coordinator()->activeTool());
        if (!tool) return false;
        const auto allCorners = findAllLineCorners(*sk);
        const int idx = findCornerNear2D(*sk, allCorners, pt2D, 8.0);
        if (idx >= 0) {
            auto picked = tool->pickedCorners();
            const auto target = allCorners[static_cast<size_t>(idx)];
            auto it = std::find(picked.begin(), picked.end(), target);
            if (it != picked.end()) picked.erase(it);
            else picked.push_back(target);
            tool->setPickedCorners(std::move(picked));
            syncCardValidation();
            refreshPreview();
            emit statusMessage(QStringLiteral("%1: %2 corner(s) selected.")
                .arg(tool->isChamfer() ? QStringLiteral("Chamfer 2D") : QStringLiteral("Fillet 2D"))
                .arg(tool->pickedCorners().size()));
            return true;
        }
    } else if (cmd == QLatin1String("sketch.mirror_2d")) {
        const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
        const int vx = static_cast<int>(std::lround(me->position().x() * dpr));
        const int vy = static_cast<int>(std::lround((m_vtkWidget->height() - me->position().y()) * dpr));
        const int hitId = m_visualizer ? m_visualizer->findEntityAtScreenPos(vx, vy, 14.0) : -1;
        if (hitId >= 0) {
            const auto* ent = sk->entity(hitId);
            if (ent && ent->type() == TubeCAD::Model::SketchEntityType::Line &&
                (ent->isConstruction() || (me->modifiers() & Qt::ShiftModifier))) {
                m_sketchFab->coordinator()->handlePropertyChanged(QStringLiteral("axisLineId"), hitId);
                if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
                    card->syncPropertyValue(QStringLiteral("axisLineId"), hitId);
                }
                emit statusMessage(QStringLiteral("Mirror axis set to Line #%1").arg(hitId));
            } else if (m_visualizer) {
                m_visualizer->toggleSelection(hitId);
                if (auto st = m_sketchFab->sketchToolState()) st->selectedEntityIds = m_visualizer->selectedEntityIds();
            }
            syncCardValidation();
            refreshPreview();
            return true;
        }
    } else if (cmd == QLatin1String("sketch.pattern_2d")) {
        auto* tool = dynamic_cast<TubeCAD::App::SketchPattern2DTool*>(m_sketchFab->coordinator()->activeTool());
        if (!tool) return false;
        // Clickable amber/red Skip dots
        for (const auto& dot : m_skipDots) {
            if (std::hypot(me->position().x() - dot.screenPos.x(), me->position().y() - dot.screenPos.y()) <= 11.0) {
                const auto curVec = tool->currentSkippedIndices();
                const auto nextSet = toggleSkipInstance(std::set<int>(curVec.begin(), curVec.end()), dot.flatIndex);
                const QString expr = formatSkippedSet(nextSet);
                m_sketchFab->coordinator()->handlePropertyChanged(QStringLiteral("skipIdx"), expr.isEmpty() ? QStringLiteral("0") : expr);
                if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
                    card->syncPropertyValue(QStringLiteral("skipIdx"), expr.isEmpty() ? QStringLiteral("0") : expr);
                }
                syncCardValidation();
                refreshPreview();
                emit statusMessage(QStringLiteral("Pattern skip instances: %1").arg(expr.isEmpty() ? QStringLiteral("None") : expr));
                return true;
            }
        }
        // In Circular mode, Shift+Click sets pattern center directly from canvas
        if (tool->mode() == 1 && (me->modifiers() & Qt::ShiftModifier)) {
            m_sketchFab->coordinator()->handlePropertyChanged(QStringLiteral("cx"), pt2D.x());
            m_sketchFab->coordinator()->handlePropertyChanged(QStringLiteral("cy"), pt2D.y());
            if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
                card->syncPropertyValue(QStringLiteral("cx"), pt2D.x());
                card->syncPropertyValue(QStringLiteral("cy"), pt2D.y());
            }
            syncCardValidation();
            refreshPreview();
            return true;
        }
    }
#endif
    return QObject::eventFilter(watched, event);
}
