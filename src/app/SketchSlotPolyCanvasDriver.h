/**
 * @file SketchSlotPolyCanvasDriver.h
 * @brief SOLIDWORKS-style interactive 2D canvas click-to-draw state machine & rubberband preview for Slot & Polygon
 */

#pragma once

#include <Eigen/Core>
#include <QObject>
#include <QPoint>
#include <QPointer>

#include <functional>
#include <vector>

class QWidget;

namespace TubeCAD::Model {
class Sketch;
}

class SketchSlotPolyCanvasDriver : public QObject
{
    Q_OBJECT

public:
    enum class Mode {
        None,
        Slot,    // 3-click Straight Slot: P1 -> P2 -> Width
        Polygon  // 2-click Regular Polygon: Center -> Rim & Rotation
    };

    struct SlotLiveMetrics {
        double cx = 0.0;
        double cy = 0.0;
        double length = 40.0;
        double width = 12.0;
        double angleDeg = 0.0;
    };

    struct PolygonLiveMetrics {
        double cx = 0.0;
        double cy = 0.0;
        double diameter = 20.0;
        int sides = 6;
        bool inscribed = true;
        double rotDeg = 0.0;
    };

    explicit SketchSlotPolyCanvasDriver(QObject* parent = nullptr);
    ~SketchSlotPolyCanvasDriver() override;

    void beginTool(Mode mode);
    void reset();
    void cancelCurrentSequence();

    Mode mode() const noexcept { return m_mode; }
    int stepIndex() const noexcept { return m_step; }
    bool isActive() const noexcept { return m_mode != Mode::None; }

    void setPolygonConfig(int sides, bool inscribed);
    int polygonSides() const noexcept { return m_polySides; }
    bool isPolygonInscribed() const noexcept { return m_polyInscribed; }

    /**
     * @brief Advances click sequence in 2D sketch coordinates; returns true when geometry is committed into sketch.
     */
    bool handleCanvasClick(TubeCAD::Model::Sketch& sketch, const Eigen::Vector2d& pt2D);
    void updateHoverPoint(const Eigen::Vector2d& pt2D);

    std::vector<Eigen::Vector2d> previewPolyline2D() const;
    std::vector<Eigen::Vector2d> previewConstructionGuide2D() const;

    SlotLiveMetrics currentSlotMetrics() const;
    PolygonLiveMetrics currentPolygonMetrics() const;

    void attachPreviewViewport(QWidget* viewportParent);
    void refreshScreenOverlay(const std::function<bool(const Eigen::Vector2d&, QPoint&)>& sketch2DToScreen);
    void clearScreenOverlay();

private:
    Mode m_mode = Mode::None;
    int m_step = 0;
    Eigen::Vector2d m_p1 = Eigen::Vector2d::Zero();
    Eigen::Vector2d m_p2 = Eigen::Vector2d(40.0, 0.0);
    Eigen::Vector2d m_cur = Eigen::Vector2d::Zero();
    int m_polySides = 6;
    bool m_polyInscribed = true;
    double m_defaultSlotWidth = 12.0;
    QPointer<QWidget> m_overlayWidget;
};
