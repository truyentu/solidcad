/**
 * @file SketchSlotPolyCanvasDriver.cpp
 * @brief Implements SOLIDWORKS 3-click Straight Slot & 2-click Polygon canvas drawing + live HUD rubberband
 */

#include "SketchSlotPolyCanvasDriver.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchWave2Ops.h>

#include <QPainter>
#include <QPolygon>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

class SlotPolyHudWidget : public QWidget
{
public:
    explicit SlotPolyHudWidget(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("swSlotPolyCanvasOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        hide();
    }

    std::vector<QPoint> mainLoopPx;
    std::vector<QPoint> guideLoopPx;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        if (guideLoopPx.size() >= 2) {
            p.setPen(QPen(QColor(245, 158, 11, 215), 1.4, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            for (size_t i = 1; i < guideLoopPx.size(); ++i) {
                p.drawLine(guideLoopPx[i - 1], guideLoopPx[i]);
            }
        }

        if (mainLoopPx.size() == 2) {
            p.setPen(QPen(QColor(2, 132, 199, 240), 2.2));
            p.drawLine(mainLoopPx[0], mainLoopPx[1]);
        } else if (mainLoopPx.size() >= 3) {
            QPolygon poly;
            for (const QPoint& pt : mainLoopPx) poly << pt;
            p.setPen(QPen(QColor(2, 132, 199, 242), 2.2));
            p.setBrush(QColor(56, 189, 248, 38));
            p.drawPolygon(poly);
        }
    }
};

double pointToInfiniteLineDist(const Eigen::Vector2d& pt,
                               const Eigen::Vector2d& a,
                               const Eigen::Vector2d& b)
{
    const Eigen::Vector2d ab = b - a;
    const double len = ab.norm();
    if (len <= 1e-6) return (pt - a).norm();
    const Eigen::Vector2d n(-ab.y() / len, ab.x() / len);
    return std::abs((pt - a).dot(n));
}

} // namespace

SketchSlotPolyCanvasDriver::SketchSlotPolyCanvasDriver(QObject* parent)
    : QObject(parent)
{
}

SketchSlotPolyCanvasDriver::~SketchSlotPolyCanvasDriver()
{
    if (m_overlayWidget) m_overlayWidget->deleteLater();
}

void SketchSlotPolyCanvasDriver::beginTool(Mode mode)
{
    m_mode = mode;
    m_step = 0;
    clearScreenOverlay();
}

void SketchSlotPolyCanvasDriver::reset()
{
    m_mode = Mode::None;
    m_step = 0;
    clearScreenOverlay();
}

void SketchSlotPolyCanvasDriver::cancelCurrentSequence()
{
    m_step = 0;
    clearScreenOverlay();
}

void SketchSlotPolyCanvasDriver::setPolygonConfig(int sides, bool inscribed)
{
    m_polySides = std::clamp(sides, 3, 40);
    m_polyInscribed = inscribed;
}

void SketchSlotPolyCanvasDriver::updateHoverPoint(const Eigen::Vector2d& pt2D)
{
    if (!pt2D.allFinite()) return;
    m_cur = pt2D;
}

bool SketchSlotPolyCanvasDriver::handleCanvasClick(
    TubeCAD::Model::Sketch& sketch, const Eigen::Vector2d& pt2D)
{
    if (m_mode == Mode::None || !pt2D.allFinite()) return false;
    m_cur = pt2D;

    if (m_mode == Mode::Slot) {
        if (m_step == 0) {
            m_p1 = pt2D;
            m_step = 1;
            return false;
        }
        if (m_step == 1) {
            if ((pt2D - m_p1).norm() < 0.5) return false;
            m_p2 = pt2D;
            m_step = 2;
            return false;
        }
        const double rawHalfW = pointToInfiniteLineDist(pt2D, m_p1, m_p2);
        const double width = std::clamp(rawHalfW > 0.25 ? (2.0 * rawHalfW) : m_defaultSlotWidth, 0.5, 500.0);
        m_defaultSlotWidth = width;
        const auto res = TubeCAD::Model::SketchFabOps::addSlot(
            sketch, m_p1.x(), m_p1.y(), m_p2.x(), m_p2.y(), width);
        m_step = 0;
        clearScreenOverlay();
        return res.success;
    }

    if (m_mode == Mode::Polygon) {
        if (m_step == 0) {
            m_p1 = pt2D;
            m_step = 1;
            return false;
        }
        const Eigen::Vector2d d = pt2D - m_p1;
        const double r = d.norm();
        if (r < 0.5) return false;
        const double rotDeg = std::atan2(d.y(), d.x()) * 180.0 / kPi;
        const double diameter = std::clamp(2.0 * r, 1.0, 4000.0);
        const auto res = TubeCAD::Model::SketchWave2Ops::addPolygonWithCircleMode(
            sketch, m_p1.x(), m_p1.y(), diameter, m_polySides, m_polyInscribed, rotDeg);
        m_step = 0;
        clearScreenOverlay();
        return res.success;
    }

    return false;
}

std::vector<Eigen::Vector2d> SketchSlotPolyCanvasDriver::previewPolyline2D() const
{
    std::vector<Eigen::Vector2d> pts;
    if (m_mode == Mode::Slot) {
        if (m_step == 1) {
            pts.push_back(m_p1);
            pts.push_back(m_cur);
        } else if (m_step == 2) {
            const Eigen::Vector2d axis = m_p2 - m_p1;
            const double len = axis.norm();
            if (len > 1e-4) {
                const Eigen::Vector2d u = axis / len;
                const Eigen::Vector2d n(-u.y(), u.x());
                const double r = std::max(0.5, pointToInfiniteLineDist(m_cur, m_p1, m_p2));
                const double baseAng = std::atan2(n.y(), n.x());
                constexpr int kArcSegs = 12;
                pts.reserve(2 * (kArcSegs + 1) + 1);
                for (int i = 0; i <= kArcSegs; ++i) {
                    const double a = baseAng - kPi * (static_cast<double>(i) / kArcSegs);
                    pts.emplace_back(m_p2.x() + r * std::cos(a), m_p2.y() + r * std::sin(a));
                }
                for (int i = 0; i <= kArcSegs; ++i) {
                    const double a = (baseAng - kPi) - kPi * (static_cast<double>(i) / kArcSegs);
                    pts.emplace_back(m_p1.x() + r * std::cos(a), m_p1.y() + r * std::sin(a));
                }
            }
        }
    } else if (m_mode == Mode::Polygon && m_step == 1) {
        const Eigen::Vector2d d = m_cur - m_p1;
        const double rInput = d.norm();
        if (rInput > 0.25) {
            const double baseRot = std::atan2(d.y(), d.x());
            const double vertexR = m_polyInscribed
                ? (rInput / std::cos(kPi / static_cast<double>(m_polySides)))
                : rInput;
            pts.reserve(static_cast<size_t>(m_polySides));
            for (int i = 0; i < m_polySides; ++i) {
                const double ang = baseRot + (2.0 * kPi * i) / static_cast<double>(m_polySides)
                                   + (m_polyInscribed ? (kPi / static_cast<double>(m_polySides)) : 0.0);
                pts.emplace_back(m_p1.x() + vertexR * std::cos(ang),
                                 m_p1.y() + vertexR * std::sin(ang));
            }
        }
    }
    return pts;
}

std::vector<Eigen::Vector2d> SketchSlotPolyCanvasDriver::previewConstructionGuide2D() const
{
    std::vector<Eigen::Vector2d> guide;
    if (m_mode == Mode::Slot && m_step >= 1) {
        guide.push_back(m_p1);
        guide.push_back(m_step == 1 ? m_cur : m_p2);
    } else if (m_mode == Mode::Polygon && m_step == 1) {
        const double r = (m_cur - m_p1).norm();
        if (r > 0.25) {
            constexpr int kSegs = 32;
            guide.reserve(kSegs + 1);
            for (int i = 0; i <= kSegs; ++i) {
                const double a = (2.0 * kPi * i) / kSegs;
                guide.emplace_back(m_p1.x() + r * std::cos(a), m_p1.y() + r * std::sin(a));
            }
        }
    }
    return guide;
}

SketchSlotPolyCanvasDriver::SlotLiveMetrics SketchSlotPolyCanvasDriver::currentSlotMetrics() const
{
    SlotLiveMetrics m;
    if (m_step == 0) {
        m.cx = m_cur.x();
        m.cy = m_cur.y();
        m.width = m_defaultSlotWidth;
        return m;
    }
    const Eigen::Vector2d endPt = (m_step == 1) ? m_cur : m_p2;
    const Eigen::Vector2d mid = 0.5 * (m_p1 + endPt);
    const Eigen::Vector2d diff = endPt - m_p1;
    m.cx = mid.x();
    m.cy = mid.y();
    m.length = std::max(1.0, diff.norm());
    m.angleDeg = (diff.norm() > 1e-4) ? (std::atan2(diff.y(), diff.x()) * 180.0 / kPi) : 0.0;
    m.width = (m_step == 2)
        ? std::clamp(2.0 * std::max(0.25, pointToInfiniteLineDist(m_cur, m_p1, m_p2)), 0.5, 500.0)
        : m_defaultSlotWidth;
    return m;
}

SketchSlotPolyCanvasDriver::PolygonLiveMetrics SketchSlotPolyCanvasDriver::currentPolygonMetrics() const
{
    PolygonLiveMetrics m;
    m.sides = m_polySides;
    m.inscribed = m_polyInscribed;
    if (m_step == 0) {
        m.cx = m_cur.x();
        m.cy = m_cur.y();
        return m;
    }
    const Eigen::Vector2d d = m_cur - m_p1;
    m.cx = m_p1.x();
    m.cy = m_p1.y();
    m.diameter = std::clamp(2.0 * std::max(0.5, d.norm()), 1.0, 4000.0);
    m.rotDeg = (d.norm() > 1e-4) ? (std::atan2(d.y(), d.x()) * 180.0 / kPi) : 0.0;
    return m;
}

void SketchSlotPolyCanvasDriver::attachPreviewViewport(QWidget* viewportParent)
{
    if (!viewportParent) return;
    if (m_overlayWidget && m_overlayWidget->parentWidget() == viewportParent) return;
    if (m_overlayWidget) m_overlayWidget->deleteLater();
    m_overlayWidget = new SlotPolyHudWidget(viewportParent);
}

void SketchSlotPolyCanvasDriver::refreshScreenOverlay(
    const std::function<bool(const Eigen::Vector2d&, QPoint&)>& sketch2DToScreen)
{
    auto* hud = static_cast<SlotPolyHudWidget*>(m_overlayWidget.data());
    if (!hud || !hud->parentWidget() || !sketch2DToScreen) return;

    hud->mainLoopPx.clear();
    hud->guideLoopPx.clear();
    for (const auto& pt : previewPolyline2D()) {
        QPoint sp;
        if (sketch2DToScreen(pt, sp)) hud->mainLoopPx.push_back(sp);
    }
    for (const auto& pt : previewConstructionGuide2D()) {
        QPoint sp;
        if (sketch2DToScreen(pt, sp)) hud->guideLoopPx.push_back(sp);
    }

    if (hud->mainLoopPx.empty() && hud->guideLoopPx.empty()) {
        hud->hide();
        return;
    }
    hud->setGeometry(hud->parentWidget()->rect());
    hud->show();
    hud->raise();
    hud->update();
}

void SketchSlotPolyCanvasDriver::clearScreenOverlay()
{
    if (auto* hud = static_cast<SlotPolyHudWidget*>(m_overlayWidget.data())) {
        hud->mainLoopPx.clear();
        hud->guideLoopPx.clear();
        hud->hide();
    }
}
