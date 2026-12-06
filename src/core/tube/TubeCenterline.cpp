/**
 * @file TubeCenterline.cpp
 * @brief Implementation of TubeCenterline class
 */

#include "TubeCenterline.h"
#include "TubeArcInserter.h"
#include "../occt/TubeBuilder.h"  // For CenterlineSegment (OCCT builder format)
#include <gp_Vec.hxx>
#include <cmath>
#include <algorithm>
#include <stdexcept>

#include <QDebug>

TubeCenterline::TubeCenterline(QObject* parent)
    : QObject(parent)
{
}

TubeCenterline::~TubeCenterline()
{
    // Block signals during destruction to prevent callbacks to deleted object
    blockSignals(true);
    disconnect();

    // Clear vectors safely - avoid swap idiom which can crash on corrupted heap
    // First clear nested vectors in segments
    for (auto& seg : m_segments) {
        seg.arcSamples.clear();
    }

    m_points.clear();
    m_segments.clear();
    m_sections.clear();
    m_selectedPoints.clear();
}

TubeCenterlinePoint* TubeCenterline::getPoint(int index)
{
    if (index >= 0 && index < static_cast<int>(m_points.size())) {
        return &m_points[index];
    }
    return nullptr;
}

const TubeCenterlinePoint* TubeCenterline::getPoint(int index) const
{
    if (index >= 0 && index < static_cast<int>(m_points.size())) {
        return &m_points[index];
    }
    return nullptr;
}

int TubeCenterline::addAnchorPoint(const gp_Pnt& position, MeshCellId cellId,
                                    double baryU, double baryV, double baryW)
{
    // Only allow one anchor point (must be first)
    if (hasAnchor()) {
        return -1;
    }

    TubeCenterlinePoint anchor(position, PointState::ANCHOR);
    anchor.id = generatePointId();
    anchor.setMeshAnchor(cellId, baryU, baryV, baryW);

    m_points.push_back(anchor);
    int index = static_cast<int>(m_points.size()) - 1;

    // Auto-create flexible point
    gp_Pnt flexPos = calculateFlexibleOffset(position, index);
    addFlexiblePoint(flexPos);

    m_needsRebuild = true;
    emit pointAdded(index);
    emit centerlineChanged();

    return index;
}

int TubeCenterline::addFixedPoint(const gp_Pnt& position)
{
    // First, fix the current flexible point if exists
    int flexIdx = flexiblePointIndex();
    if (flexIdx >= 0) {
        // Move flexible point to picked position, then fix it
        m_points[flexIdx].position = position;
        m_points[flexIdx].state = PointState::FIXED;
        // Note: Don't emit pointStateChanged here - we'll emit centerlineChanged at the end

        // Create new flexible point (inline, without signals)
        TubeCenterlinePoint flexible(calculateFlexibleOffset(position, flexIdx), PointState::FLEXIBLE);
        flexible.id = generatePointId();
        m_points.push_back(flexible);

        rebuildSegments();
        m_needsRebuild = true;
        emit centerlineChanged();

        return flexIdx;
    }

    // No flexible point exists - create new FIXED point
    TubeCenterlinePoint fixed(position, PointState::FIXED);
    fixed.id = generatePointId();

    m_points.push_back(fixed);
    int index = static_cast<int>(m_points.size()) - 1;

    // Create flexible point (inline, without signals)
    TubeCenterlinePoint flexible(calculateFlexibleOffset(position, index), PointState::FLEXIBLE);
    flexible.id = generatePointId();
    m_points.push_back(flexible);

    rebuildSegments();
    m_needsRebuild = true;
    emit pointAdded(index);
    emit centerlineChanged();

    return index;
}

int TubeCenterline::addFlexiblePoint(const gp_Pnt& position)
{
    // Remove existing flexible point if any (there should only be one)
    int existingFlex = flexiblePointIndex();
    if (existingFlex >= 0) {
        // Don't allow adding another flexible
        return existingFlex;
    }

    TubeCenterlinePoint flexible(position, PointState::FLEXIBLE);
    flexible.id = generatePointId();

    m_points.push_back(flexible);
    int index = static_cast<int>(m_points.size()) - 1;

    rebuildSegments();

    m_needsRebuild = true;
    emit pointAdded(index);
    emit centerlineChanged();

    return index;
}

bool TubeCenterline::fixCurrentFlexiblePoint(bool autoCreateNext, double bendRadius)
{
    qDebug() << "fixCurrentFlexiblePoint() BEGIN, autoCreateNext=" << autoCreateNext
             << "bendRadius=" << bendRadius;

    try {
        int flexIdx = flexiblePointIndex();
        if (flexIdx < 0) {
            qDebug() << "fixCurrentFlexiblePoint() no flexible point found";
            return false;
        }

        qDebug() << "fixCurrentFlexiblePoint() fixing point" << flexIdx << "total points=" << m_points.size();

        // Safety check
        if (flexIdx >= static_cast<int>(m_points.size())) {
            qDebug() << "fixCurrentFlexiblePoint() ERROR: flexIdx out of range!";
            return false;
        }

        // Change state to FIXED
        m_points[flexIdx].state = PointState::FIXED;

        // Apply bend radius if specified
        if (bendRadius > 0) {
            m_points[flexIdx].hasBend = true;
            m_points[flexIdx].bendRadius = bendRadius;
            qDebug() << "fixCurrentFlexiblePoint() applied bendRadius=" << bendRadius << "to point" << flexIdx;
        }
        // Note: Don't emit pointStateChanged here - we'll emit centerlineChanged at the end

        if (autoCreateNext && !m_isComplete) {
            // Create new flexible point at offset (inline, without extra signals)
            qDebug() << "fixCurrentFlexiblePoint() creating new flexible point";
            qDebug() << "fixCurrentFlexiblePoint() flexIdx=" << flexIdx << "position valid";
            gp_Pnt newPos = calculateFlexibleOffset(m_points[flexIdx].position, flexIdx);
            qDebug() << "fixCurrentFlexiblePoint() newPos calculated";
            TubeCenterlinePoint flexible(newPos, PointState::FLEXIBLE);
            flexible.id = generatePointId();
            qDebug() << "fixCurrentFlexiblePoint() pushing flexible point";
            m_points.push_back(flexible);
            qDebug() << "fixCurrentFlexiblePoint() new point created, total=" << m_points.size();

            // === Auto-Arc Detection ===
            // TEMPORARY DEBUG: Disable auto-arc to isolate crash
            // The junction point is flexIdx (now FIXED), check if angle with previous segment needs arc
            if (false && m_autoArcEnabled && flexIdx > 0) {
                qDebug() << "fixCurrentFlexiblePoint() checking auto-arc at junction" << (flexIdx - 1);
                // We need at least 3 points to form an angle
                // Junction is at flexIdx, with points at flexIdx-1 and the new flexible point
                // But the new flexible point position is not finalized yet
                // So we check the junction at flexIdx-1 if it exists and has 2 adjacent fixed points
                if (shouldAutoInsertArc(flexIdx - 1)) {
                    qDebug() << "fixCurrentFlexiblePoint() auto-inserting arc at junction" << (flexIdx - 1);
                    insertAutomaticArc(flexIdx - 1);
                } else {
                    qDebug() << "fixCurrentFlexiblePoint() no auto-arc needed";
                }
            } else {
                qDebug() << "fixCurrentFlexiblePoint() skipping auto-arc check (disabled or first point)";
            }
        }

        // Rebuild segments once at the end
        qDebug() << "fixCurrentFlexiblePoint() calling rebuildSegments";
        rebuildSegments();
        qDebug() << "fixCurrentFlexiblePoint() rebuildSegments done, segments=" << m_segments.size();
        m_needsRebuild = true;

        // Emit only ONE centerlineChanged signal
        qDebug() << "fixCurrentFlexiblePoint() emitting centerlineChanged";
        emit centerlineChanged();
        qDebug() << "fixCurrentFlexiblePoint() END";
        return true;
    } catch (const std::exception& e) {
        qDebug() << "fixCurrentFlexiblePoint() EXCEPTION:" << e.what();
        return false;
    } catch (...) {
        qDebug() << "fixCurrentFlexiblePoint() UNKNOWN EXCEPTION";
        return false;
    }
}

bool TubeCenterline::requestFixFlexiblePoint()
{
    qDebug() << "requestFixFlexiblePoint() BEGIN";

    int flexIdx = flexiblePointIndex();
    if (flexIdx < 0) {
        qDebug() << "requestFixFlexiblePoint() no flexible point";
        return true;  // Nothing to fix
    }

    // Check if we need to ask for bend radius
    // Conditions:
    // 1. Auto-arc is enabled
    // 2. We have at least 2 points before the flexible (need 3 points for angle)
    // 3. applyRadiusToAll is false (if true, use default without asking)
    // 4. Angle exceeds threshold

    if (!m_autoArcEnabled) {
        qDebug() << "requestFixFlexiblePoint() auto-arc disabled, fixing directly";
        return fixCurrentFlexiblePoint(true, -1.0);
    }

    if (m_applyRadiusToAll) {
        qDebug() << "requestFixFlexiblePoint() applyRadiusToAll=true, using default radius";
        return fixCurrentFlexiblePoint(true, m_defaultBendRadius);
    }

    // Need at least 3 points (flexIdx >= 2) to form an angle at flexIdx-1
    // But we're calculating angle at flexIdx (the point being fixed)
    // So we need: point[flexIdx-1], point[flexIdx], and direction to new flex point
    // Actually, the junction angle is between segments ending and starting at the fixed point
    // For flexIdx, the angle is at the PREVIOUS fixed point (flexIdx-1)
    // But we want to set bend radius for the CURRENT point being fixed

    // Simpler approach: Calculate angle at flexIdx using:
    // - prev point: flexIdx - 1
    // - current point: flexIdx
    // - next point direction: extrapolated from current segment direction

    if (flexIdx < 1) {
        qDebug() << "requestFixFlexiblePoint() first point after anchor, no angle yet";
        return fixCurrentFlexiblePoint(true, -1.0);
    }

    // Calculate angle at flexIdx (the point being fixed)
    // prev = flexIdx - 1, current = flexIdx, next = extrapolated direction
    const gp_Pnt& p0 = m_points[flexIdx - 1].position;
    const gp_Pnt& p1 = m_points[flexIdx].position;

    // For the "next" direction, we use the direction perpendicular to continuation
    // Since we don't have a real next point yet, we calculate based on current segment
    // This is a simplified approach - actual angle will be calculated on next fixation

    // Actually, at this moment, we should check angle at the PREVIOUS junction (flexIdx - 1)
    // because that's where the bend occurs between segment[flexIdx-2 to flexIdx-1] and segment[flexIdx-1 to flexIdx]

    if (flexIdx < 2) {
        qDebug() << "requestFixFlexiblePoint() not enough points for angle calculation";
        return fixCurrentFlexiblePoint(true, -1.0);
    }

    // Calculate angle at point flexIdx - 1 (the previous FIXED point)
    // This is where the bend would occur
    double angle = calculateJunctionAngle(flexIdx - 1);
    double bendAngle = 180.0 - angle;

    qDebug() << "requestFixFlexiblePoint() angle at junction" << (flexIdx - 1)
             << "= " << angle << "bendAngle=" << bendAngle
             << "threshold=" << m_angleThreshold;

    if (bendAngle < m_angleThreshold) {
        qDebug() << "requestFixFlexiblePoint() bend angle below threshold, fixing directly";
        return fixCurrentFlexiblePoint(true, -1.0);
    }

    // Bend angle exceeds threshold - emit signal to request user input
    qDebug() << "requestFixFlexiblePoint() emitting bendRadiusInputRequired signal";
    emit bendRadiusInputRequired(flexIdx, bendAngle, m_defaultBendRadius);

    return false;  // Did not fix yet, waiting for user input
}

bool TubeCenterline::unlockPoint(int index)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return false;
    }

    TubeCenterlinePoint& pt = m_points[index];

    // Can only unlock FIXED points (not ANCHOR)
    if (pt.state != PointState::FIXED) {
        return false;
    }

    // Remove existing flexible point first
    int flexIdx = flexiblePointIndex();
    if (flexIdx >= 0 && flexIdx != index) {
        deletePoint(flexIdx);
    }

    pt.state = PointState::FLEXIBLE;
    m_needsRebuild = true;

    emit pointStateChanged(index, PointState::FLEXIBLE);
    emit centerlineChanged();
    return true;
}

bool TubeCenterline::lockPoint(int index)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return false;
    }

    TubeCenterlinePoint& pt = m_points[index];

    // Can only lock FLEXIBLE points
    if (pt.state != PointState::FLEXIBLE) {
        return false;
    }

    pt.state = PointState::FIXED;
    rebuildSegments();
    m_needsRebuild = true;

    emit pointStateChanged(index, PointState::FIXED);
    emit centerlineChanged();
    return true;
}

bool TubeCenterline::movePoint(int index, const gp_Pnt& newPosition)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return false;
    }

    TubeCenterlinePoint& pt = m_points[index];

    // Điều kiện di chuyển:
    // 1. FLEXIBLE: luôn được phép
    // 2. FIXED + unlock: chỉ khi m_allowFixedPointMove = true
    // 3. TANGENT + unlock: chỉ khi m_allowFixedPointMove = true
    // 4. ANCHOR: KHÔNG BAO GIỜ được phép (điểm neo cố định)
    if (pt.state == PointState::ANCHOR) {
        return false;  // ANCHOR luôn cố định
    }

    if ((pt.state == PointState::FIXED || pt.state == PointState::TANGENT)
        && !m_allowFixedPointMove) {
        return false;  // FIXED/TANGENT chỉ di chuyển khi được unlock
    }

    // FLEXIBLE hoặc (FIXED/TANGENT + unlocked) -> cho phép di chuyển
    pt.position = newPosition;
    rebuildSegments();  // Rebuild để tính arc realtime khi kéo điểm

    emit pointMoved(index);
    emit centerlineChanged();
    return true;
}

bool TubeCenterline::deletePoint(int index)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return false;
    }

    // Cannot delete anchor point
    if (m_points[index].state == PointState::ANCHOR) {
        return false;
    }

    m_points.erase(m_points.begin() + index);
    rebuildSegments();
    m_needsRebuild = true;

    emit pointRemoved(index);
    emit centerlineChanged();
    return true;
}

int TubeCenterline::flexiblePointIndex() const
{
    for (size_t i = 0; i < m_points.size(); ++i) {
        if (m_points[i].state == PointState::FLEXIBLE) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool TubeCenterline::hasAnchor() const
{
    for (const auto& pt : m_points) {
        if (pt.state == PointState::ANCHOR) {
            return true;
        }
    }
    return false;
}

void TubeCenterline::rebuildSegments()
{
    qDebug() << "rebuildSegments() BEGIN, points=" << m_points.size();
    qDebug() << "rebuildSegments() m_segments.size()=" << m_segments.size()
             << "capacity=" << m_segments.capacity();

    // ========== WORKAROUND: Don't clear/deallocate, just reuse capacity ==========
    // The crash happens during vector element destruction, likely due to
    // gp_Pnt objects from OpenCASCADE having CRT mismatch issues.
    // Instead of clear(), we'll just track the logical size and reuse memory.

    size_t oldSize = m_segments.size();
    qDebug() << "rebuildSegments() oldSize=" << oldSize;

    // Reset arcSamples in existing segments (arcSamples is std::vector, should be safe)
    for (size_t i = 0; i < oldSize; ++i) {
        m_segments[i].arcSamples.clear();
    }

    // Calculate how many segments we need
    size_t newSegmentCount = (m_points.size() >= 2) ? m_points.size() - 1 : 0;
    qDebug() << "rebuildSegments() newSegmentCount=" << newSegmentCount;

    // Resize instead of clear - this avoids destruction if shrinking
    // and avoids reallocation if growing within capacity
    m_segments.resize(newSegmentCount);
    qDebug() << "rebuildSegments() resize done, m_segments.size()=" << m_segments.size();

    if (m_points.size() < 2) {
        qDebug() << "rebuildSegments() not enough points, returning";
        emit segmentsChanged();
        return;
    }

    for (size_t i = 0; i < m_points.size() - 1; ++i) {
        qDebug() << "rebuildSegments() updating segment" << i;

        // Update segment in-place instead of creating new and push_back
        DrawingSegment& seg = m_segments[i];
        seg.type = DrawingSegmentType::LINE;
        seg.startPointIdx = static_cast<int>(i);
        seg.endPointIdx = static_cast<int>(i + 1);
        seg.arcRadius = 0.0;
        seg.arcAngle = 0.0;
        seg.arcLength = 0.0;
        seg.tangentDistance = 0.0;
        // Note: arcCenter and arcNormal are gp_Pnt, don't reassign to avoid OCCT issues
        // arcSamples already cleared above

        // Check if segment is confirmed (both endpoints are ANCHOR or FIXED)
        qDebug() << "rebuildSegments() accessing points" << i << "and" << (i+1);
        const TubeCenterlinePoint& p1 = m_points[i];
        const TubeCenterlinePoint& p2 = m_points[i + 1];

        seg.confirmed = (p1.state != PointState::FLEXIBLE &&
                         p2.state != PointState::FLEXIBLE);
        qDebug() << "rebuildSegments() segment" << i << "confirmed=" << seg.confirmed;

        // === AUTO-ARC REALTIME CALCULATION ===
        // TEMPORARY DEBUG: Disable auto-arc to isolate crash
        // Calculate arc at junction point p1 if:
        // 1. p1 has explicit bend (hasBend=true), OR
        // 2. Auto-arc is enabled AND angle > threshold (realtime calculation)
        bool shouldCalculateArc = false;
        double bendRadius = m_defaultBendRadius;

        if (i > 0) {  // Need previous point to form junction
            if (p1.hasBend && p1.bendRadius > 0) {
                // Explicit bend set by user
                shouldCalculateArc = true;
                bendRadius = p1.bendRadius;
                qDebug() << "rebuildSegments: explicit bend at point" << i;
            }
            else if (m_autoArcEnabled && p1.state != PointState::ANCHOR) {
                // Auto-arc: calculate angle realtime for FIXED and FLEXIBLE points
                // Skip ANCHOR points (usually start/end fixed points that don't need arc)
                const gp_Pnt& p0Pos = m_points[i - 1].position;
                const gp_Pnt& p1Pos = p1.position;
                const gp_Pnt& p2Pos = p2.position;

                double angle = TubeArcInserter::calculateAngleDegrees(p0Pos, p1Pos, p2Pos);
                double bendAngle = 180.0 - angle;

                qDebug() << "rebuildSegments: auto-arc check at point" << i
                         << "angle=" << angle << "bendAngle=" << bendAngle
                         << "threshold=" << m_angleThreshold;

                if (bendAngle >= m_angleThreshold) {
                    shouldCalculateArc = true;
                    qDebug() << "rebuildSegments: auto-arc ENABLED at point" << i;
                }
            }
        }

        if (shouldCalculateArc && i > 0) {
            qDebug() << "rebuildSegments() calculating arc at point" << i;
            // Get the three points for arc calculation
            const gp_Pnt& p0Pos = m_points[i - 1].position;
            const gp_Pnt& p1Pos = p1.position;
            const gp_Pnt& p2Pos = p2.position;

            TubeArcInserter::ArcResult arc = TubeArcInserter::calculateFilletArc(
                p0Pos, p1Pos, p2Pos, bendRadius, 16);

            if (arc.valid) {
                // Store arc data in the segment starting from this bend point
                seg.arcRadius = arc.radius;
                seg.arcAngle = arc.bendAngle;
                seg.arcLength = arc.arcLength;
                seg.tangentDistance = arc.tangentDistance;
                seg.arcCenter = arc.center;
                seg.arcNormal = gp_Pnt(arc.normal.X(), arc.normal.Y(), arc.normal.Z());
                seg.arcSamples = arc.samplePoints;

                qDebug() << "rebuildSegments: arc at point" << i
                         << "bendAngle=" << arc.bendAngle
                         << "samples=" << arc.samplePoints.size();
            }
        }

        qDebug() << "rebuildSegments() segment" << i << "updated";
    }

    qDebug() << "rebuildSegments() emitting segmentsChanged";
    emit segmentsChanged();
    qDebug() << "rebuildSegments() END";
}

bool TubeCenterline::addBend(int pointIndex, double radius)
{
    if (pointIndex <= 0 || pointIndex >= static_cast<int>(m_points.size()) - 1) {
        // Bend must be at interior point
        return false;
    }

    TubeCenterlinePoint& pt = m_points[pointIndex];

    // Must be FIXED point
    if (pt.state != PointState::FIXED) {
        return false;
    }

    // Validate arc fits
    if (!validateArcFit(pointIndex, radius)) {
        return false;
    }

    pt.hasBend = true;
    pt.bendRadius = radius;

    // Recalculate arc geometry
    calculateTangentArc(pointIndex);

    m_needsRebuild = true;
    emit bendAdded(pointIndex);
    emit centerlineChanged();
    return true;
}

bool TubeCenterline::removeBend(int pointIndex)
{
    if (pointIndex < 0 || pointIndex >= static_cast<int>(m_points.size())) {
        return false;
    }

    TubeCenterlinePoint& pt = m_points[pointIndex];
    if (!pt.hasBend) {
        return false;
    }

    pt.hasBend = false;
    pt.bendRadius = 0.0;

    rebuildSegments();
    m_needsRebuild = true;

    emit bendRemoved(pointIndex);
    emit centerlineChanged();
    return true;
}

bool TubeCenterline::calculateTangentArc(int pointIndex)
{
    if (pointIndex <= 0 || pointIndex >= static_cast<int>(m_points.size()) - 1) {
        return false;
    }

    const TubeCenterlinePoint& p0 = m_points[pointIndex - 1];
    const TubeCenterlinePoint& p1 = m_points[pointIndex];
    const TubeCenterlinePoint& p2 = m_points[pointIndex + 1];

    if (!p1.hasBend || p1.bendRadius <= 0) {
        return false;
    }

    // Calculate direction vectors
    gp_Vec v1(p0.position, p1.position);
    gp_Vec v2(p1.position, p2.position);

    if (v1.Magnitude() < 1e-6 || v2.Magnitude() < 1e-6) {
        return false;
    }

    v1.Normalize();
    v2.Normalize();

    // Calculate angle between segments
    double cosAngle = v1.Dot(v2);
    double angle = std::acos(std::clamp(cosAngle, -1.0, 1.0));

    // Tangent arc calculations would go here
    // For now, just mark segments need update
    rebuildSegments();

    return true;
}

// === Auto-Arc Operations ===

double TubeCenterline::calculateJunctionAngle(int junctionIdx) const
{
    // Need at least 3 points: before, junction, after
    if (junctionIdx <= 0 || junctionIdx >= static_cast<int>(m_points.size()) - 1) {
        return 180.0;  // No angle possible
    }

    const gp_Pnt& p0 = m_points[junctionIdx - 1].position;
    const gp_Pnt& p1 = m_points[junctionIdx].position;
    const gp_Pnt& p2 = m_points[junctionIdx + 1].position;

    return TubeArcInserter::calculateAngleDegrees(p0, p1, p2);
}

bool TubeCenterline::shouldAutoInsertArc(int junctionIdx) const
{
    qDebug() << "shouldAutoInsertArc() BEGIN junctionIdx=" << junctionIdx
             << "autoArcEnabled=" << m_autoArcEnabled
             << "pointsSize=" << m_points.size();

    if (!m_autoArcEnabled) {
        qDebug() << "shouldAutoInsertArc() auto-arc disabled";
        return false;
    }

    // Need at least 3 points
    if (junctionIdx <= 0 || junctionIdx >= static_cast<int>(m_points.size()) - 1) {
        qDebug() << "shouldAutoInsertArc() invalid junction index";
        return false;
    }

    // Junction point must be FIXED
    const TubeCenterlinePoint& junctionPt = m_points[junctionIdx];
    if (junctionPt.state != PointState::FIXED) {
        return false;
    }

    // Already has a bend/arc?
    if (junctionPt.hasBend) {
        return false;
    }

    // Calculate angle at junction
    double angle = calculateJunctionAngle(junctionIdx);
    double bendAngle = 180.0 - angle;

    qDebug() << "shouldAutoInsertArc: junction=" << junctionIdx
             << "angle=" << angle << "bendAngle=" << bendAngle
             << "threshold=" << m_angleThreshold;

    // Check if bend angle exceeds threshold
    if (bendAngle < m_angleThreshold) {
        qDebug() << "shouldAutoInsertArc: bend angle below threshold, skipping";
        return false;
    }

    // Check if arc fits
    const gp_Pnt& p0 = m_points[junctionIdx - 1].position;
    const gp_Pnt& p1 = m_points[junctionIdx].position;
    const gp_Pnt& p2 = m_points[junctionIdx + 1].position;

    double segLen1 = p0.Distance(p1);
    double segLen2 = p1.Distance(p2);

    // Try to calculate arc with default bend radius
    TubeArcInserter::ArcResult arc = TubeArcInserter::calculateFilletArc(
        p0, p1, p2, m_defaultBendRadius);

    if (!arc.valid) {
        qDebug() << "shouldAutoInsertArc: arc calculation failed -" << arc.errorMessage;
        return false;
    }

    // Minimum tangent length = 2 * tube OD
    double minTangent = m_outerDiameter * 2.0;

    if (!TubeArcInserter::validateArcFit(arc, segLen1, segLen2, minTangent)) {
        qDebug() << "shouldAutoInsertArc: arc doesn't fit";
        return false;
    }

    qDebug() << "shouldAutoInsertArc: YES, will insert arc";
    return true;
}

bool TubeCenterline::insertAutomaticArc(int junctionIdx)
{
    qDebug() << "insertAutomaticArc: starting for junction" << junctionIdx;

    if (junctionIdx <= 0 || junctionIdx >= static_cast<int>(m_points.size()) - 1) {
        return false;
    }

    const gp_Pnt& p0 = m_points[junctionIdx - 1].position;
    const gp_Pnt& p1 = m_points[junctionIdx].position;
    const gp_Pnt& p2 = m_points[junctionIdx + 1].position;

    // Calculate arc
    TubeArcInserter::ArcResult arc = TubeArcInserter::calculateFilletArc(
        p0, p1, p2, m_defaultBendRadius, 16);

    if (!arc.valid) {
        qDebug() << "insertAutomaticArc: arc calculation failed -" << arc.errorMessage;
        return false;
    }

    qDebug() << "insertAutomaticArc: arc calculated - bendAngle=" << arc.bendAngle
             << "tangentDist=" << arc.tangentDistance
             << "samples=" << arc.samplePoints.size();

    // Mark junction point as having a bend
    TubeCenterlinePoint& junctionPt = m_points[junctionIdx];
    junctionPt.hasBend = true;
    junctionPt.bendRadius = m_defaultBendRadius;

    // Find the segment ending at junction point (segment junctionIdx-1)
    // and update it with arc data
    if (junctionIdx - 1 >= 0 && junctionIdx - 1 < static_cast<int>(m_segments.size())) {
        DrawingSegment& seg = m_segments[junctionIdx - 1];
        // This segment stays LINE, but we mark the junction has arc

        // Actually, we need to store arc info somewhere
        // For now, store in the next segment or create arc segment during rebuild
    }

    // Store arc data for visualization
    // We'll create TANGENT points at T1 and T2 for visualization
    // But for auto-arc, we don't create separate points - arc is implicit

    // Trigger rebuild to update segment visualization
    m_needsRebuild = true;
    emit bendAdded(junctionIdx);
    emit centerlineChanged();

    qDebug() << "insertAutomaticArc: completed successfully";
    return true;
}

void TubeCenterline::finish()
{
    // Fix the last flexible point without creating new one
    int flexIdx = flexiblePointIndex();
    if (flexIdx >= 0) {
        m_points[flexIdx].state = PointState::FIXED;
        emit pointStateChanged(flexIdx, PointState::FIXED);
    }

    m_isComplete = true;
    rebuildSegments();
    m_needsRebuild = true;

    emit centerlineCompleted();
    emit centerlineChanged();
}

void TubeCenterline::clear()
{
    m_points.clear();
    m_segments.clear();
    m_sections.clear();
    m_selectedPoints.clear();
    m_nextPointId = 1;
    m_nextSectionId = 1;
    m_isComplete = false;
    m_needsRebuild = true;

    emit centerlineChanged();
}

std::vector<gp_Pnt> TubeCenterline::toPointVector() const
{
    std::vector<gp_Pnt> result;

    qDebug() << "toPointVector() BEGIN, points=" << m_points.size()
             << "segments=" << m_segments.size();

    // Build polyline including arc samples for smooth tube generation
    // Data structure:
    // - segment[i] goes from points[i] to points[i+1]
    // - Arc at junction point[j] (where j > 0) is stored in segment[j]
    // - arcSamples includes T1 (on prev segment), arc points, T2 (on this segment)
    //
    // Output for 3 points P0, P1, P2 with arc at P1:
    // P0 -> T1 -> arc_samples -> T2 -> P2
    // (P1 is replaced by arc samples)
    //
    // IMPORTANT: When segment[i+1] has an arc at its start (point[i+1]),
    // we should NOT add point[i+1] as end of segment[i]. Instead, the arc
    // samples from segment[i+1] will provide the connection.

    if (m_points.empty()) {
        return result;
    }

    // Add first point
    result.push_back(m_points[0].position);

    // Process each segment
    for (size_t i = 0; i < m_segments.size(); ++i) {
        const auto& seg = m_segments[i];
        const auto& endPoint = m_points[seg.endPointIdx];

        qDebug() << "toPointVector() segment" << i
                 << "arcSamples.size=" << seg.arcSamples.size();

        // Check if this segment has arc samples at its START junction
        if (!seg.arcSamples.empty() && seg.arcSamples.size() >= 2) {
            // Arc exists at junction (startPointIdx)
            // Arc samples replace the sharp corner at junction
            // arcSamples: T1 (on prev segment) -> arc curve -> T2 (on this segment)
            for (const auto& arcPt : seg.arcSamples) {
                result.push_back(arcPt);
            }
        }

        // Check if NEXT segment has an arc at its start (which is our end point)
        // If so, don't add our end point - the next segment's arc samples will handle it
        bool nextSegmentHasArc = false;
        if (i + 1 < m_segments.size()) {
            const auto& nextSeg = m_segments[i + 1];
            if (!nextSeg.arcSamples.empty() && nextSeg.arcSamples.size() >= 2) {
                nextSegmentHasArc = true;
            }
        }

        if (nextSegmentHasArc) {
            // Skip adding end point - it will be replaced by next segment's arc
            qDebug() << "toPointVector() skipping end point" << seg.endPointIdx
                     << "(replaced by next segment's arc)";
            continue;
        }

        // Add end point of segment
        if (endPoint.state == PointState::FLEXIBLE) {
            // Include FLEXIBLE only if it's the last point (for preview)
            if (seg.endPointIdx == static_cast<int>(m_points.size()) - 1) {
                result.push_back(endPoint.position);
            }
        } else {
            result.push_back(endPoint.position);
        }
    }

    qDebug() << "toPointVector() END, result.size=" << result.size();
    return result;
}

int TubeCenterline::generatePointId()
{
    return m_nextPointId++;
}

gp_Pnt TubeCenterline::calculateFlexibleOffset(const gp_Pnt& fromPoint, int fromIndex) const
{
    gp_Vec direction(0, 0, 1);  // Default: Z-up

    // If we have previous points, use direction of last segment
    if (fromIndex > 0) {
        const TubeCenterlinePoint& prev = m_points[fromIndex - 1];
        gp_Vec segDir(prev.position, fromPoint);
        if (segDir.Magnitude() > 1e-6) {
            direction = segDir.Normalized();
        }
    }

    // Offset by FLEXIBLE_OFFSET along direction
    return gp_Pnt(
        fromPoint.X() + direction.X() * FLEXIBLE_OFFSET,
        fromPoint.Y() + direction.Y() * FLEXIBLE_OFFSET,
        fromPoint.Z() + direction.Z() * FLEXIBLE_OFFSET
    );
}

bool TubeCenterline::validateArcFit(int pointIndex, double radius) const
{
    if (pointIndex <= 0 || pointIndex >= static_cast<int>(m_points.size()) - 1) {
        return false;
    }

    const TubeCenterlinePoint& p0 = m_points[pointIndex - 1];
    const TubeCenterlinePoint& p1 = m_points[pointIndex];
    const TubeCenterlinePoint& p2 = m_points[pointIndex + 1];

    // Calculate segment lengths
    double len1 = p0.position.Distance(p1.position);
    double len2 = p1.position.Distance(p2.position);

    // Arc tangent distance must be less than half of each segment
    // (simplified check - actual tangent distance depends on angle)
    double maxRadius = std::min(len1, len2) / 2.0;

    return radius <= maxRadius;
}

// === Tangent Point Operations (Phase 2 workflow) ===

int TubeCenterline::addTangentPoint(int segmentIndex, double parameter)
{
    if (segmentIndex < 0 || segmentIndex >= static_cast<int>(m_segments.size())) {
        return -1;
    }

    // Clamp parameter to valid range
    parameter = std::clamp(parameter, 0.01, 0.99);

    const DrawingSegment& seg = m_segments[segmentIndex];

    if (seg.startPointIdx < 0 || seg.startPointIdx >= static_cast<int>(m_points.size()) ||
        seg.endPointIdx < 0 || seg.endPointIdx >= static_cast<int>(m_points.size())) {
        return -1;
    }

    const gp_Pnt& p1 = m_points[seg.startPointIdx].position;
    const gp_Pnt& p2 = m_points[seg.endPointIdx].position;

    // Calculate position on segment
    gp_Pnt pos(
        p1.X() + parameter * (p2.X() - p1.X()),
        p1.Y() + parameter * (p2.Y() - p1.Y()),
        p1.Z() + parameter * (p2.Z() - p1.Z())
    );

    // Create TANGENT point
    TubeCenterlinePoint tangent(pos, PointState::TANGENT);
    tangent.id = generatePointId();
    tangent.constrainedToSegment = segmentIndex;
    tangent.parameterOnLine = parameter;

    m_points.push_back(tangent);
    int index = static_cast<int>(m_points.size()) - 1;

    m_needsRebuild = true;
    emit pointAdded(index);
    emit centerlineChanged();

    return index;
}

bool TubeCenterline::moveTangentPoint(int pointIndex, double newParameter)
{
    if (pointIndex < 0 || pointIndex >= static_cast<int>(m_points.size())) {
        return false;
    }

    TubeCenterlinePoint& pt = m_points[pointIndex];

    if (pt.state != PointState::TANGENT) {
        return false;
    }

    int segIdx = pt.constrainedToSegment;
    if (segIdx < 0 || segIdx >= static_cast<int>(m_segments.size())) {
        return false;
    }

    // Clamp parameter
    newParameter = std::clamp(newParameter, 0.01, 0.99);

    const DrawingSegment& seg = m_segments[segIdx];
    const gp_Pnt& p1 = m_points[seg.startPointIdx].position;
    const gp_Pnt& p2 = m_points[seg.endPointIdx].position;

    // Calculate new position
    pt.position = gp_Pnt(
        p1.X() + newParameter * (p2.X() - p1.X()),
        p1.Y() + newParameter * (p2.Y() - p1.Y()),
        p1.Z() + newParameter * (p2.Z() - p1.Z())
    );
    pt.parameterOnLine = newParameter;

    m_needsRebuild = true;
    emit pointMoved(pointIndex);
    emit centerlineChanged();

    return true;
}

std::vector<int> TubeCenterline::tangentPointIndices() const
{
    std::vector<int> result;
    for (size_t i = 0; i < m_points.size(); ++i) {
        if (m_points[i].state == PointState::TANGENT) {
            result.push_back(static_cast<int>(i));
        }
    }
    return result;
}

// === Multi-Selection ===

void TubeCenterline::togglePointSelection(int index)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return;
    }

    auto it = std::find(m_selectedPoints.begin(), m_selectedPoints.end(), index);
    if (it != m_selectedPoints.end()) {
        m_selectedPoints.erase(it);
    } else {
        m_selectedPoints.push_back(index);
    }

    emit selectionChanged();
}

bool TubeCenterline::isPointSelected(int index) const
{
    return std::find(m_selectedPoints.begin(), m_selectedPoints.end(), index) != m_selectedPoints.end();
}

void TubeCenterline::clearSelection()
{
    if (!m_selectedPoints.empty()) {
        m_selectedPoints.clear();
        emit selectionChanged();
    }
}

void TubeCenterline::selectPoints(const std::vector<int>& indices)
{
    m_selectedPoints = indices;
    emit selectionChanged();
}

// === Tube Sections ===

int TubeCenterline::addStraightSection(int startPointIdx, int endPointIdx)
{
    // Validate both points are TANGENT
    if (startPointIdx < 0 || startPointIdx >= static_cast<int>(m_points.size()) ||
        endPointIdx < 0 || endPointIdx >= static_cast<int>(m_points.size())) {
        return -1;
    }

    if (m_points[startPointIdx].state != PointState::TANGENT ||
        m_points[endPointIdx].state != PointState::TANGENT) {
        return -1;
    }

    TubeSection section(startPointIdx, endPointIdx, TubeSectionType::STRAIGHT);
    section.id = m_nextSectionId++;

    m_sections.push_back(section);

    m_needsRebuild = true;
    emit sectionAdded(section.id);
    emit centerlineChanged();

    return section.id;
}

int TubeCenterline::addArcSection(int startPointIdx, int endPointIdx, double radius)
{
    // Validate both points are TANGENT
    if (startPointIdx < 0 || startPointIdx >= static_cast<int>(m_points.size()) ||
        endPointIdx < 0 || endPointIdx >= static_cast<int>(m_points.size())) {
        return -1;
    }

    if (m_points[startPointIdx].state != PointState::TANGENT ||
        m_points[endPointIdx].state != PointState::TANGENT) {
        return -1;
    }

    if (radius <= 0) {
        return -1;
    }

    TubeSection section(startPointIdx, endPointIdx, TubeSectionType::ARC);
    section.id = m_nextSectionId++;
    section.arcRadius = radius;

    // TODO: Calculate arc center and angle based on line directions

    m_sections.push_back(section);

    m_needsRebuild = true;
    emit sectionAdded(section.id);
    emit centerlineChanged();

    return section.id;
}

bool TubeCenterline::removeSection(int sectionId)
{
    for (auto it = m_sections.begin(); it != m_sections.end(); ++it) {
        if (it->id == sectionId) {
            m_sections.erase(it);
            m_needsRebuild = true;
            emit sectionRemoved(sectionId);
            emit centerlineChanged();
            return true;
        }
    }
    return false;
}

void TubeCenterline::clearSections()
{
    if (!m_sections.empty()) {
        m_sections.clear();
        m_needsRebuild = true;
        emit centerlineChanged();
    }
}

std::vector<CenterlineSegment> TubeCenterline::toBuilderSegments() const
{
    std::vector<CenterlineSegment> result;

    qDebug() << "toBuilderSegments: m_points.size()=" << m_points.size()
             << ", m_segments.size()=" << m_segments.size();

    if (m_points.size() < 2) {
        qDebug() << "toBuilderSegments: not enough points, returning empty";
        return result;
    }

    // Reserve estimated capacity to avoid reallocations (Risk 2 mitigation)
    result.reserve(m_segments.size() * 2);

    // Use const references directly instead of copying to avoid OCCT CRT mismatch crashes
    // This is safe because:
    // 1. Function is called from UI thread
    // 2. rebuildSegments() is also called from UI thread
    // 3. No concurrent access during onFinishDrawingTube()
    const std::vector<DrawingSegment>& segmentsCopy = m_segments;
    const std::vector<TubeCenterlinePoint>& pointsCopy = m_points;

    if (segmentsCopy.empty() || pointsCopy.size() < 2) {
        qDebug() << "toBuilderSegments: segmentsCopy.empty()=" << segmentsCopy.empty()
                 << ", pointsCopy.size()=" << pointsCopy.size() << ", returning empty";
        return result;
    }

    // Algorithm:
    // 1. For each DrawingSegment in segmentsCopy:
    //    - If segment has arcSamples (bend at start junction):
    //      - Add LINE from previous end to T1
    //      - Add ARC from T1 through mid to T2
    //    - Add LINE from current position to next junction or end
    //
    // Key insight: arcSamples are stored in the segment AFTER the junction point
    // Example: 3 points P0, P1, P2 with bend at P1
    //   - segmentsCopy[0]: P0 → P1, no arc (first segment)
    //   - segmentsCopy[1]: P1 → P2, has arcSamples (bend at P1)
    //   - arcSamples[0] = T1 (on segment 0), arcSamples[last] = T2 (on segment 1)

    gp_Pnt currentPos = pointsCopy[0].position;  // Start from first point

    for (size_t i = 0; i < segmentsCopy.size(); ++i) {
        const DrawingSegment& seg = segmentsCopy[i];

        // Safety check - validate indices (Risk 6 mitigation)
        if (seg.startPointIdx < 0 || seg.startPointIdx >= static_cast<int>(pointsCopy.size()) ||
            seg.endPointIdx < 0 || seg.endPointIdx >= static_cast<int>(pointsCopy.size())) {
            qWarning() << "toBuilderSegments: invalid segment indices at" << i << ", skipping";
            continue;
        }

        const gp_Pnt& endPos = pointsCopy[seg.endPointIdx].position;

        // Check if this segment has arc at its start (junction point)
        // Risk 3 mitigation: Validate arcSamples has >= 3 points
        if (!seg.arcSamples.empty() && seg.arcSamples.size() >= 3) {
            // === Arc exists at junction ===

            gp_Pnt t1 = seg.arcSamples.front();  // Tangent point 1
            gp_Pnt t2 = seg.arcSamples.back();   // Tangent point 2

            // 1. LINE: from currentPos to T1
            if (currentPos.Distance(t1) > 1e-6) {
                CenterlineSegment lineSeg;
                lineSeg.type = CenterlineSegmentType::Line;
                lineSeg.p1 = currentPos;
                lineSeg.p2 = t1;
                result.push_back(lineSeg);
            }

            // 2. ARC: from T1 through mid to T2
            CenterlineSegment arcSeg;
            arcSeg.type = CenterlineSegmentType::Arc;
            arcSeg.p1 = t1;
            arcSeg.p3 = t2;

            // Mid point for GC_MakeArcOfCircle (use middle sample - Risk 5 mitigation)
            size_t midIdx = seg.arcSamples.size() / 2;
            arcSeg.p2 = seg.arcSamples[midIdx];

            // Arc parameters
            arcSeg.center = seg.arcCenter;
            arcSeg.radius = seg.arcRadius;
            arcSeg.normal = gp_Dir(
                seg.arcNormal.X(),
                seg.arcNormal.Y(),
                seg.arcNormal.Z()
            );

            result.push_back(arcSeg);

            // Update current position to T2
            currentPos = t2;

        } else if (seg.arcSamples.size() == 2) {
            // Edge case: Only 2 points (T1, T2) - fallback to LINE (Risk 3 mitigation)
            gp_Pnt t1 = seg.arcSamples.front();
            gp_Pnt t2 = seg.arcSamples.back();

            // LINE from currentPos to T1
            if (currentPos.Distance(t1) > 1e-6) {
                CenterlineSegment lineSeg;
                lineSeg.type = CenterlineSegmentType::Line;
                lineSeg.p1 = currentPos;
                lineSeg.p2 = t1;
                result.push_back(lineSeg);
            }

            // LINE from T1 to T2 (instead of ARC)
            if (t1.Distance(t2) > 1e-6) {
                CenterlineSegment lineSeg;
                lineSeg.type = CenterlineSegmentType::Line;
                lineSeg.p1 = t1;
                lineSeg.p2 = t2;
                result.push_back(lineSeg);
            }

            currentPos = t2;
        }

        // === LINE to end point ===
        // Check if next segment has arc (then line ends at T1 of next arc)
        gp_Pnt lineEnd = endPos;

        if (i + 1 < segmentsCopy.size()) {
            const DrawingSegment& nextSeg = segmentsCopy[i + 1];
            if (!nextSeg.arcSamples.empty() && nextSeg.arcSamples.size() >= 2) {
                // Next segment has arc, line ends at T1
                lineEnd = nextSeg.arcSamples.front();
            }
        }

        // Add line segment if not degenerate
        if (currentPos.Distance(lineEnd) > 1e-6) {
            CenterlineSegment lineSeg;
            lineSeg.type = CenterlineSegmentType::Line;
            lineSeg.p1 = currentPos;
            lineSeg.p2 = lineEnd;
            result.push_back(lineSeg);
            qDebug() << "toBuilderSegments: added LINE segment" << result.size()
                     << "from (" << currentPos.X() << currentPos.Y() << currentPos.Z() << ")"
                     << "to (" << lineEnd.X() << lineEnd.Y() << lineEnd.Z() << ")";
        } else {
            qDebug() << "toBuilderSegments: skipping degenerate LINE segment at" << i
                     << ", distance=" << currentPos.Distance(lineEnd);
        }

        // Update current position
        currentPos = lineEnd;
    }

    qDebug() << "toBuilderSegments: created" << result.size() << "builder segments from"
             << segmentsCopy.size() << "drawing segments";

    return result;
}

bool TubeCenterline::restoreFromBuilderSegments(const std::vector<CenterlineSegment>& segments)
{
    if (segments.empty()) {
        qWarning() << "restoreFromBuilderSegments: empty segments vector";
        return false;
    }

    // Clear existing data
    clear();

    qDebug() << "restoreFromBuilderSegments: restoring from" << segments.size() << "segments";

    // Reconstruct points from segments
    // Each segment contributes its start point, and the last segment contributes its end point
    for (size_t i = 0; i < segments.size(); ++i) {
        const CenterlineSegment& seg = segments[i];

        if (seg.type == CenterlineSegmentType::Line) {
            // Line segment: p1 = start, p2 = end
            if (i == 0) {
                // First point - add as ANCHOR (or FIXED if not mesh-attached)
                TubeCenterlinePoint pt(seg.p1, PointState::FIXED);
                pt.id = generatePointId();
                m_points.push_back(pt);
            }

            // Add end point as FIXED
            TubeCenterlinePoint endPt(seg.p2, PointState::FIXED);
            endPt.id = generatePointId();
            m_points.push_back(endPt);

        } else if (seg.type == CenterlineSegmentType::Arc) {
            // Arc segment: p1 = start (T1), p2 = mid, p3 = end (T2)
            if (i == 0) {
                // First point
                TubeCenterlinePoint pt(seg.p1, PointState::FIXED);
                pt.id = generatePointId();
                m_points.push_back(pt);
            }

            // For arc, we need the junction point (where the bend happens)
            // The junction is the vertex of the original angle, which is not directly stored
            // For simplicity, add the tangent end point as FIXED with bend info
            TubeCenterlinePoint arcEndPt(seg.p3, PointState::FIXED);
            arcEndPt.id = generatePointId();
            arcEndPt.hasBend = true;
            arcEndPt.bendRadius = seg.radius;
            m_points.push_back(arcEndPt);
        }
    }

    // Remove duplicate consecutive points (where line ends meet)
    std::vector<TubeCenterlinePoint> uniquePoints;
    uniquePoints.reserve(m_points.size());

    for (size_t i = 0; i < m_points.size(); ++i) {
        if (i == 0) {
            uniquePoints.push_back(m_points[i]);
        } else {
            double dist = m_points[i].position.Distance(uniquePoints.back().position);
            if (dist > 0.01) {  // 0.01mm tolerance
                uniquePoints.push_back(m_points[i]);
            } else {
                // Merge bend info if present
                if (m_points[i].hasBend) {
                    uniquePoints.back().hasBend = true;
                    uniquePoints.back().bendRadius = m_points[i].bendRadius;
                }
            }
        }
    }

    m_points = std::move(uniquePoints);

    // Set first point as ANCHOR if we have points
    if (!m_points.empty()) {
        m_points[0].state = PointState::ANCHOR;
    }

    // Rebuild segments from points
    rebuildSegments();

    // Mark as complete (not in drawing mode)
    m_isComplete = true;
    m_needsRebuild = false;

    qDebug() << "restoreFromBuilderSegments: restored" << m_points.size() << "points and"
             << m_segments.size() << "segments";

    emit centerlineChanged();
    return true;
}
