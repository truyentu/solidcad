/**
 * @file CenterlineVisualizerPool.cpp
 * @brief Implementation of CenterlineVisualizerPool
 */

#include "CenterlineVisualizerPool.h"
#include "CenterlineVisualizer.h"
#include "../core/occt/RollCageProject.h"

#include <vtkRenderer.h>

CenterlineVisualizerPool::CenterlineVisualizerPool(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

CenterlineVisualizerPool::~CenterlineVisualizerPool()
{
    clear();
}

CenterlineVisualizer* CenterlineVisualizerPool::getVisualizer(int tubeId)
{
    if (m_visualizers.contains(tubeId)) {
        return m_visualizers[tubeId];
    }
    return createVisualizer(tubeId);
}

CenterlineVisualizer* CenterlineVisualizerPool::createVisualizer(int tubeId)
{
    CenterlineVisualizer* vis = new CenterlineVisualizer(this);
    vis->setRenderer(m_renderer);

    // Connect signals with tube ID context
    connect(vis, &CenterlineVisualizer::pointClicked, this,
            [this, tubeId](int pointIndex) {
                emit pointClicked(tubeId, pointIndex);
            });

    connect(vis, &CenterlineVisualizer::pointHovered, this,
            [this, tubeId](int pointIndex) {
                emit pointHovered(tubeId, pointIndex);
            });

    m_visualizers[tubeId] = vis;
    return vis;
}

void CenterlineVisualizerPool::setCenterline(int tubeId, TubeCenterline* centerline)
{
    CenterlineVisualizer* vis = getVisualizer(tubeId);
    vis->setCenterline(centerline);
    vis->update();
}

void CenterlineVisualizerPool::removeVisualizer(int tubeId)
{
    if (m_visualizers.contains(tubeId)) {
        CenterlineVisualizer* vis = m_visualizers.take(tubeId);
        vis->setVisible(false);
        delete vis;
    }
}

bool CenterlineVisualizerPool::hasVisualizer(int tubeId) const
{
    return m_visualizers.contains(tubeId);
}

void CenterlineVisualizerPool::applyStyle(int tubeId, CenterlineStyle style)
{
    if (!m_visualizers.contains(tubeId)) return;
    applyColorScheme(m_visualizers[tubeId], style);
}

void CenterlineVisualizerPool::applyStateStyle(int tubeId, TubeState state)
{
    CenterlineStyle style;

    switch (state) {
        case TubeState::DRAWING:
            style = (tubeId == m_activeTubeId) ? CenterlineStyle::ACTIVE : CenterlineStyle::DIMMED;
            break;
        case TubeState::FINISHED:
            style = CenterlineStyle::FINISHED;
            break;
        case TubeState::BUILT:
        case TubeState::TRIMMED:
            style = CenterlineStyle::HIDDEN;
            break;
        default:
            style = CenterlineStyle::DIMMED;
            break;
    }

    applyStyle(tubeId, style);
}

void CenterlineVisualizerPool::setActiveTube(int tubeId)
{
    int previousActive = m_activeTubeId;
    m_activeTubeId = tubeId;

    // Update previous active tube style
    if (previousActive >= 0 && m_visualizers.contains(previousActive)) {
        applyStyle(previousActive, CenterlineStyle::DIMMED);
    }

    // Update new active tube style
    if (tubeId >= 0 && m_visualizers.contains(tubeId)) {
        applyStyle(tubeId, CenterlineStyle::ACTIVE);
    }
}

void CenterlineVisualizerPool::setTubeVisible(int tubeId, bool visible)
{
    if (m_visualizers.contains(tubeId)) {
        m_visualizers[tubeId]->setVisible(visible);
    }
}

void CenterlineVisualizerPool::updateVisibilityFromStates(const QMap<int, TubeState>& tubeStates)
{
    for (auto it = tubeStates.begin(); it != tubeStates.end(); ++it) {
        int tubeId = it.key();
        TubeState state = it.value();

        if (!m_visualizers.contains(tubeId)) continue;

        // DRAWING and FINISHED tubes show centerline
        // BUILT and TRIMMED tubes hide centerline (solid geometry shown instead)
        bool visible = (state == TubeState::DRAWING || state == TubeState::FINISHED);
        m_visualizers[tubeId]->setVisible(visible);

        if (visible) {
            applyStateStyle(tubeId, state);
        }
    }
}

void CenterlineVisualizerPool::updateAll()
{
    for (auto it = m_visualizers.begin(); it != m_visualizers.end(); ++it) {
        it.value()->update();
    }
}

void CenterlineVisualizerPool::clear()
{
    for (auto it = m_visualizers.begin(); it != m_visualizers.end(); ++it) {
        it.value()->setVisible(false);
        delete it.value();
    }
    m_visualizers.clear();
    m_activeTubeId = -1;
}

QList<int> CenterlineVisualizerPool::tubeIds() const
{
    return m_visualizers.keys();
}

void CenterlineVisualizerPool::applyColorScheme(CenterlineVisualizer* vis, CenterlineStyle style)
{
    if (!vis) return;

    switch (style) {
        case CenterlineStyle::ACTIVE:
            // Blue/Green - editable, bright
            vis->setAnchorColor(1.0, 0.0, 0.0);       // Red anchor
            vis->setFixedColor(0.0, 0.4, 0.8);        // Blue
            vis->setFlexibleColor(0.0, 0.8, 0.0);     // Green
            vis->setTangentColor(1.0, 0.65, 0.0);     // Orange
            vis->setPointSize(3.0);
            vis->setLineWidth(2.0);
            vis->setVisible(true);
            break;

        case CenterlineStyle::FINISHED:
            // Gray - not editable but visible
            vis->setAnchorColor(0.5, 0.5, 0.5);
            vis->setFixedColor(0.5, 0.5, 0.5);
            vis->setFlexibleColor(0.5, 0.5, 0.5);
            vis->setTangentColor(0.5, 0.5, 0.5);
            vis->setPointSize(2.0);
            vis->setLineWidth(1.5);
            vis->setVisible(true);
            break;

        case CenterlineStyle::SELECTED:
            // Yellow/Orange - highlighted
            vis->setAnchorColor(1.0, 0.78, 0.0);      // Gold
            vis->setFixedColor(1.0, 0.65, 0.0);       // Orange
            vis->setFlexibleColor(1.0, 1.0, 0.0);     // Yellow
            vis->setTangentColor(1.0, 0.5, 0.0);      // Dark orange
            vis->setPointSize(4.0);
            vis->setLineWidth(2.5);
            vis->setVisible(true);
            break;

        case CenterlineStyle::DIMMED:
            // Light gray - background tubes
            vis->setAnchorColor(0.7, 0.7, 0.7);
            vis->setFixedColor(0.7, 0.7, 0.7);
            vis->setFlexibleColor(0.7, 0.7, 0.7);
            vis->setTangentColor(0.7, 0.7, 0.7);
            vis->setPointSize(1.5);
            vis->setLineWidth(1.0);
            vis->setVisible(true);
            break;

        case CenterlineStyle::HIDDEN:
            vis->setVisible(false);
            break;
    }

    vis->update();
}
