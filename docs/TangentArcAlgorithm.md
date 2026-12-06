# Tangent Arc Algorithm - Source of Truth

## Overview

This document describes the correct algorithm for creating a **tangent arc** between two line segments in 3D space. The arc is tangent to both line segments, ensuring a smooth G1 continuous connection suitable for tube bending applications.

## Key Concepts

### Geometry Definition

```
     P0 ----d1----> T1 ~~~arc~~~ T2 <----d2---- P3
                      \         /
                       \   M   /  (Midpoint on arc)
                        \  |  /
                         \ | /
                          \|/
                           C  (Arc Center)

                          PI (Point of Intersection - virtual)
```

- **P0, P3**: Fixed endpoints of the two line segments
- **T1, T2**: Tangent points where arc meets line segments
- **C**: Arc center
- **M**: Midpoint on arc (used for 3-point arc creation)
- **PI**: Point of Intersection of the two lines (virtual/extended)
- **d1, d2**: Unit direction vectors of line segments (pointing toward junction)
- **BendAxis**: Normal to the bend plane (perpendicular to both d1 and d2)

### Critical Formulas

1. **Bend Angle**: `bendAngle = π - acos(d1 · d2)`
2. **Tangent Distance**: `T = R × tan(bendAngle / 2)` where R = bend radius
3. **BendAxis**: `BendAxis = d1 × d2` (cross product, normalized)
4. **Point Projection**: `projected = P - dot(P - planeOrigin, BendAxis) × BendAxis`
5. **toCenter Direction**: `toCenter = d1 × BendAxis` (perpendicular to d1, in bend plane, pointing inward)
6. **Arc Center**: `C = T1 + toCenter × R`
7. **Midpoint**: `M = C + normalize(PI - C) × R`

## The BendAxis Approach

The key insight from the TubeGeometry reference:

1. **BendAxis** defines the normal of the bend plane
2. All points (T1, T2, M, C) lie on this plane
3. The direction from T1 to Center is found by rotating d1 by 90° around BendAxis
4. Using `d1 × BendAxis` ensures the center is always on the **inside** of the bend

### Why This Works

- `BendAxis = d1 × d2` gives a vector perpendicular to both line directions
- `toCenter = d1 × BendAxis = d1 × (d1 × d2)` rotates d1 by 90° toward the bend's interior
- This is mathematically equivalent to the vector rejection of d2 from d1, scaled

## Coplanarity Projection

### The Problem

In real tube bending, all points within a single bend (straight1 → arc → straight2) must lie on the **same bend plane**. When users pick points in 3D space, they may not be perfectly coplanar due to:
- Picking inaccuracies
- Points snapped to different surfaces of the mesh
- 3D navigation imprecision

### The Solution

After calculating the BendAxis (normal of the bend plane), we project the far endpoints (P0, P3) onto this plane:

```
Bend Plane: passes through ep1 (or ep2) with normal = BendAxis
Projection: projected = P - dot(P - planeOrigin, BendAxis) × BendAxis
```

### Algorithm Steps with Projection

1. Calculate initial direction vectors d1, d2
2. Calculate BendAxis = d1 × d2 (before projection)
3. **Project P0 and P3 onto bend plane** (ensures coplanarity)
4. **Update actual point positions** to projected coordinates
5. Recalculate d1, d2 with projected points
6. Find PI (Point of Intersection)
7. Calculate tangent points T1, T2
8. Calculate arc center and midpoint
9. Update geometry

### Multi-Bend Considerations

When working with multiple bends in sequence:

```
Bend 1: P0 --straight1--> T1 ~~~arc1~~~ T2 <--straight2-- P3
Bend 2:                                  P3 --straight2--> T3 ~~~arc2~~~ T4 <--straight3-- P6
```

- **Bend 1** has its own bend plane (Plane1)
- **Bend 2** has its own bend plane (Plane2)
- **straight2** is shared between both bends
- When creating arc1, P0 and P3 are projected to Plane1
- When creating arc2, the shared endpoint (now at P3) and P6 are projected to Plane2
- Each bend operation projects its own endpoints to ensure local coplanarity

## Complete Implementation

```cpp
int SegmentManager::createTangentArcFromPoints(int point1Idx, int point2Idx, double bendRadius)
{
    // Validate point indices
    if (point1Idx < 0 || point1Idx >= static_cast<int>(m_points.size()) ||
        point2Idx < 0 || point2Idx >= static_cast<int>(m_points.size()) ||
        point1Idx == point2Idx) {
        qDebug() << "createTangentArcFromPoints: invalid point indices";
        return -1;
    }

    // Find which line segments these points belong to
    int seg1Index = -1, seg2Index = -1;
    int seg1EndpointPos = -1, seg2EndpointPos = -1;  // 0 = start, 1 = end

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Line || seg.pointIndices.size() < 2) continue;

        if (seg.pointIndices[0] == point1Idx) {
            seg1Index = i;
            seg1EndpointPos = 0;
        } else if (seg.pointIndices[1] == point1Idx) {
            seg1Index = i;
            seg1EndpointPos = 1;
        }

        if (seg.pointIndices[0] == point2Idx) {
            seg2Index = i;
            seg2EndpointPos = 0;
        } else if (seg.pointIndices[1] == point2Idx) {
            seg2Index = i;
            seg2EndpointPos = 1;
        }
    }

    if (seg1Index < 0 || seg2Index < 0) {
        qDebug() << "createTangentArcFromPoints: points must be endpoints of line segments";
        return -1;
    }

    if (seg1Index == seg2Index) {
        qDebug() << "createTangentArcFromPoints: points must be on different segments";
        return -1;
    }

    // Get the line segments
    Segment& seg1 = m_segments[seg1Index];
    Segment& seg2 = m_segments[seg2Index];

    // Get point positions
    // ep1, ep2: selected endpoints (will become T1, T2)
    // p0, p3: other ends of the line segments
    double ep1x, ep1y, ep1z;
    double p0x, p0y, p0z;

    if (seg1EndpointPos == 0) {
        m_points[seg1.pointIndices[0]]->getPosition(ep1x, ep1y, ep1z);
        m_points[seg1.pointIndices[1]]->getPosition(p0x, p0y, p0z);
    } else {
        m_points[seg1.pointIndices[1]]->getPosition(ep1x, ep1y, ep1z);
        m_points[seg1.pointIndices[0]]->getPosition(p0x, p0y, p0z);
    }

    double ep2x, ep2y, ep2z;
    double p3x, p3y, p3z;

    if (seg2EndpointPos == 0) {
        m_points[seg2.pointIndices[0]]->getPosition(ep2x, ep2y, ep2z);
        m_points[seg2.pointIndices[1]]->getPosition(p3x, p3y, p3z);
    } else {
        m_points[seg2.pointIndices[1]]->getPosition(ep2x, ep2y, ep2z);
        m_points[seg2.pointIndices[0]]->getPosition(p3x, p3y, p3z);
    }

    // ============================================
    // STEP 1: Calculate direction vectors
    // Direction vectors point TOWARD the junction
    // ============================================
    double d1x = ep1x - p0x, d1y = ep1y - p0y, d1z = ep1z - p0z;
    double len1 = std::sqrt(d1x*d1x + d1y*d1y + d1z*d1z);

    double d2x = ep2x - p3x, d2y = ep2y - p3y, d2z = ep2z - p3z;
    double len2 = std::sqrt(d2x*d2x + d2y*d2y + d2z*d2z);

    if (len1 < 1e-10 || len2 < 1e-10) {
        qDebug() << "createTangentArcFromPoints: degenerate line segment";
        return -1;
    }

    // Normalize direction vectors
    d1x /= len1; d1y /= len1; d1z /= len1;
    d2x /= len2; d2y /= len2; d2z /= len2;

    // ============================================
    // STEP 2: Find Point of Intersection (PI)
    // Closest point approach for 3D lines
    // ============================================
    double w0x = ep1x - ep2x, w0y = ep1y - ep2y, w0z = ep1z - ep2z;

    double a = d1x*d1x + d1y*d1y + d1z*d1z;  // = 1 (normalized)
    double b = d1x*d2x + d1y*d2y + d1z*d2z;  // cos(angle)
    double c = d2x*d2x + d2y*d2y + d2z*d2z;  // = 1 (normalized)
    double d = d1x*w0x + d1y*w0y + d1z*w0z;
    double e = d2x*w0x + d2y*w0y + d2z*w0z;

    double denom = a*c - b*b;

    if (std::abs(denom) < 1e-10) {
        qDebug() << "createTangentArcFromPoints: lines are parallel";
        return -1;
    }

    double t_pi = (b*e - c*d) / denom;
    double s_pi = (a*e - b*d) / denom;

    // PI on each line (average for skew lines)
    double pi1x = ep1x + t_pi * d1x;
    double pi1y = ep1y + t_pi * d1y;
    double pi1z = ep1z + t_pi * d1z;

    double pi2x = ep2x + s_pi * d2x;
    double pi2y = ep2y + s_pi * d2y;
    double pi2z = ep2z + s_pi * d2z;

    double pix = (pi1x + pi2x) / 2.0;
    double piy = (pi1y + pi2y) / 2.0;
    double piz = (pi1z + pi2z) / 2.0;

    // ============================================
    // STEP 3: Calculate bend angle
    // ============================================
    double cosAngle = d1x*d2x + d1y*d2y + d1z*d2z;
    if (cosAngle > 1.0) cosAngle = 1.0;
    if (cosAngle < -1.0) cosAngle = -1.0;

    double includedAngle = std::acos(cosAngle);  // Angle between directions
    double bendAngle = M_PI - includedAngle;     // Deflection angle

    if (bendAngle < 0.01 || bendAngle > M_PI - 0.01) {
        qDebug() << "createTangentArcFromPoints: lines are nearly collinear";
        return -1;
    }

    // ============================================
    // STEP 4: Calculate tangent points T1, T2
    // T = R * tan(bendAngle / 2)
    // ============================================
    double tangentDist = bendRadius * std::tan(bendAngle / 2.0);

    // T1 on line 1, going BACK from PI (opposite to d1 direction)
    double t1x = pix - tangentDist * d1x;
    double t1y = piy - tangentDist * d1y;
    double t1z = piz - tangentDist * d1z;

    // T2 on line 2, going BACK from PI (opposite to d2 direction)
    double t2x = pix - tangentDist * d2x;
    double t2y = piy - tangentDist * d2y;
    double t2z = piz - tangentDist * d2z;

    // ============================================
    // STEP 5: BendAxis approach
    // BendAxis = d1 × d2 (normal to bend plane)
    // ============================================
    double bendAxisX = d1y * d2z - d1z * d2y;
    double bendAxisY = d1z * d2x - d1x * d2z;
    double bendAxisZ = d1x * d2y - d1y * d2x;
    double bendAxisLen = std::sqrt(bendAxisX*bendAxisX + bendAxisY*bendAxisY + bendAxisZ*bendAxisZ);

    if (bendAxisLen < 1e-10) {
        qDebug() << "createTangentArcFromPoints: lines are collinear (no bend plane)";
        return -1;
    }

    // Normalize bend axis
    bendAxisX /= bendAxisLen;
    bendAxisY /= bendAxisLen;
    bendAxisZ /= bendAxisLen;

    // ============================================
    // STEP 6: Calculate toCenter direction
    // toCenter = d1 × BendAxis (perpendicular to d1, pointing inward)
    //
    // CRITICAL: Use d1 × BendAxis, NOT BendAxis × d1
    // This ensures the center is on the INSIDE of the bend
    // ============================================
    double toCenterX = d1y * bendAxisZ - d1z * bendAxisY;
    double toCenterY = d1z * bendAxisX - d1x * bendAxisZ;
    double toCenterZ = d1x * bendAxisY - d1y * bendAxisX;

    // Normalize (should already be unit length)
    double toCenterLen = std::sqrt(toCenterX*toCenterX + toCenterY*toCenterY + toCenterZ*toCenterZ);
    if (toCenterLen > 1e-10) {
        toCenterX /= toCenterLen;
        toCenterY /= toCenterLen;
        toCenterZ /= toCenterLen;
    }

    // ============================================
    // STEP 7: Calculate arc center
    // Center = T1 + toCenter × bendRadius
    // ============================================
    double centerX = t1x + toCenterX * bendRadius;
    double centerY = t1y + toCenterY * bendRadius;
    double centerZ = t1z + toCenterZ * bendRadius;

    // ============================================
    // STEP 8: Calculate arc midpoint
    // Midpoint = Center + normalize(PI - Center) × bendRadius
    // ============================================
    double bisX = pix - centerX;
    double bisY = piy - centerY;
    double bisZ = piz - centerZ;
    double bisLen = std::sqrt(bisX*bisX + bisY*bisY + bisZ*bisZ);

    if (bisLen < 1e-10) {
        qDebug() << "createTangentArcFromPoints: center is at PI (unexpected)";
        return -1;
    }

    bisX /= bisLen; bisY /= bisLen; bisZ /= bisLen;

    double midX = centerX + bendRadius * bisX;
    double midY = centerY + bendRadius * bisY;
    double midZ = centerZ + bendRadius * bisZ;

    // ============================================
    // STEP 9: Update geometry
    // Move selected endpoints to tangent points
    // Create arc through T1 -> M -> T2
    // ============================================
    m_points[point1Idx]->setPosition(t1x, t1y, t1z);
    m_points[point2Idx]->setPosition(t2x, t2y, t2z);

    // Create midpoint for the arc
    int midIdx = addPoint(midX, midY, midZ);

    // Create arc segment: point1 -> Mid -> point2
    int arcIndex = createArcSegment(point1Idx, midIdx, point2Idx);

    updateVisualization();

    return arcIndex;
}
```

## Common Mistakes and Fixes

### Wrong Arc Direction (Arc on outside instead of inside)

**Symptom**: Arc curves away from the bend instead of into it.

**Cause**: Using `BendAxis × d1` instead of `d1 × BendAxis` for toCenter.

**Fix**:
```cpp
// WRONG - arc on outside
double toCenterX = bendAxisY * d1z - bendAxisZ * d1y;

// CORRECT - arc on inside
double toCenterX = d1y * bendAxisZ - d1z * bendAxisY;
```

### Arc Not Tangent to Line Segments

**Symptom**: Visible kink at T1 and T2 points.

**Cause**: Endpoints not moved to calculated tangent points.

**Fix**: Always update the selected point positions to T1, T2:
```cpp
m_points[point1Idx]->setPosition(t1x, t1y, t1z);
m_points[point2Idx]->setPosition(t2x, t2y, t2z);
```

### Midpoint in Wrong Position

**Symptom**: Arc doesn't curve smoothly or goes the wrong way.

**Cause**: Midpoint calculated incorrectly.

**Fix**: Midpoint should be at distance R from center, in direction toward PI:
```cpp
double midX = centerX + bendRadius * normalize(PI - Center).x;
```

### Points Not Coplanar (Arc not on bend plane)

**Symptom**: Arc and straight segments don't appear to lie on the same plane when viewed from different angles.

**Cause**: Original points P0, P3 were not on the same plane as ep1, ep2.

**Fix**: Project P0 and P3 onto the bend plane before calculating tangent points:
```cpp
// After calculating BendAxis, project P0 and P3
double p0_dist = dot(P0 - ep1, BendAxis);
P0_projected = P0 - p0_dist * BendAxis;

double p3_dist = dot(P3 - ep1, BendAxis);
P3_projected = P3 - p3_dist * BendAxis;

// Then recalculate d1, d2 with projected points
```

## Reference

- Based on TubeGeometry implementation from Mach3WPF project
- Uses BendAxis approach for consistent 3D arc generation
- Suitable for tube bending CAD/CAM applications

## Version History

- **2026-01-13 (v2)**: Added coplanarity projection - projects P0 and P3 onto bend plane before arc calculation
- **2026-01-13 (v1)**: Initial working implementation with BendAxis approach
- Key fix: Changed `CrossProduct(BendAxis, d1)` to `CrossProduct(d1, BendAxis)` for correct arc direction

## Files

- Implementation: `src/viewer/SegmentManager.cpp`
- Header: `src/viewer/SegmentManager.h`
- Function: `createTangentArcFromPoints(int point1Idx, int point2Idx, double bendRadius)`
