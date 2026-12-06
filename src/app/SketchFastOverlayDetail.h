// src/app/SketchFastOverlayDetail.h
// Internal canvas overlay widget shared between SketchFastAssistant.cpp and SketchFastOverlay.cpp.
#pragma once

#include "SketchFastAssistant.h"

#include <QPoint>
#include <QPointF>
#include <QString>
#include <QWidget>

#include <vector>

inline const QString& sketchValidNumericEditQss()
{
    static const QString s = QStringLiteral(
        "background:#0284c7; color:white; border:1px solid #bae6fd; border-radius:4px; padding:2px 5px; font-weight:800; font-size:11px;");
    return s;
}

inline const QString& sketchInvalidNumericEditQss()
{
    static const QString s = QStringLiteral(
        "background:#7f1d1d; color:#fecaca; border:1.8px solid #ef4444; border-radius:4px; padding:2px 5px; font-weight:800; font-size:11px;");
    return s;
}

class SketchCanvasHudOverlay : public QWidget
{
public:
    explicit SketchCanvasHudOverlay(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("SketchCanvasHudOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        hide();
    }

    bool hasSketchOrigin = false;
    bool darkViewport = false;
    QPointF originCenterPx{0.0, 0.0};
    QPointF originXTipPx{48.0, 0.0};
    QPointF originYTipPx{0.0, -38.0};

    std::vector<SketchFastAssistant::CommittedRelationBadge> committedBadges;
    bool showCommittedBadges = true;

    bool hasWakeLine = false;
    QPoint wakeStart;
    QPoint wakeEnd;

    bool hasCenterRect = false;
    QPoint rectCenter;
    QPoint rectCorner;

    std::vector<QPoint> threePtCorners;

    std::vector<QPoint> trail;
    bool trailIsExtend = false;

    bool hasActiveDrawingOverlay() const noexcept
    {
        return hasSketchOrigin || hasWakeLine || hasCenterRect || !threePtCorners.empty() || trail.size() >= 2;
    }

    void clearTransientOverlays()
    {
        hasWakeLine = false;
        hasCenterRect = false;
        threePtCorners.clear();
        trail.clear();
        trailIsExtend = false;
    }

protected:
    void paintEvent(QPaintEvent* event) override;
};
