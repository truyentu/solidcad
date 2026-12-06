/**
 * @file SegmentManager.cpp
 * @brief Implementation of segment-based centerline editing
 */

#include "SegmentManager.h"
#include "core/occt/TubeBuilder.h"

#include <vtkRenderer.h>
#include <vtkProperty.h>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkPolyLine.h>
#include <vtkCoordinate.h>
#include <vtkRenderWindow.h>
#include <vtkPropPicker.h>

#include <cmath>
#include <algorithm>
#include <map>
#include <QDebug>

SegmentManager::SegmentManager(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
    createVisualizationActors();
}

SegmentManager::~SegmentManager()
{
    // Clear points (removes their actors)
    m_points.clear();

    // Remove actors from renderer
    if (m_renderer) {
        if (m_centerlineActor) m_renderer->RemoveActor(m_centerlineActor);
        if (m_tubeActor) m_renderer->RemoveActor(m_tubeActor);
    }
}

void SegmentManager::createVisualizationActors()
{
    // Centerline polydata and actor
    m_centerlinePolyData = vtkSmartPointer<vtkPolyData>::New();

    vtkSmartPointer<vtkPolyDataMapper> centerlineMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    centerlineMapper->SetInputData(m_centerlinePolyData);

    m_centerlineActor = vtkSmartPointer<vtkActor>::New();
    m_centerlineActor->SetMapper(centerlineMapper);
    m_centerlineActor->GetProperty()->SetColor(m_centerlineColor);
    m_centerlineActor->GetProperty()->SetLineWidth(3.0);

    // Tube filter and actor
    m_tubeFilter = vtkSmartPointer<vtkTubeFilter>::New();
    m_tubeFilter->SetInputData(m_centerlinePolyData);
    m_tubeFilter->SetRadius(m_tubeRadius);
    m_tubeFilter->SetNumberOfSides(20);
    m_tubeFilter->CappingOn();

    vtkSmartPointer<vtkPolyDataMapper> tubeMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    tubeMapper->SetInputConnection(m_tubeFilter->GetOutputPort());

    m_tubeActor = vtkSmartPointer<vtkActor>::New();
    m_tubeActor->SetMapper(tubeMapper);
    m_tubeActor->GetProperty()->SetColor(m_tubeColor);
    m_tubeActor->GetProperty()->SetOpacity(m_tubeOpacity);

    // Add to renderer
    if (m_renderer) {
        m_renderer->AddActor(m_centerlineActor);
        m_renderer->AddActor(m_tubeActor);
    }
}

// === Point Management ===

int SegmentManager::addPoint(double x, double y, double z)
{
    auto point = std::make_unique<DraggablePointWidget>(m_renderer);
    point->setPosition(x, y, z);
    point->setRadius(m_pointRadius);
    point->setColor(m_pointColor[0], m_pointColor[1], m_pointColor[2]);
    point->setSelectedColor(m_selectedPointColor[0], m_selectedPointColor[1], m_selectedPointColor[2]);
    point->setHoverColor(m_hoverPointColor[0], m_hoverPointColor[1], m_hoverPointColor[2]);

    int index = static_cast<int>(m_points.size());
    point->setIndex(index);

    // Connect signals
    connect(point.get(), &DraggablePointWidget::positionChanged,
            this, [this](int idx, double px, double py, double pz) {
        updateVisualization();
        emit pointMoved(idx, px, py, pz);
    });

    m_points.push_back(std::move(point));

    updateVisualization();
    emit pointAdded(index);

    return index;
}

void SegmentManager::updatePoint(int index, double x, double y, double z)
{
    if (index >= 0 && index < static_cast<int>(m_points.size())) {
        m_points[index]->setPosition(x, y, z);
        updateVisualization();
        emit pointMoved(index, x, y, z);
    }
}

void SegmentManager::removePoint(int index)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) return;

    // Remove segments that use this point
    m_segments.erase(
        std::remove_if(m_segments.begin(), m_segments.end(),
            [index](const Segment& seg) {
                for (int idx : seg.pointIndices) {
                    if (idx == index) return true;
                }
                return false;
            }),
        m_segments.end()
    );

    // Update indices in remaining segments
    for (auto& seg : m_segments) {
        for (int& idx : seg.pointIndices) {
            if (idx > index) idx--;
        }
    }

    // Remove the point
    m_points.erase(m_points.begin() + index);

    // Update point indices
    for (int i = 0; i < static_cast<int>(m_points.size()); ++i) {
        m_points[i]->setIndex(i);
    }

    // Adjust selection
    if (m_selectedPointIndex == index) {
        m_selectedPointIndex = -1;
    } else if (m_selectedPointIndex > index) {
        m_selectedPointIndex--;
    }

    updateVisualization();
    emit pointRemoved(index);
}

bool SegmentManager::getPoint(int index, double& x, double& y, double& z) const
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return false;
    }
    m_points[index]->getPosition(x, y, z);
    return true;
}

int SegmentManager::pointCount() const
{
    return static_cast<int>(m_points.size());
}

void SegmentManager::clearAll()
{
    m_segments.clear();
    m_points.clear();
    m_selectedPointIndex = -1;
    m_hoveredPointIndex = -1;
    updateVisualization();
}

// === Segment Management ===

int SegmentManager::createLineSegment(int pointIndex1, int pointIndex2)
{
    if (pointIndex1 < 0 || pointIndex1 >= static_cast<int>(m_points.size()) ||
        pointIndex2 < 0 || pointIndex2 >= static_cast<int>(m_points.size()) ||
        pointIndex1 == pointIndex2) {
        return -1;
    }

    Segment seg;
    seg.type = SegmentType::Line;
    seg.pointIndices = {pointIndex1, pointIndex2};
    seg.isValid = true;

    int index = static_cast<int>(m_segments.size());
    m_segments.push_back(seg);

    updateVisualization();
    emit segmentCreated(index);

    return index;
}

int SegmentManager::createArcSegment(int startIdx, int midIdx, int endIdx)
{
    if (startIdx < 0 || startIdx >= static_cast<int>(m_points.size()) ||
        midIdx < 0 || midIdx >= static_cast<int>(m_points.size()) ||
        endIdx < 0 || endIdx >= static_cast<int>(m_points.size())) {
        return -1;
    }

    // Get point positions
    double x1, y1, z1, x2, y2, z2, x3, y3, z3;
    m_points[startIdx]->getPosition(x1, y1, z1);
    m_points[midIdx]->getPosition(x2, y2, z2);
    m_points[endIdx]->getPosition(x3, y3, z3);

    Segment seg;
    seg.type = SegmentType::Arc;
    seg.pointIndices = {startIdx, midIdx, endIdx};

    // Calculate arc parameters
    std::array<double, 3> p1 = {x1, y1, z1};
    std::array<double, 3> p2 = {x2, y2, z2};
    std::array<double, 3> p3 = {x3, y3, z3};

    seg.isValid = calculateArcParameters(p1, p2, p3, seg);

    int index = static_cast<int>(m_segments.size());
    m_segments.push_back(seg);

    updateVisualization();
    emit segmentCreated(index);

    return index;
}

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
        qDebug() << "createTangentArcFromPoints: points must be endpoints of line segments"
                 << "seg1Index=" << seg1Index << "seg2Index=" << seg2Index;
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
    double ep1x, ep1y, ep1z;  // Selected endpoint on seg1
    double p0x, p0y, p0z;     // Other end of seg1

    if (seg1EndpointPos == 0) {
        m_points[seg1.pointIndices[0]]->getPosition(ep1x, ep1y, ep1z);
        m_points[seg1.pointIndices[1]]->getPosition(p0x, p0y, p0z);
    } else {
        m_points[seg1.pointIndices[1]]->getPosition(ep1x, ep1y, ep1z);
        m_points[seg1.pointIndices[0]]->getPosition(p0x, p0y, p0z);
    }

    double ep2x, ep2y, ep2z;  // Selected endpoint on seg2
    double p3x, p3y, p3z;     // Other end of seg2

    if (seg2EndpointPos == 0) {
        m_points[seg2.pointIndices[0]]->getPosition(ep2x, ep2y, ep2z);
        m_points[seg2.pointIndices[1]]->getPosition(p3x, p3y, p3z);
    } else {
        m_points[seg2.pointIndices[1]]->getPosition(ep2x, ep2y, ep2z);
        m_points[seg2.pointIndices[0]]->getPosition(p3x, p3y, p3z);
    }

    // ============================================
    // TANGENT ARC CALCULATION WITH COPLANARITY PROJECTION
    // Steps:
    // 1. Calculate initial direction vectors
    // 2. Calculate BendAxis (normal to bend plane)
    // 3. Project P0 and P3 onto bend plane (ensure coplanarity)
    // 4. Recalculate directions with projected points
    // 5. Find PI (Point of Intersection) of the two lines
    // 6. Calculate tangent points T1, T2 based on bendRadius
    // 7. Arc center is perpendicular to both lines at T1, T2
    // ============================================

    // STEP 1: Calculate initial direction vectors (pointing TOWARD the junction)
    double d1x = ep1x - p0x, d1y = ep1y - p0y, d1z = ep1z - p0z;
    double len1 = std::sqrt(d1x*d1x + d1y*d1y + d1z*d1z);

    double d2x = ep2x - p3x, d2y = ep2y - p3y, d2z = ep2z - p3z;
    double len2 = std::sqrt(d2x*d2x + d2y*d2y + d2z*d2z);

    if (len1 < 1e-10 || len2 < 1e-10) {
        qDebug() << "createTangentArcFromPoints: degenerate line segment";
        return -1;
    }

    // Normalize
    d1x /= len1; d1y /= len1; d1z /= len1;
    d2x /= len2; d2y /= len2; d2z /= len2;

    // STEP 2: Calculate BendAxis from initial directions
    // BendAxis = CrossProduct(d1, d2) - normal to the bend plane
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

    qDebug() << "createTangentArcFromPoints: BendAxis=(" << bendAxisX << "," << bendAxisY << "," << bendAxisZ << ")";

    // ============================================
    // STEP 3: Project P0 and P3 onto the bend plane
    // Bend plane passes through ep1 (or ep2) with normal = BendAxis
    // Projection formula: projected = P - dot(P - planeOrigin, normal) * normal
    // ============================================

    // Use ep1 as the plane origin (it's on the bend plane by definition)
    double planeOriginX = ep1x, planeOriginY = ep1y, planeOriginZ = ep1z;

    // Project P0 onto bend plane
    double p0_to_origin_x = p0x - planeOriginX;
    double p0_to_origin_y = p0y - planeOriginY;
    double p0_to_origin_z = p0z - planeOriginZ;
    double p0_dist = p0_to_origin_x * bendAxisX + p0_to_origin_y * bendAxisY + p0_to_origin_z * bendAxisZ;

    double p0_proj_x = p0x - p0_dist * bendAxisX;
    double p0_proj_y = p0y - p0_dist * bendAxisY;
    double p0_proj_z = p0z - p0_dist * bendAxisZ;

    // Project P3 onto bend plane
    double p3_to_origin_x = p3x - planeOriginX;
    double p3_to_origin_y = p3y - planeOriginY;
    double p3_to_origin_z = p3z - planeOriginZ;
    double p3_dist = p3_to_origin_x * bendAxisX + p3_to_origin_y * bendAxisY + p3_to_origin_z * bendAxisZ;

    double p3_proj_x = p3x - p3_dist * bendAxisX;
    double p3_proj_y = p3y - p3_dist * bendAxisY;
    double p3_proj_z = p3z - p3_dist * bendAxisZ;

    qDebug() << "createTangentArcFromPoints: P0 projection distance=" << p0_dist << ", P3 projection distance=" << p3_dist;

    // Update the actual point positions in the system for coplanarity
    // Get the point indices for P0 and P3
    int p0Idx = (seg1EndpointPos == 0) ? seg1.pointIndices[1] : seg1.pointIndices[0];
    int p3Idx = (seg2EndpointPos == 0) ? seg2.pointIndices[1] : seg2.pointIndices[0];

    // Update P0 and P3 to their projected positions
    m_points[p0Idx]->setPosition(p0_proj_x, p0_proj_y, p0_proj_z);
    m_points[p3Idx]->setPosition(p3_proj_x, p3_proj_y, p3_proj_z);

    qDebug() << "createTangentArcFromPoints: Updated P0 (idx=" << p0Idx << ") and P3 (idx=" << p3Idx << ") to bend plane";

    // ============================================
    // STEP 4: Recalculate direction vectors with projected points
    // ============================================
    d1x = ep1x - p0_proj_x; d1y = ep1y - p0_proj_y; d1z = ep1z - p0_proj_z;
    len1 = std::sqrt(d1x*d1x + d1y*d1y + d1z*d1z);

    d2x = ep2x - p3_proj_x; d2y = ep2y - p3_proj_y; d2z = ep2z - p3_proj_z;
    len2 = std::sqrt(d2x*d2x + d2y*d2y + d2z*d2z);

    if (len1 < 1e-10 || len2 < 1e-10) {
        qDebug() << "createTangentArcFromPoints: degenerate line segment after projection";
        return -1;
    }

    // Normalize
    d1x /= len1; d1y /= len1; d1z /= len1;
    d2x /= len2; d2y /= len2; d2z /= len2;

    // ============================================
    // STEP 5: Find PI (Point of Intersection) of the two lines
    // Line 1: ep1 + t * d1
    // Line 2: ep2 + s * d2
    // ============================================
    double w0x = ep1x - ep2x, w0y = ep1y - ep2y, w0z = ep1z - ep2z;

    double a = d1x*d1x + d1y*d1y + d1z*d1z;  // = 1
    double b = d1x*d2x + d1y*d2y + d1z*d2z;
    double c = d2x*d2x + d2y*d2y + d2z*d2z;  // = 1
    double d = d1x*w0x + d1y*w0y + d1z*w0z;
    double e = d2x*w0x + d2y*w0y + d2z*w0z;

    double denom = a*c - b*b;

    if (std::abs(denom) < 1e-10) {
        qDebug() << "createTangentArcFromPoints: lines are parallel";
        return -1;
    }

    double t_pi = (b*e - c*d) / denom;
    double s_pi = (a*e - b*d) / denom;

    // PI on line 1 and line 2 (use average for skew lines, but should be same after projection)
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
    // STEP 6: Calculate bend angle and tangent points
    // ============================================
    double cosAngle = d1x*d2x + d1y*d2y + d1z*d2z;
    if (cosAngle > 1.0) cosAngle = 1.0;
    if (cosAngle < -1.0) cosAngle = -1.0;

    double includedAngle = std::acos(cosAngle);  // Angle between the two directions
    double bendAngle = M_PI - includedAngle;     // Deflection angle

    if (bendAngle < 0.01 || bendAngle > M_PI - 0.01) {
        qDebug() << "createTangentArcFromPoints: lines are nearly collinear or anti-parallel";
        return -1;
    }

    // Tangent distance from PI: T = R * tan(bendAngle/2)
    double tangentDist = bendRadius * std::tan(bendAngle / 2.0);

    qDebug() << "createTangentArcFromPoints: includedAngle=" << (includedAngle * 180.0 / M_PI)
             << "deg, bendAngle=" << (bendAngle * 180.0 / M_PI)
             << "deg, tangentDist=" << tangentDist << "bendRadius=" << bendRadius;

    // Tangent points (on the lines, at distance tangentDist from PI)
    // T1 is on line 1, going BACK from PI (opposite to d1 direction)
    double t1x = pix - tangentDist * d1x;
    double t1y = piy - tangentDist * d1y;
    double t1z = piz - tangentDist * d1z;

    // T2 is on line 2, going BACK from PI (opposite to d2 direction)
    double t2x = pix - tangentDist * d2x;
    double t2y = piy - tangentDist * d2y;
    double t2z = piz - tangentDist * d2z;

    // ============================================
    // STEP 7: Recalculate BendAxis with projected directions (should be same)
    // ============================================
    bendAxisX = d1y * d2z - d1z * d2y;
    bendAxisY = d1z * d2x - d1x * d2z;
    bendAxisZ = d1x * d2y - d1y * d2x;
    bendAxisLen = std::sqrt(bendAxisX*bendAxisX + bendAxisY*bendAxisY + bendAxisZ*bendAxisZ);

    if (bendAxisLen < 1e-10) {
        qDebug() << "createTangentArcFromPoints: lines are collinear after projection";
        return -1;
    }

    // Normalize bend axis
    bendAxisX /= bendAxisLen;
    bendAxisY /= bendAxisLen;
    bendAxisZ /= bendAxisLen;

    qDebug() << "createTangentArcFromPoints: BendAxis=(" << bendAxisX << "," << bendAxisY << "," << bendAxisZ << ")";

    // Direction from T1 to Center:
    // We need the perpendicular direction from d1 that points INWARD (toward the bend)
    //
    // CrossProduct(d1, BendAxis) gives a vector perpendicular to d1, in the bend plane
    // This should point inward because:
    // - d1 points toward PI
    // - BendAxis = d1 × d2 (right-hand rule)
    // - d1 × BendAxis = d1 × (d1 × d2) points toward the inside of the bend
    //
    // Alternative: use -CrossProduct(BendAxis, d1) = CrossProduct(d1, BendAxis)
    double toCenterX = d1y * bendAxisZ - d1z * bendAxisY;
    double toCenterY = d1z * bendAxisX - d1x * bendAxisZ;
    double toCenterZ = d1x * bendAxisY - d1y * bendAxisX;

    // Normalize (should already be unit length but ensure)
    double toCenterLen = std::sqrt(toCenterX*toCenterX + toCenterY*toCenterY + toCenterZ*toCenterZ);
    if (toCenterLen > 1e-10) {
        toCenterX /= toCenterLen;
        toCenterY /= toCenterLen;
        toCenterZ /= toCenterLen;
    }

    qDebug() << "createTangentArcFromPoints: toCenter=(" << toCenterX << "," << toCenterY << "," << toCenterZ << ")";

    // Arc center = T1 + toCenter * bendRadius
    double centerX = t1x + toCenterX * bendRadius;
    double centerY = t1y + toCenterY * bendRadius;
    double centerZ = t1z + toCenterZ * bendRadius;

    // Midpoint on arc: from center, move toward PI (bisector direction)
    // Bisector from center toward PI
    double bisX = pix - centerX;
    double bisY = piy - centerY;
    double bisZ = piz - centerZ;
    double bisLen = std::sqrt(bisX*bisX + bisY*bisY + bisZ*bisZ);

    if (bisLen < 1e-10) {
        qDebug() << "createTangentArcFromPoints: center is at PI (unexpected)";
        return -1;
    }

    bisX /= bisLen; bisY /= bisLen; bisZ /= bisLen;

    // Midpoint = Center + bisector * bendRadius (on the arc, closest to PI)
    double midX = centerX + bendRadius * bisX;
    double midY = centerY + bendRadius * bisY;
    double midZ = centerZ + bendRadius * bisZ;

    // Verify distances
    double distCenterT1 = std::sqrt((centerX-t1x)*(centerX-t1x) +
                                     (centerY-t1y)*(centerY-t1y) +
                                     (centerZ-t1z)*(centerZ-t1z));
    double distCenterT2 = std::sqrt((centerX-t2x)*(centerX-t2x) +
                                     (centerY-t2y)*(centerY-t2y) +
                                     (centerZ-t2z)*(centerZ-t2z));
    double distCenterMid = std::sqrt((centerX-midX)*(centerX-midX) +
                                      (centerY-midY)*(centerY-midY) +
                                      (centerZ-midZ)*(centerZ-midZ));

    qDebug() << "createTangentArcFromPoints: dist(C,T1)=" << distCenterT1
             << "dist(C,T2)=" << distCenterT2 << "dist(C,Mid)=" << distCenterMid
             << "bendRadius=" << bendRadius;

    qDebug() << "createTangentArcFromPoints: T1=(" << t1x << "," << t1y << "," << t1z << ")";
    qDebug() << "createTangentArcFromPoints: T2=(" << t2x << "," << t2y << "," << t2z << ")";
    qDebug() << "createTangentArcFromPoints: Center=(" << centerX << "," << centerY << "," << centerZ << ")";
    qDebug() << "createTangentArcFromPoints: Mid=(" << midX << "," << midY << "," << midZ << ")";

    // Update the selected endpoints to the tangent points
    // This ensures the line segments end at the tangent points (smooth connection)
    m_points[point1Idx]->setPosition(t1x, t1y, t1z);
    m_points[point2Idx]->setPosition(t2x, t2y, t2z);

    // Create midpoint for the arc
    int midIdx = addPoint(midX, midY, midZ);

    // Create arc segment: point1 -> Mid -> point2
    int arcIndex = createArcSegment(point1Idx, midIdx, point2Idx);

    // Rebuild bend list after creating new arc
    buildBendList();

    updateVisualization();

    return arcIndex;
}

void SegmentManager::recalculateBendCoplanarity(int movedPointIdx)
{
    // Find which bend (arc segment) contains this point
    // A bend consists of: Line1 -> Arc -> Line2
    // Arc has 3 points: T1 (start), M (mid), T2 (end)
    // Line1 has: P0 -> T1
    // Line2 has: T2 -> P3

    if (movedPointIdx < 0 || movedPointIdx >= static_cast<int>(m_points.size())) {
        return;
    }

    // Find arc segment containing this point
    int arcSegIdx = -1;
    int pointPosInArc = -1;  // 0=start(T1), 1=mid(M), 2=end(T2)

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Arc || seg.pointIndices.size() < 3) continue;

        for (int j = 0; j < 3; ++j) {
            if (seg.pointIndices[j] == movedPointIdx) {
                arcSegIdx = i;
                pointPosInArc = j;
                break;
            }
        }
        if (arcSegIdx >= 0) break;
    }

    // Also check if this point is an endpoint of a line that connects to an arc
    int lineSegIdx = -1;
    int lineEndpointPos = -1;  // 0=start, 1=end

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Line || seg.pointIndices.size() < 2) continue;

        if (seg.pointIndices[0] == movedPointIdx) {
            lineSegIdx = i;
            lineEndpointPos = 0;
            break;
        } else if (seg.pointIndices[1] == movedPointIdx) {
            lineSegIdx = i;
            lineEndpointPos = 1;
            break;
        }
    }

    if (arcSegIdx < 0 && lineSegIdx < 0) {
        qDebug() << "recalculateBendCoplanarity: point" << movedPointIdx << "not in any bend";
        return;
    }

    // If point is in a line, find the connected arc
    if (arcSegIdx < 0 && lineSegIdx >= 0) {
        const Segment& lineSeg = m_segments[lineSegIdx];
        int otherEndpoint = (lineEndpointPos == 0) ? lineSeg.pointIndices[1] : lineSeg.pointIndices[0];

        // Find arc that has this endpoint as T1 or T2
        for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
            const Segment& seg = m_segments[i];
            if (seg.type != SegmentType::Arc || seg.pointIndices.size() < 3) continue;

            if (seg.pointIndices[0] == otherEndpoint) {
                arcSegIdx = i;
                break;
            } else if (seg.pointIndices[2] == otherEndpoint) {
                arcSegIdx = i;
                break;
            }
        }
    }

    if (arcSegIdx < 0) {
        qDebug() << "recalculateBendCoplanarity: no arc found for point" << movedPointIdx;
        return;
    }

    const Segment& arcSeg = m_segments[arcSegIdx];
    int t1Idx = arcSeg.pointIndices[0];
    int midIdx = arcSeg.pointIndices[1];
    int t2Idx = arcSeg.pointIndices[2];

    // Find the two line segments connected to this arc
    int line1Idx = -1, line2Idx = -1;
    int p0Idx = -1, p3Idx = -1;

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Line || seg.pointIndices.size() < 2) continue;

        // Line connected to T1
        if (seg.pointIndices[0] == t1Idx) {
            line1Idx = i;
            p0Idx = seg.pointIndices[1];
        } else if (seg.pointIndices[1] == t1Idx) {
            line1Idx = i;
            p0Idx = seg.pointIndices[0];
        }

        // Line connected to T2
        if (seg.pointIndices[0] == t2Idx) {
            line2Idx = i;
            p3Idx = seg.pointIndices[1];
        } else if (seg.pointIndices[1] == t2Idx) {
            line2Idx = i;
            p3Idx = seg.pointIndices[0];
        }
    }

    if (line1Idx < 0 || line2Idx < 0 || p0Idx < 0 || p3Idx < 0) {
        qDebug() << "recalculateBendCoplanarity: incomplete bend structure";
        return;
    }

    qDebug() << "recalculateBendCoplanarity: found bend with arc" << arcSegIdx
             << "P0=" << p0Idx << "T1=" << t1Idx << "M=" << midIdx << "T2=" << t2Idx << "P3=" << p3Idx;

    // Get all point positions
    double p0x, p0y, p0z, t1x, t1y, t1z, mx, my, mz, t2x, t2y, t2z, p3x, p3y, p3z;
    m_points[p0Idx]->getPosition(p0x, p0y, p0z);
    m_points[t1Idx]->getPosition(t1x, t1y, t1z);
    m_points[midIdx]->getPosition(mx, my, mz);
    m_points[t2Idx]->getPosition(t2x, t2y, t2z);
    m_points[p3Idx]->getPosition(p3x, p3y, p3z);

    // Calculate new bend plane from line directions
    // d1: P0 -> T1, d2: P3 -> T2
    double d1x = t1x - p0x, d1y = t1y - p0y, d1z = t1z - p0z;
    double len1 = std::sqrt(d1x*d1x + d1y*d1y + d1z*d1z);

    double d2x = t2x - p3x, d2y = t2y - p3y, d2z = t2z - p3z;
    double len2 = std::sqrt(d2x*d2x + d2y*d2y + d2z*d2z);

    if (len1 < 1e-10 || len2 < 1e-10) {
        qDebug() << "recalculateBendCoplanarity: degenerate segments";
        return;
    }

    d1x /= len1; d1y /= len1; d1z /= len1;
    d2x /= len2; d2y /= len2; d2z /= len2;

    // BendAxis = d1 × d2
    double bendAxisX = d1y * d2z - d1z * d2y;
    double bendAxisY = d1z * d2x - d1x * d2z;
    double bendAxisZ = d1x * d2y - d1y * d2x;
    double bendAxisLen = std::sqrt(bendAxisX*bendAxisX + bendAxisY*bendAxisY + bendAxisZ*bendAxisZ);

    if (bendAxisLen < 1e-10) {
        qDebug() << "recalculateBendCoplanarity: lines are collinear";
        return;
    }

    bendAxisX /= bendAxisLen;
    bendAxisY /= bendAxisLen;
    bendAxisZ /= bendAxisLen;

    // Use T1 as plane origin (it's on the bend plane)
    double planeOriginX = t1x, planeOriginY = t1y, planeOriginZ = t1z;

    // Project all points except the moved one onto the new bend plane
    // Points to potentially project: P0, T1, M, T2, P3
    auto projectPoint = [&](int idx, double& px, double& py, double& pz) {
        if (idx == movedPointIdx) return;  // Don't project the moved point

        double ox, oy, oz;
        m_points[idx]->getPosition(ox, oy, oz);

        double toOriginX = ox - planeOriginX;
        double toOriginY = oy - planeOriginY;
        double toOriginZ = oz - planeOriginZ;
        double dist = toOriginX * bendAxisX + toOriginY * bendAxisY + toOriginZ * bendAxisZ;

        if (std::abs(dist) > 1e-6) {
            double projX = ox - dist * bendAxisX;
            double projY = oy - dist * bendAxisY;
            double projZ = oz - dist * bendAxisZ;
            m_points[idx]->setPosition(projX, projY, projZ);
            qDebug() << "  Projected point" << idx << "by distance" << dist;
        }
    };

    projectPoint(p0Idx, p0x, p0y, p0z);
    projectPoint(t1Idx, t1x, t1y, t1z);
    projectPoint(midIdx, mx, my, mz);
    projectPoint(t2Idx, t2x, t2y, t2z);
    projectPoint(p3Idx, p3x, p3y, p3z);

    updateVisualization();
    qDebug() << "recalculateBendCoplanarity: completed for bend containing point" << movedPointIdx;
}

void SegmentManager::recalculateTangentArc(int movedPointIdx)
{
    // This function recalculates tangent points T1, T2 and midpoint M
    // when P0 or P3 (the outer endpoints of a bend) are dragged.
    // This maintains tangency between the arc and line segments.

    if (movedPointIdx < 0 || movedPointIdx >= static_cast<int>(m_points.size())) {
        return;
    }

    // Find if this point is P0 or P3 of a bend structure
    // A bend is: Line1(P0->T1) + Arc(T1->M->T2) + Line2(T2->P3)

    // First, find a line segment where movedPointIdx is an endpoint
    int lineSegIdx = -1;
    int lineEndpointPos = -1;  // 0 = movedPoint is start, 1 = movedPoint is end
    int otherEndpointIdx = -1;

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Line || seg.pointIndices.size() < 2) continue;

        if (seg.pointIndices[0] == movedPointIdx) {
            lineSegIdx = i;
            lineEndpointPos = 0;
            otherEndpointIdx = seg.pointIndices[1];
            break;
        } else if (seg.pointIndices[1] == movedPointIdx) {
            lineSegIdx = i;
            lineEndpointPos = 1;
            otherEndpointIdx = seg.pointIndices[0];
            break;
        }
    }

    if (lineSegIdx < 0 || otherEndpointIdx < 0) {
        // Not an endpoint of a line segment
        return;
    }

    // Check if the other endpoint (T1 or T2) is part of an arc
    int arcSegIdx = -1;
    int arcEndpointPos = -1;  // 0 = T1, 2 = T2

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Arc || seg.pointIndices.size() < 3) continue;

        if (seg.pointIndices[0] == otherEndpointIdx) {
            arcSegIdx = i;
            arcEndpointPos = 0;  // otherEndpoint is T1
            break;
        } else if (seg.pointIndices[2] == otherEndpointIdx) {
            arcSegIdx = i;
            arcEndpointPos = 2;  // otherEndpoint is T2
            break;
        }
    }

    if (arcSegIdx < 0) {
        // Line is not connected to an arc
        return;
    }

    // Now we have a bend structure. Find all indices.
    const Segment& arcSeg = m_segments[arcSegIdx];
    int t1Idx = arcSeg.pointIndices[0];
    int midIdx = arcSeg.pointIndices[1];
    int t2Idx = arcSeg.pointIndices[2];

    // Find the other line segment connected to the arc
    int otherLineIdx = -1;
    int otherP0OrP3Idx = -1;
    int searchTIdx = (arcEndpointPos == 0) ? t2Idx : t1Idx;

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        if (i == lineSegIdx) continue;
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Line || seg.pointIndices.size() < 2) continue;

        if (seg.pointIndices[0] == searchTIdx) {
            otherLineIdx = i;
            otherP0OrP3Idx = seg.pointIndices[1];
            break;
        } else if (seg.pointIndices[1] == searchTIdx) {
            otherLineIdx = i;
            otherP0OrP3Idx = seg.pointIndices[0];
            break;
        }
    }

    if (otherLineIdx < 0 || otherP0OrP3Idx < 0) {
        qDebug() << "recalculateTangentArc: incomplete bend structure";
        return;
    }

    // Determine P0 and P3
    int p0Idx, p3Idx;
    if (arcEndpointPos == 0) {
        // movedPoint is connected to T1, so movedPoint is P0
        p0Idx = movedPointIdx;
        p3Idx = otherP0OrP3Idx;
    } else {
        // movedPoint is connected to T2, so movedPoint is P3
        p0Idx = otherP0OrP3Idx;
        p3Idx = movedPointIdx;
    }

    qDebug() << "recalculateTangentArc: P0=" << p0Idx << "T1=" << t1Idx
             << "M=" << midIdx << "T2=" << t2Idx << "P3=" << p3Idx;

    // Get current positions
    double p0x, p0y, p0z, t1x, t1y, t1z, t2x, t2y, t2z, p3x, p3y, p3z;
    m_points[p0Idx]->getPosition(p0x, p0y, p0z);
    m_points[t1Idx]->getPosition(t1x, t1y, t1z);
    m_points[t2Idx]->getPosition(t2x, t2y, t2z);
    m_points[p3Idx]->getPosition(p3x, p3y, p3z);

    // Calculate current bend radius from arc (use distance from current center to T1)
    // Since we're recalculating, we'll preserve the original bend radius
    double bendRadius = arcSeg.radius;
    if (bendRadius < 1.0) bendRadius = m_tubeRadius * 1.5;  // Fallback

    qDebug() << "recalculateTangentArc: using bendRadius=" << bendRadius;

    // Calculate line directions toward the junction
    // d1: P0 -> T1 direction (use current T1 as reference for direction)
    double d1x = t1x - p0x, d1y = t1y - p0y, d1z = t1z - p0z;
    double len1 = std::sqrt(d1x*d1x + d1y*d1y + d1z*d1z);

    // d2: P3 -> T2 direction
    double d2x = t2x - p3x, d2y = t2y - p3y, d2z = t2z - p3z;
    double len2 = std::sqrt(d2x*d2x + d2y*d2y + d2z*d2z);

    if (len1 < 1e-10 || len2 < 1e-10) {
        qDebug() << "recalculateTangentArc: degenerate lines";
        return;
    }

    d1x /= len1; d1y /= len1; d1z /= len1;
    d2x /= len2; d2y /= len2; d2z /= len2;

    // Calculate BendAxis = d1 x d2
    double bendAxisX = d1y * d2z - d1z * d2y;
    double bendAxisY = d1z * d2x - d1x * d2z;
    double bendAxisZ = d1x * d2y - d1y * d2x;
    double bendAxisLen = std::sqrt(bendAxisX*bendAxisX + bendAxisY*bendAxisY + bendAxisZ*bendAxisZ);

    if (bendAxisLen < 1e-10) {
        qDebug() << "recalculateTangentArc: lines are collinear";
        return;
    }

    bendAxisX /= bendAxisLen;
    bendAxisY /= bendAxisLen;
    bendAxisZ /= bendAxisLen;

    // Find PI (intersection point) of the two lines
    // Line 1: P0 + t * d1
    // Line 2: P3 + s * d2
    double w0x = p0x - p3x, w0y = p0y - p3y, w0z = p0z - p3z;

    double a = d1x*d1x + d1y*d1y + d1z*d1z;  // = 1
    double b = d1x*d2x + d1y*d2y + d1z*d2z;
    double c = d2x*d2x + d2y*d2y + d2z*d2z;  // = 1
    double d = d1x*w0x + d1y*w0y + d1z*w0z;
    double e = d2x*w0x + d2y*w0y + d2z*w0z;

    double denom = a*c - b*b;
    if (std::abs(denom) < 1e-10) {
        qDebug() << "recalculateTangentArc: lines are parallel";
        return;
    }

    double t_pi = (b*e - c*d) / denom;

    // PI on line 1
    double pix = p0x + t_pi * d1x;
    double piy = p0y + t_pi * d1y;
    double piz = p0z + t_pi * d1z;

    // Calculate bend angle
    double cosAngle = d1x*d2x + d1y*d2y + d1z*d2z;
    if (cosAngle > 1.0) cosAngle = 1.0;
    if (cosAngle < -1.0) cosAngle = -1.0;

    double includedAngle = std::acos(cosAngle);
    double bendAngle = M_PI - includedAngle;

    if (bendAngle < 0.01 || bendAngle > M_PI - 0.01) {
        qDebug() << "recalculateTangentArc: lines are nearly collinear";
        return;
    }

    // Tangent distance from PI
    double tangentDist = bendRadius * std::tan(bendAngle / 2.0);

    // New tangent points
    double newT1x = pix - tangentDist * d1x;
    double newT1y = piy - tangentDist * d1y;
    double newT1z = piz - tangentDist * d1z;

    double newT2x = pix - tangentDist * d2x;
    double newT2y = piy - tangentDist * d2y;
    double newT2z = piz - tangentDist * d2z;

    // Calculate arc center
    double toCenterX = d1y * bendAxisZ - d1z * bendAxisY;
    double toCenterY = d1z * bendAxisX - d1x * bendAxisZ;
    double toCenterZ = d1x * bendAxisY - d1y * bendAxisX;

    double toCenterLen = std::sqrt(toCenterX*toCenterX + toCenterY*toCenterY + toCenterZ*toCenterZ);
    if (toCenterLen > 1e-10) {
        toCenterX /= toCenterLen;
        toCenterY /= toCenterLen;
        toCenterZ /= toCenterLen;
    }

    double centerX = newT1x + toCenterX * bendRadius;
    double centerY = newT1y + toCenterY * bendRadius;
    double centerZ = newT1z + toCenterZ * bendRadius;

    // Calculate new midpoint (on arc, closest to PI)
    double bisX = pix - centerX;
    double bisY = piy - centerY;
    double bisZ = piz - centerZ;
    double bisLen = std::sqrt(bisX*bisX + bisY*bisY + bisZ*bisZ);

    if (bisLen < 1e-10) {
        qDebug() << "recalculateTangentArc: center is at PI";
        return;
    }

    bisX /= bisLen; bisY /= bisLen; bisZ /= bisLen;

    double newMidX = centerX + bendRadius * bisX;
    double newMidY = centerY + bendRadius * bisY;
    double newMidZ = centerZ + bendRadius * bisZ;

    // Update point positions
    m_points[t1Idx]->setPosition(newT1x, newT1y, newT1z);
    m_points[t2Idx]->setPosition(newT2x, newT2y, newT2z);
    m_points[midIdx]->setPosition(newMidX, newMidY, newMidZ);

    qDebug() << "recalculateTangentArc: updated T1, T2, M positions";

    updateVisualization();
}

void SegmentManager::recalculateArcFromTangentPoint(int movedPointIdx)
{
    // This function recalculates the arc when T1 or T2 (tangent points) are dragged.
    // The arc is recalculated to pass through the new T1/T2 position while maintaining
    // tangency with the line segments.

    if (movedPointIdx < 0 || movedPointIdx >= static_cast<int>(m_points.size())) {
        return;
    }

    // Find if this point is T1 or T2 of an arc (start or end of arc segment)
    int arcSegIdx = -1;
    int arcEndpointPos = -1;  // 0 = T1 (start), 2 = T2 (end)

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Arc || seg.pointIndices.size() < 3) continue;

        if (seg.pointIndices[0] == movedPointIdx) {
            arcSegIdx = i;
            arcEndpointPos = 0;  // This is T1
            break;
        } else if (seg.pointIndices[2] == movedPointIdx) {
            arcSegIdx = i;
            arcEndpointPos = 2;  // This is T2
            break;
        }
    }

    if (arcSegIdx < 0) {
        // Not T1 or T2 of any arc
        return;
    }

    const Segment& arcSeg = m_segments[arcSegIdx];
    int t1Idx = arcSeg.pointIndices[0];
    int midIdx = arcSeg.pointIndices[1];
    int t2Idx = arcSeg.pointIndices[2];

    // Find Line1 connected to T1 (P0 -> T1)
    int p0Idx = -1;
    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Line || seg.pointIndices.size() < 2) continue;

        if (seg.pointIndices[0] == t1Idx) {
            p0Idx = seg.pointIndices[1];
            break;
        } else if (seg.pointIndices[1] == t1Idx) {
            p0Idx = seg.pointIndices[0];
            break;
        }
    }

    // Find Line2 connected to T2 (T2 -> P3)
    int p3Idx = -1;
    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const Segment& seg = m_segments[i];
        if (seg.type != SegmentType::Line || seg.pointIndices.size() < 2) continue;

        if (seg.pointIndices[0] == t2Idx) {
            p3Idx = seg.pointIndices[1];
            break;
        } else if (seg.pointIndices[1] == t2Idx) {
            p3Idx = seg.pointIndices[0];
            break;
        }
    }

    if (p0Idx < 0 || p3Idx < 0) {
        qDebug() << "recalculateArcFromTangentPoint: incomplete bend structure";
        return;
    }

    qDebug() << "recalculateArcFromTangentPoint: P0=" << p0Idx << "T1=" << t1Idx
             << "M=" << midIdx << "T2=" << t2Idx << "P3=" << p3Idx
             << "moved=" << movedPointIdx;

    // Get current positions
    double p0x, p0y, p0z, t1x, t1y, t1z, t2x, t2y, t2z, p3x, p3y, p3z;
    m_points[p0Idx]->getPosition(p0x, p0y, p0z);
    m_points[t1Idx]->getPosition(t1x, t1y, t1z);
    m_points[t2Idx]->getPosition(t2x, t2y, t2z);
    m_points[p3Idx]->getPosition(p3x, p3y, p3z);

    // Calculate line directions from outer points toward tangent points
    // d1: P0 -> T1 direction
    double d1x = t1x - p0x, d1y = t1y - p0y, d1z = t1z - p0z;
    double len1 = std::sqrt(d1x*d1x + d1y*d1y + d1z*d1z);

    // d2: P3 -> T2 direction
    double d2x = t2x - p3x, d2y = t2y - p3y, d2z = t2z - p3z;
    double len2 = std::sqrt(d2x*d2x + d2y*d2y + d2z*d2z);

    if (len1 < 1e-10 || len2 < 1e-10) {
        qDebug() << "recalculateArcFromTangentPoint: degenerate lines";
        return;
    }

    d1x /= len1; d1y /= len1; d1z /= len1;
    d2x /= len2; d2y /= len2; d2z /= len2;

    // Calculate BendAxis = d1 x d2
    double bendAxisX = d1y * d2z - d1z * d2y;
    double bendAxisY = d1z * d2x - d1x * d2z;
    double bendAxisZ = d1x * d2y - d1y * d2x;
    double bendAxisLen = std::sqrt(bendAxisX*bendAxisX + bendAxisY*bendAxisY + bendAxisZ*bendAxisZ);

    if (bendAxisLen < 1e-10) {
        qDebug() << "recalculateArcFromTangentPoint: lines are collinear";
        return;
    }

    bendAxisX /= bendAxisLen;
    bendAxisY /= bendAxisLen;
    bendAxisZ /= bendAxisLen;

    // Find PI (intersection point) of the two lines
    // Line 1: P0 + t * d1
    // Line 2: P3 + s * d2
    double w0x = p0x - p3x, w0y = p0y - p3y, w0z = p0z - p3z;

    double a = d1x*d1x + d1y*d1y + d1z*d1z;  // = 1
    double b = d1x*d2x + d1y*d2y + d1z*d2z;
    double c = d2x*d2x + d2y*d2y + d2z*d2z;  // = 1
    double d = d1x*w0x + d1y*w0y + d1z*w0z;
    double e = d2x*w0x + d2y*w0y + d2z*w0z;

    double denom = a*c - b*b;
    if (std::abs(denom) < 1e-10) {
        qDebug() << "recalculateArcFromTangentPoint: lines are parallel";
        return;
    }

    double t_pi = (b*e - c*d) / denom;

    // PI on line 1
    double pix = p0x + t_pi * d1x;
    double piy = p0y + t_pi * d1y;
    double piz = p0z + t_pi * d1z;

    // Calculate bend angle
    double cosAngle = d1x*d2x + d1y*d2y + d1z*d2z;
    if (cosAngle > 1.0) cosAngle = 1.0;
    if (cosAngle < -1.0) cosAngle = -1.0;

    double includedAngle = std::acos(cosAngle);
    double bendAngle = M_PI - includedAngle;

    if (bendAngle < 0.01 || bendAngle > M_PI - 0.01) {
        qDebug() << "recalculateArcFromTangentPoint: lines are nearly collinear";
        return;
    }

    // Calculate tangent distance from PI to the moved tangent point
    double tangentDist;
    if (arcEndpointPos == 0) {
        // T1 was moved - calculate distance from PI to new T1
        tangentDist = std::sqrt((t1x - pix)*(t1x - pix) + (t1y - piy)*(t1y - piy) + (t1z - piz)*(t1z - piz));
    } else {
        // T2 was moved - calculate distance from PI to new T2
        tangentDist = std::sqrt((t2x - pix)*(t2x - pix) + (t2y - piy)*(t2y - piy) + (t2z - piz)*(t2z - piz));
    }

    // Calculate new bend radius from tangent distance
    // tangentDist = bendRadius * tan(bendAngle / 2)
    // bendRadius = tangentDist / tan(bendAngle / 2)
    double halfAngleTan = std::tan(bendAngle / 2.0);
    if (std::abs(halfAngleTan) < 1e-10) {
        qDebug() << "recalculateArcFromTangentPoint: invalid bend angle";
        return;
    }

    double newBendRadius = tangentDist / halfAngleTan;

    qDebug() << "recalculateArcFromTangentPoint: tangentDist=" << tangentDist
             << "newBendRadius=" << newBendRadius;

    // Recalculate both tangent points based on new radius
    double newT1x = pix - tangentDist * d1x;
    double newT1y = piy - tangentDist * d1y;
    double newT1z = piz - tangentDist * d1z;

    double newT2x = pix - tangentDist * d2x;
    double newT2y = piy - tangentDist * d2y;
    double newT2z = piz - tangentDist * d2z;

    // Calculate arc center
    double toCenterX = d1y * bendAxisZ - d1z * bendAxisY;
    double toCenterY = d1z * bendAxisX - d1x * bendAxisZ;
    double toCenterZ = d1x * bendAxisY - d1y * bendAxisX;

    double toCenterLen = std::sqrt(toCenterX*toCenterX + toCenterY*toCenterY + toCenterZ*toCenterZ);
    if (toCenterLen > 1e-10) {
        toCenterX /= toCenterLen;
        toCenterY /= toCenterLen;
        toCenterZ /= toCenterLen;
    }

    double centerX = newT1x + toCenterX * newBendRadius;
    double centerY = newT1y + toCenterY * newBendRadius;
    double centerZ = newT1z + toCenterZ * newBendRadius;

    // Calculate new midpoint (on arc, closest to PI)
    double bisX = pix - centerX;
    double bisY = piy - centerY;
    double bisZ = piz - centerZ;
    double bisLen = std::sqrt(bisX*bisX + bisY*bisY + bisZ*bisZ);

    if (bisLen < 1e-10) {
        qDebug() << "recalculateArcFromTangentPoint: center is at PI";
        return;
    }

    bisX /= bisLen; bisY /= bisLen; bisZ /= bisLen;

    double newMidX = centerX + newBendRadius * bisX;
    double newMidY = centerY + newBendRadius * bisY;
    double newMidZ = centerZ + newBendRadius * bisZ;

    // Update the other tangent point and midpoint
    // The moved tangent point stays at its new position
    if (arcEndpointPos == 0) {
        // T1 was moved, update T2 and M
        m_points[t2Idx]->setPosition(newT2x, newT2y, newT2z);
    } else {
        // T2 was moved, update T1 and M
        m_points[t1Idx]->setPosition(newT1x, newT1y, newT1z);
    }
    m_points[midIdx]->setPosition(newMidX, newMidY, newMidZ);

    // Update arc segment radius
    m_segments[arcSegIdx].radius = newBendRadius;

    qDebug() << "recalculateArcFromTangentPoint: updated positions and radius";

    updateVisualization();
}

void SegmentManager::removeSegment(int segmentIndex)
{
    if (segmentIndex < 0 || segmentIndex >= static_cast<int>(m_segments.size())) return;

    m_segments.erase(m_segments.begin() + segmentIndex);
    updateVisualization();
    emit segmentRemoved(segmentIndex);
}

int SegmentManager::segmentCount() const
{
    return static_cast<int>(m_segments.size());
}

const Segment* SegmentManager::getSegment(int index) const
{
    if (index < 0 || index >= static_cast<int>(m_segments.size())) {
        return nullptr;
    }
    return &m_segments[index];
}

// === Selection ===

void SegmentManager::setSelectedPoint(int index)
{
    // Clear all selections first
    clearSelection();

    m_selectedPointIndex = index;

    if (index >= 0 && index < static_cast<int>(m_points.size())) {
        m_points[index]->setSelected(true);
        m_selectedPoints.push_back(index);
        m_isAutoSelection = true;  // Mark as auto-selection
    }

    emit selectionChanged(index);
    emit multiSelectionChanged(m_selectedPoints);
}

void SegmentManager::togglePointSelection(int index, bool clearAutoSelect)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        qDebug() << "togglePointSelection: invalid index" << index;
        return;
    }

    qDebug() << "togglePointSelection: index=" << index
             << "clearAutoSelect=" << clearAutoSelect
             << "isAutoSelection=" << m_isAutoSelection
             << "current selection size=" << m_selectedPoints.size();

    auto it = std::find(m_selectedPoints.begin(), m_selectedPoints.end(), index);

    if (it != m_selectedPoints.end()) {
        // Already selected - deselect
        qDebug() << "  -> deselecting point" << index;
        m_selectedPoints.erase(it);
        m_points[index]->setSelected(false);
    } else {
        // Not selected - add to selection
        // Only clear if this is an auto-selection (from adding a point) and user clicks different point
        if (clearAutoSelect && m_isAutoSelection && m_selectedPoints.size() == 1 && m_selectedPoints[0] != index) {
            // Clear previous auto-selection
            qDebug() << "  -> clearing auto-selection of point" << m_selectedPoints[0];
            int prevIdx = m_selectedPoints[0];
            if (prevIdx >= 0 && prevIdx < static_cast<int>(m_points.size())) {
                m_points[prevIdx]->setSelected(false);
            }
            m_selectedPoints.clear();
        }

        qDebug() << "  -> selecting point" << index;
        m_selectedPoints.push_back(index);
        m_points[index]->setSelected(true);
    }

    // No longer auto-selection after user manually toggles
    m_isAutoSelection = false;

    // Update primary selection index
    m_selectedPointIndex = m_selectedPoints.empty() ? -1 : m_selectedPoints.back();

    qDebug() << "  -> final selection:" << m_selectedPoints.size() << "points";

    emit selectionChanged(m_selectedPointIndex);
    emit multiSelectionChanged(m_selectedPoints);
}

void SegmentManager::addToSelection(int index)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) return;

    auto it = std::find(m_selectedPoints.begin(), m_selectedPoints.end(), index);
    if (it == m_selectedPoints.end()) {
        m_selectedPoints.push_back(index);
        m_points[index]->setSelected(true);
        m_selectedPointIndex = index;

        emit selectionChanged(m_selectedPointIndex);
        emit multiSelectionChanged(m_selectedPoints);
    }
}

void SegmentManager::clearSelection()
{
    for (int idx : m_selectedPoints) {
        if (idx >= 0 && idx < static_cast<int>(m_points.size())) {
            m_points[idx]->setSelected(false);
        }
    }
    m_selectedPoints.clear();
    m_selectedPointIndex = -1;
    m_isAutoSelection = false;
}

void SegmentManager::setHoveredPoint(int index)
{
    if (m_hoveredPointIndex >= 0 && m_hoveredPointIndex < static_cast<int>(m_points.size())) {
        m_points[m_hoveredPointIndex]->setHovered(false);
    }

    m_hoveredPointIndex = index;

    if (index >= 0 && index < static_cast<int>(m_points.size())) {
        m_points[index]->setHovered(true);
    }
}

int SegmentManager::findPointAt(double displayX, double displayY, double tolerance)
{
    if (!m_renderer) return -1;

    // PRIMARY METHOD: Screen-space distance check
    // This works even when points are occluded by mesh (inside tube)
    // We prioritize this because users often need to select points that are
    // behind the STL mesh layer after creating segments.

    vtkSmartPointer<vtkCoordinate> coord = vtkSmartPointer<vtkCoordinate>::New();
    coord->SetCoordinateSystemToWorld();

    double minDist = tolerance;
    int closestIdx = -1;

    for (int i = 0; i < static_cast<int>(m_points.size()); ++i) {
        double x, y, z;
        m_points[i]->getPosition(x, y, z);

        coord->SetValue(x, y, z);
        int* displayPos = coord->GetComputedDisplayValue(m_renderer);

        double dx = displayPos[0] - displayX;
        double dy = displayPos[1] - displayY;
        double dist = std::sqrt(dx * dx + dy * dy);

        if (dist < minDist) {
            minDist = dist;
            closestIdx = i;
        }
    }

    // If found by screen distance, return immediately
    if (closestIdx >= 0) {
        return closestIdx;
    }

    // FALLBACK: Use vtkPropPicker for direct actor picking
    // Only used if screen distance check didn't find anything
    vtkSmartPointer<vtkPropPicker> propPicker = vtkSmartPointer<vtkPropPicker>::New();
    propPicker->Pick(displayX, displayY, 0, m_renderer);

    vtkActor* pickedActor = propPicker->GetActor();
    if (pickedActor) {
        for (int i = 0; i < static_cast<int>(m_points.size()); ++i) {
            if (m_points[i]->actor() == pickedActor) {
                return i;
            }
        }
    }

    return -1;
}

// === Visualization Settings ===

void SegmentManager::setTubeRadius(double radius)
{
    m_tubeRadius = radius;
    if (m_tubeFilter) {
        m_tubeFilter->SetRadius(radius);
        m_tubeFilter->Modified();
    }
}

void SegmentManager::setPointRadius(double radius)
{
    m_pointRadius = radius;
    for (auto& point : m_points) {
        point->setRadius(radius);
    }
}

void SegmentManager::setVisible(bool visible)
{
    m_visible = visible;
    for (auto& point : m_points) {
        point->setVisible(visible && m_pointsVisible);
    }
    if (m_centerlineActor) m_centerlineActor->SetVisibility(visible && m_centerlineVisible);
    if (m_tubeActor) m_tubeActor->SetVisibility(visible && m_tubePreviewVisible);
}

void SegmentManager::setPointsVisible(bool visible)
{
    m_pointsVisible = visible;
    for (auto& point : m_points) {
        point->setVisible(m_visible && visible);
    }
}

void SegmentManager::setSegmentsVisible(bool visible)
{
    // Toggle centerline and tube visibility together
    setCenterlineVisible(visible);
    setTubePreviewVisible(visible);
}

void SegmentManager::setCenterlineVisible(bool visible)
{
    m_centerlineVisible = visible;
    if (m_centerlineActor) m_centerlineActor->SetVisibility(m_visible && visible);
}

void SegmentManager::setTubePreviewVisible(bool visible)
{
    m_tubePreviewVisible = visible;
    if (m_tubeActor) m_tubeActor->SetVisibility(m_visible && visible);
}

void SegmentManager::setTubeOpacity(double opacity)
{
    m_tubeOpacity = opacity;
    if (m_tubeActor) {
        m_tubeActor->GetProperty()->SetOpacity(opacity);
    }
}

// === Colors ===

void SegmentManager::setPointColor(double r, double g, double b)
{
    m_pointColor[0] = r; m_pointColor[1] = g; m_pointColor[2] = b;
    for (auto& point : m_points) {
        point->setColor(r, g, b);
    }
}

void SegmentManager::setSelectedPointColor(double r, double g, double b)
{
    m_selectedPointColor[0] = r; m_selectedPointColor[1] = g; m_selectedPointColor[2] = b;
    for (auto& point : m_points) {
        point->setSelectedColor(r, g, b);
    }
}

void SegmentManager::setHoverPointColor(double r, double g, double b)
{
    m_hoverPointColor[0] = r; m_hoverPointColor[1] = g; m_hoverPointColor[2] = b;
    for (auto& point : m_points) {
        point->setHoverColor(r, g, b);
    }
}

void SegmentManager::setCenterlineColor(double r, double g, double b)
{
    m_centerlineColor[0] = r; m_centerlineColor[1] = g; m_centerlineColor[2] = b;
    if (m_centerlineActor) {
        m_centerlineActor->GetProperty()->SetColor(r, g, b);
    }
}

void SegmentManager::setTubeColor(double r, double g, double b)
{
    m_tubeColor[0] = r; m_tubeColor[1] = g; m_tubeColor[2] = b;
    if (m_tubeActor) {
        m_tubeActor->GetProperty()->SetColor(r, g, b);
    }
}

// === Arc Calculation ===

bool SegmentManager::calculateArcParameters(const std::array<double, 3>& p1,
                                            const std::array<double, 3>& p2,
                                            const std::array<double, 3>& p3,
                                            Segment& segment)
{
    // Calculate arc through 3 points in 3D
    // First, find the plane containing the 3 points

    // Vectors from p1 to p2 and p1 to p3
    double v1[3] = {p2[0] - p1[0], p2[1] - p1[1], p2[2] - p1[2]};
    double v2[3] = {p3[0] - p1[0], p3[1] - p1[1], p3[2] - p1[2]};

    // Normal to the plane (cross product)
    double n[3] = {
        v1[1] * v2[2] - v1[2] * v2[1],
        v1[2] * v2[0] - v1[0] * v2[2],
        v1[0] * v2[1] - v1[1] * v2[0]
    };

    double nLen = std::sqrt(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]);
    if (nLen < 1e-10) {
        // Points are collinear, can't form arc
        return false;
    }

    // Normalize
    n[0] /= nLen; n[1] /= nLen; n[2] /= nLen;
    segment.normal = {n[0], n[1], n[2]};

    // Create local 2D coordinate system on the plane
    // u = normalized v1
    double uLen = std::sqrt(v1[0]*v1[0] + v1[1]*v1[1] + v1[2]*v1[2]);
    double u[3] = {v1[0]/uLen, v1[1]/uLen, v1[2]/uLen};

    // v = n x u
    double v[3] = {
        n[1] * u[2] - n[2] * u[1],
        n[2] * u[0] - n[0] * u[2],
        n[0] * u[1] - n[1] * u[0]
    };

    // Project points onto 2D plane
    auto project2D = [&](const std::array<double, 3>& p) -> std::pair<double, double> {
        double dx = p[0] - p1[0];
        double dy = p[1] - p1[1];
        double dz = p[2] - p1[2];
        return {dx*u[0] + dy*u[1] + dz*u[2], dx*v[0] + dy*v[1] + dz*v[2]};
    };

    auto [x1_2d, y1_2d] = project2D(p1);  // Will be (0, 0)
    auto [x2_2d, y2_2d] = project2D(p2);
    auto [x3_2d, y3_2d] = project2D(p3);

    // Find circle center in 2D using perpendicular bisectors
    // Midpoint of p1-p2
    double m12x = (x1_2d + x2_2d) / 2.0;
    double m12y = (y1_2d + y2_2d) / 2.0;

    // Midpoint of p2-p3
    double m23x = (x2_2d + x3_2d) / 2.0;
    double m23y = (y2_2d + y3_2d) / 2.0;

    // Direction of p1-p2
    double d12x = x2_2d - x1_2d;
    double d12y = y2_2d - y1_2d;

    // Direction of p2-p3
    double d23x = x3_2d - x2_2d;
    double d23y = y3_2d - y2_2d;

    // Perpendicular directions
    double perp12x = -d12y;
    double perp12y = d12x;
    double perp23x = -d23y;
    double perp23y = d23x;

    // Find intersection of perpendicular bisectors
    // Line 1: (m12x, m12y) + t * (perp12x, perp12y)
    // Line 2: (m23x, m23y) + s * (perp23x, perp23y)
    // Solve: m12 + t*perp12 = m23 + s*perp23

    double det = perp12x * perp23y - perp12y * perp23x;
    if (std::abs(det) < 1e-10) {
        return false;  // Parallel lines (shouldn't happen if points aren't collinear)
    }

    double t = ((m23x - m12x) * perp23y - (m23y - m12y) * perp23x) / det;

    // Circle center in 2D
    double cx_2d = m12x + t * perp12x;
    double cy_2d = m12y + t * perp12y;

    // Radius
    double radius = std::sqrt((cx_2d - x1_2d)*(cx_2d - x1_2d) + (cy_2d - y1_2d)*(cy_2d - y1_2d));
    segment.radius = radius;

    // Convert center back to 3D
    segment.centerX = p1[0] + cx_2d * u[0] + cy_2d * v[0];
    segment.centerY = p1[1] + cx_2d * u[1] + cy_2d * v[1];
    segment.centerZ = p1[2] + cx_2d * u[2] + cy_2d * v[2];

    // Calculate angles
    segment.startAngle = std::atan2(y1_2d - cy_2d, x1_2d - cx_2d);
    segment.endAngle = std::atan2(y3_2d - cy_2d, x3_2d - cx_2d);

    return true;
}

std::vector<std::array<double, 3>> SegmentManager::generateArcPoints(const Segment& arc, int numPoints) const
{
    std::vector<std::array<double, 3>> points;

    if (!arc.isValid || arc.type != SegmentType::Arc || arc.pointIndices.size() < 3) {
        return points;
    }

    // Get the three defining points (CURRENT positions, not cached)
    double p1x, p1y, p1z, p2x, p2y, p2z, p3x, p3y, p3z;
    m_points[arc.pointIndices[0]]->getPosition(p1x, p1y, p1z);
    m_points[arc.pointIndices[1]]->getPosition(p2x, p2y, p2z);
    m_points[arc.pointIndices[2]]->getPosition(p3x, p3y, p3z);

    // Recalculate arc parameters from current point positions
    // This ensures arc updates when any of its 3 points are moved

    // Vectors from p1 to p2 and p1 to p3
    double v1[3] = {p2x - p1x, p2y - p1y, p2z - p1z};
    double v2[3] = {p3x - p1x, p3y - p1y, p3z - p1z};

    // Normal to the plane (cross product)
    double n[3] = {
        v1[1] * v2[2] - v1[2] * v2[1],
        v1[2] * v2[0] - v1[0] * v2[2],
        v1[0] * v2[1] - v1[1] * v2[0]
    };

    double nLen = std::sqrt(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]);
    if (nLen < 1e-10) {
        // Points are collinear - can't form arc, return empty
        return points;
    }
    n[0] /= nLen; n[1] /= nLen; n[2] /= nLen;

    // Create local 2D coordinate system on the plane
    double uLen = std::sqrt(v1[0]*v1[0] + v1[1]*v1[1] + v1[2]*v1[2]);
    if (uLen < 1e-10) return points;
    double u[3] = {v1[0]/uLen, v1[1]/uLen, v1[2]/uLen};

    double v[3] = {
        n[1] * u[2] - n[2] * u[1],
        n[2] * u[0] - n[0] * u[2],
        n[0] * u[1] - n[1] * u[0]
    };

    // Project points onto 2D plane (p1 is origin)
    auto project2D = [&](double px, double py, double pz) -> std::pair<double, double> {
        double dx = px - p1x;
        double dy = py - p1y;
        double dz = pz - p1z;
        return {dx*u[0] + dy*u[1] + dz*u[2], dx*v[0] + dy*v[1] + dz*v[2]};
    };

    auto [x1_2d, y1_2d] = project2D(p1x, p1y, p1z);  // Will be (0, 0)
    auto [x2_2d, y2_2d] = project2D(p2x, p2y, p2z);
    auto [x3_2d, y3_2d] = project2D(p3x, p3y, p3z);

    // Find circle center in 2D using perpendicular bisectors
    double m12x = (x1_2d + x2_2d) / 2.0;
    double m12y = (y1_2d + y2_2d) / 2.0;
    double m23x = (x2_2d + x3_2d) / 2.0;
    double m23y = (y2_2d + y3_2d) / 2.0;

    double d12x = x2_2d - x1_2d;
    double d12y = y2_2d - y1_2d;
    double d23x = x3_2d - x2_2d;
    double d23y = y3_2d - y2_2d;

    double perp12x = -d12y;
    double perp12y = d12x;
    double perp23x = -d23y;
    double perp23y = d23x;

    double det = perp12x * perp23y - perp12y * perp23x;
    if (std::abs(det) < 1e-10) {
        return points;  // Parallel lines
    }

    double t = ((m23x - m12x) * perp23y - (m23y - m12y) * perp23x) / det;

    // Circle center in 2D
    double cx_2d = m12x + t * perp12x;
    double cy_2d = m12y + t * perp12y;

    // Radius (recalculated from current points)
    double radius = std::sqrt((cx_2d - x1_2d)*(cx_2d - x1_2d) + (cy_2d - y1_2d)*(cy_2d - y1_2d));

    // Calculate angles
    double angle1 = std::atan2(y1_2d - cy_2d, x1_2d - cx_2d);
    double angle2 = std::atan2(y2_2d - cy_2d, x2_2d - cx_2d);
    double angle3 = std::atan2(y3_2d - cy_2d, x3_2d - cx_2d);

    // Determine sweep direction (through mid point)
    auto normalizeAngle = [](double a) {
        while (a < 0) a += 2 * M_PI;
        while (a >= 2 * M_PI) a -= 2 * M_PI;
        return a;
    };

    double a1 = normalizeAngle(angle1);
    double a2 = normalizeAngle(angle2);
    double a3 = normalizeAngle(angle3);

    // Check if going CCW from a1 through a2 to a3
    bool ccw;
    if (a1 <= a3) {
        ccw = (a1 <= a2 && a2 <= a3);
    } else {
        ccw = (a2 >= a1 || a2 <= a3);
    }

    // Generate points
    double startA = angle1;
    double endA = angle3;

    if (ccw) {
        if (endA < startA) endA += 2 * M_PI;
    } else {
        if (endA > startA) endA -= 2 * M_PI;
    }

    for (int i = 0; i < numPoints; ++i) {
        double tParam = static_cast<double>(i) / (numPoints - 1);
        double angle = startA + tParam * (endA - startA);

        double x_local = cx_2d + radius * std::cos(angle);
        double y_local = cy_2d + radius * std::sin(angle);

        // Convert back to 3D
        double px = p1x + x_local * u[0] + y_local * v[0];
        double py = p1y + x_local * u[1] + y_local * v[1];
        double pz = p1z + x_local * u[2] + y_local * v[2];

        points.push_back({px, py, pz});
    }

    return points;
}

// === Centerline Generation ===

std::vector<std::array<double, 3>> SegmentManager::generateCenterlinePoints(double resolution) const
{
    std::vector<std::array<double, 3>> allPoints;

    for (const auto& seg : m_segments) {
        if (!seg.isValid) continue;

        if (seg.type == SegmentType::Line) {
            // Just add start and end points
            if (seg.pointIndices.size() >= 2) {
                double x, y, z;
                m_points[seg.pointIndices[0]]->getPosition(x, y, z);
                allPoints.push_back({x, y, z});

                m_points[seg.pointIndices[1]]->getPosition(x, y, z);
                allPoints.push_back({x, y, z});
            }
        } else if (seg.type == SegmentType::Arc) {
            // Generate arc points
            double arcLen = seg.radius * std::abs(seg.endAngle - seg.startAngle);
            int numPoints = std::max(10, static_cast<int>(arcLen * resolution));

            auto arcPoints = generateArcPoints(seg, numPoints);
            for (const auto& p : arcPoints) {
                allPoints.push_back(p);
            }
        }
    }

    return allPoints;
}

// === Visualization Update ===

void SegmentManager::updateVisualization()
{
    updateCenterlineActor();
    updateTubeActor();
}

void SegmentManager::updateCenterlineActor()
{
    if (m_segments.empty()) {
        m_centerlinePolyData->Initialize();
        m_centerlineActor->SetVisibility(false);
        return;
    }

    // Build polydata with SEPARATE polylines for each segment
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> cells = vtkSmartPointer<vtkCellArray>::New();

    vtkIdType pointOffset = 0;

    for (const auto& seg : m_segments) {
        if (!seg.isValid) continue;

        std::vector<std::array<double, 3>> segPoints;

        if (seg.type == SegmentType::Line) {
            if (seg.pointIndices.size() >= 2) {
                double x, y, z;
                m_points[seg.pointIndices[0]]->getPosition(x, y, z);
                segPoints.push_back({x, y, z});

                m_points[seg.pointIndices[1]]->getPosition(x, y, z);
                segPoints.push_back({x, y, z});
            }
        } else if (seg.type == SegmentType::Arc) {
            double arcLen = seg.radius * std::abs(seg.endAngle - seg.startAngle);
            int numPoints = std::max(10, static_cast<int>(arcLen * 0.05));
            segPoints = generateArcPoints(seg, numPoints);
        }

        if (segPoints.size() >= 2) {
            // Add points
            for (const auto& p : segPoints) {
                points->InsertNextPoint(p[0], p[1], p[2]);
            }

            // Create polyline for this segment
            vtkSmartPointer<vtkPolyLine> polyLine = vtkSmartPointer<vtkPolyLine>::New();
            polyLine->GetPointIds()->SetNumberOfIds(segPoints.size());
            for (size_t i = 0; i < segPoints.size(); ++i) {
                polyLine->GetPointIds()->SetId(i, pointOffset + i);
            }
            cells->InsertNextCell(polyLine);

            pointOffset += segPoints.size();
        }
    }

    if (points->GetNumberOfPoints() < 2) {
        m_centerlinePolyData->Initialize();
        m_centerlineActor->SetVisibility(false);
        return;
    }

    m_centerlinePolyData->SetPoints(points);
    m_centerlinePolyData->SetLines(cells);
    m_centerlinePolyData->Modified();

    m_centerlineActor->SetVisibility(m_visible && m_centerlineVisible);
}

void SegmentManager::updateTubeActor()
{
    // TubeFilter will automatically create separate tubes for each polyline in the input
    // Since updateCenterlineActor now creates separate polylines for each segment,
    // the tube preview will also show separate tubes

    if (m_segments.empty()) {
        m_tubeActor->SetVisibility(false);
        return;
    }

    // Check if we have any valid segments
    bool hasValidSegments = false;
    for (const auto& seg : m_segments) {
        if (seg.isValid) {
            hasValidSegments = true;
            break;
        }
    }

    if (!hasValidSegments) {
        m_tubeActor->SetVisibility(false);
        return;
    }

    m_tubeFilter->Modified();
    m_tubeFilter->Update();

    m_tubeActor->SetVisibility(m_visible && m_tubePreviewVisible);
}

// === Export for OCCT TubeBuilder ===

std::vector<CenterlineSegment> SegmentManager::getSegmentsForExport() const
{
    std::vector<CenterlineSegment> result;

    // First, collect all valid segments with their start/end point indices
    struct SegmentInfo {
        int segIdx;
        int startPointIdx;
        int endPointIdx;
    };
    std::vector<SegmentInfo> segInfos;

    for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) {
        const auto& seg = m_segments[i];
        if (!seg.isValid) continue;

        SegmentInfo info;
        info.segIdx = i;

        if (seg.type == SegmentType::Line) {
            if (seg.pointIndices.size() < 2) continue;
            info.startPointIdx = seg.pointIndices[0];
            info.endPointIdx = seg.pointIndices[1];
        }
        else if (seg.type == SegmentType::Arc) {
            if (seg.pointIndices.size() < 3) continue;
            // Arc: start = first point, end = third point (mid point is pointIndices[1])
            info.startPointIdx = seg.pointIndices[0];
            info.endPointIdx = seg.pointIndices[2];
        }
        else {
            continue;
        }

        segInfos.push_back(info);
    }

    if (segInfos.empty()) return result;

    // Sort segments in connection order using topological ordering
    // Find the segment that starts the chain - its start point should NOT be connected
    // to any other segment (neither as start nor end of other segments)
    std::vector<bool> used(segInfos.size(), false);
    std::vector<int> sortedOrder;

    // Build adjacency info: for each point, track which segments use it
    std::map<int, std::vector<int>> pointToSegments;
    for (size_t i = 0; i < segInfos.size(); ++i) {
        pointToSegments[segInfos[i].startPointIdx].push_back(static_cast<int>(i));
        pointToSegments[segInfos[i].endPointIdx].push_back(static_cast<int>(i));
    }

    // Find starting segment: a segment where one of its endpoints is used by only that segment
    // This endpoint is the true "free end" of the chain
    int startIdx = -1;
    bool startNeedsFlip = false;

    for (size_t i = 0; i < segInfos.size(); ++i) {
        int startPt = segInfos[i].startPointIdx;
        int endPt = segInfos[i].endPointIdx;

        // Check if startPt is a free endpoint (only used by this segment)
        if (pointToSegments[startPt].size() == 1) {
            startIdx = static_cast<int>(i);
            startNeedsFlip = false;  // startPt is free, so segment is correctly oriented
            break;
        }

        // Check if endPt is a free endpoint (only used by this segment)
        // In this case, the segment needs to be flipped
        if (pointToSegments[endPt].size() == 1) {
            startIdx = static_cast<int>(i);
            startNeedsFlip = true;  // endPt is free, so we need to flip to make it start
            break;
        }
    }

    // If no clear start found, just use first segment
    if (startIdx < 0) startIdx = 0;

    // Flip the starting segment if needed
    if (startNeedsFlip) {
        std::swap(segInfos[startIdx].startPointIdx, segInfos[startIdx].endPointIdx);
        qDebug() << "getSegmentsForExport: flipped starting segment" << startIdx;
    }

    // Build ordered chain
    sortedOrder.push_back(startIdx);
    used[startIdx] = true;

    while (sortedOrder.size() < segInfos.size()) {
        int lastIdx = sortedOrder.back();
        int lastEndPt = segInfos[lastIdx].endPointIdx;

        bool found = false;
        for (size_t i = 0; i < segInfos.size(); ++i) {
            if (used[i]) continue;

            // Check if this segment connects to the last one
            if (segInfos[i].startPointIdx == lastEndPt) {
                sortedOrder.push_back(static_cast<int>(i));
                used[i] = true;
                found = true;
                break;
            }
            // Also check reversed connection (segment might need to be flipped)
            if (segInfos[i].endPointIdx == lastEndPt) {
                // This segment is reversed - swap start/end
                std::swap(segInfos[i].startPointIdx, segInfos[i].endPointIdx);
                sortedOrder.push_back(static_cast<int>(i));
                used[i] = true;
                found = true;
                break;
            }
        }

        if (!found) {
            // No more connected segments - add remaining in original order
            for (size_t i = 0; i < segInfos.size(); ++i) {
                if (!used[i]) {
                    sortedOrder.push_back(static_cast<int>(i));
                    used[i] = true;
                }
            }
            break;
        }
    }

    qDebug() << "getSegmentsForExport: sorted order:";
    for (int idx : sortedOrder) {
        const auto& seg = m_segments[segInfos[idx].segIdx];
        qDebug() << "  Segment" << segInfos[idx].segIdx
                 << (seg.type == SegmentType::Line ? "Line" : "Arc")
                 << "start=" << segInfos[idx].startPointIdx
                 << "end=" << segInfos[idx].endPointIdx;
    }

    // Now export segments in sorted order
    for (int sortedIdx : sortedOrder) {
        const auto& info = segInfos[sortedIdx];
        const auto& seg = m_segments[info.segIdx];

        CenterlineSegment exportSeg;

        if (seg.type == SegmentType::Line) {
            exportSeg.type = CenterlineSegmentType::Line;

            double x1, y1, z1, x2, y2, z2;
            m_points[info.startPointIdx]->getPosition(x1, y1, z1);
            m_points[info.endPointIdx]->getPosition(x2, y2, z2);

            exportSeg.p1 = gp_Pnt(x1, y1, z1);
            exportSeg.p2 = gp_Pnt(x2, y2, z2);

            result.push_back(exportSeg);
        }
        else if (seg.type == SegmentType::Arc) {
            exportSeg.type = CenterlineSegmentType::Arc;

            // Arc has 3 points: start, mid, end
            // If segment was flipped, we need to reverse the arc direction
            bool flipped = (info.startPointIdx == seg.pointIndices[2]);

            double x1, y1, z1, x2, y2, z2, x3, y3, z3;
            if (!flipped) {
                m_points[seg.pointIndices[0]]->getPosition(x1, y1, z1);
                m_points[seg.pointIndices[1]]->getPosition(x2, y2, z2);
                m_points[seg.pointIndices[2]]->getPosition(x3, y3, z3);
            } else {
                // Reverse order: end -> mid -> start
                m_points[seg.pointIndices[2]]->getPosition(x1, y1, z1);
                m_points[seg.pointIndices[1]]->getPosition(x2, y2, z2);
                m_points[seg.pointIndices[0]]->getPosition(x3, y3, z3);
            }

            exportSeg.p1 = gp_Pnt(x1, y1, z1);
            exportSeg.p2 = gp_Pnt(x2, y2, z2);
            exportSeg.p3 = gp_Pnt(x3, y3, z3);

            // Additional arc info from segment
            exportSeg.center = gp_Pnt(seg.centerX, seg.centerY, seg.centerZ);
            exportSeg.radius = seg.radius;
            if (!flipped) {
                exportSeg.normal = gp_Dir(seg.normal[0], seg.normal[1], seg.normal[2]);
            } else {
                // Reverse normal for flipped arc
                exportSeg.normal = gp_Dir(-seg.normal[0], -seg.normal[1], -seg.normal[2]);
            }

            result.push_back(exportSeg);
        }
    }

    return result;
}

// === Multi-Bend Management ===

void SegmentManager::buildBendList()
{
    m_bends.clear();

    // Scan all arc segments and build BendInfo for each
    for (int arcIdx = 0; arcIdx < static_cast<int>(m_segments.size()); ++arcIdx) {
        const Segment& arc = m_segments[arcIdx];
        if (arc.type != SegmentType::Arc || !arc.isValid) continue;
        if (arc.pointIndices.size() < 3) continue;

        BendInfo bend;
        bend.arcIdx = arcIdx;
        bend.t1Idx = arc.pointIndices[0];   // Arc start (tangent point 1)
        bend.midIdx = arc.pointIndices[1];  // Arc midpoint
        bend.t2Idx = arc.pointIndices[2];   // Arc end (tangent point 2)
        bend.bendRadius = arc.radius;

        // Find Line_in: line segment that has T1 as one of its endpoints
        bend.lineInIdx = -1;
        bend.p0Idx = -1;
        for (int lineIdx = 0; lineIdx < static_cast<int>(m_segments.size()); ++lineIdx) {
            const Segment& line = m_segments[lineIdx];
            if (line.type != SegmentType::Line || !line.isValid) continue;
            if (line.pointIndices.size() < 2) continue;

            if (line.pointIndices[0] == bend.t1Idx) {
                bend.lineInIdx = lineIdx;
                bend.p0Idx = line.pointIndices[1];
                break;
            } else if (line.pointIndices[1] == bend.t1Idx) {
                bend.lineInIdx = lineIdx;
                bend.p0Idx = line.pointIndices[0];
                break;
            }
        }

        // Find Line_out: line segment that has T2 as one of its endpoints
        bend.lineOutIdx = -1;
        bend.p3Idx = -1;
        for (int lineIdx = 0; lineIdx < static_cast<int>(m_segments.size()); ++lineIdx) {
            const Segment& line = m_segments[lineIdx];
            if (line.type != SegmentType::Line || !line.isValid) continue;
            if (line.pointIndices.size() < 2) continue;

            if (line.pointIndices[0] == bend.t2Idx) {
                bend.lineOutIdx = lineIdx;
                bend.p3Idx = line.pointIndices[1];
                break;
            } else if (line.pointIndices[1] == bend.t2Idx) {
                bend.lineOutIdx = lineIdx;
                bend.p3Idx = line.pointIndices[0];
                break;
            }
        }

        // Calculate bend plane normal from direction vectors
        if (bend.p0Idx >= 0 && bend.p3Idx >= 0) {
            double p0[3], t1[3], t2[3], p3[3];
            m_points[bend.p0Idx]->getPosition(p0[0], p0[1], p0[2]);
            m_points[bend.t1Idx]->getPosition(t1[0], t1[1], t1[2]);
            m_points[bend.t2Idx]->getPosition(t2[0], t2[1], t2[2]);
            m_points[bend.p3Idx]->getPosition(p3[0], p3[1], p3[2]);

            // Direction vectors (pointing toward the bend)
            double d1[3] = {t1[0] - p0[0], t1[1] - p0[1], t1[2] - p0[2]};
            double d2[3] = {t2[0] - p3[0], t2[1] - p3[1], t2[2] - p3[2]};

            // Normalize
            double len1 = std::sqrt(d1[0]*d1[0] + d1[1]*d1[1] + d1[2]*d1[2]);
            double len2 = std::sqrt(d2[0]*d2[0] + d2[1]*d2[1] + d2[2]*d2[2]);
            if (len1 > 1e-10 && len2 > 1e-10) {
                d1[0] /= len1; d1[1] /= len1; d1[2] /= len1;
                d2[0] /= len2; d2[1] /= len2; d2[2] /= len2;

                // BendAxis = d1 x d2
                bend.planeNormal[0] = d1[1]*d2[2] - d1[2]*d2[1];
                bend.planeNormal[1] = d1[2]*d2[0] - d1[0]*d2[2];
                bend.planeNormal[2] = d1[0]*d2[1] - d1[1]*d2[0];

                double normalLen = std::sqrt(bend.planeNormal[0]*bend.planeNormal[0] +
                                            bend.planeNormal[1]*bend.planeNormal[1] +
                                            bend.planeNormal[2]*bend.planeNormal[2]);
                if (normalLen > 1e-10) {
                    bend.planeNormal[0] /= normalLen;
                    bend.planeNormal[1] /= normalLen;
                    bend.planeNormal[2] /= normalLen;
                }

                // Calculate bend angle
                double cosAngle = d1[0]*d2[0] + d1[1]*d2[1] + d1[2]*d2[2];
                if (cosAngle > 1.0) cosAngle = 1.0;
                if (cosAngle < -1.0) cosAngle = -1.0;
                double includedAngle = std::acos(cosAngle);
                bend.bendAngle = (M_PI - includedAngle) * 180.0 / M_PI;

                bend.planeOrigin = {t1[0], t1[1], t1[2]};
                bend.isValid = true;
            }
        }

        m_bends.push_back(bend);
    }

    // Mark first bend
    if (!m_bends.empty()) {
        m_bends[0].isFirstBend = true;
    }

    // Calculate rotation angles between consecutive bends
    for (int i = 1; i < static_cast<int>(m_bends.size()); ++i) {
        updateRotationAngle(i);
    }

    qDebug() << "buildBendList: found" << m_bends.size() << "bends";
    for (int i = 0; i < static_cast<int>(m_bends.size()); ++i) {
        const BendInfo& b = m_bends[i];
        qDebug() << "  Bend" << i << ": P0=" << b.p0Idx << "T1=" << b.t1Idx
                 << "M=" << b.midIdx << "T2=" << b.t2Idx << "P3=" << b.p3Idx
                 << "radius=" << b.bendRadius << "angle=" << b.bendAngle
                 << "rotation=" << b.rotationAngle;
    }
}

PointType SegmentManager::classifyPoint(int pointIdx) const
{
    if (pointIdx < 0 || pointIdx >= static_cast<int>(m_points.size())) {
        return PointType::Unknown;
    }

    int bendCount = 0;
    bool isTangentPoint = false;
    bool isMidpoint = false;
    bool isOuterEndpoint = false;

    for (const auto& bend : m_bends) {
        if (!bend.isValid) continue;

        if (pointIdx == bend.midIdx) {
            isMidpoint = true;
            bendCount++;
        } else if (pointIdx == bend.t1Idx || pointIdx == bend.t2Idx) {
            isTangentPoint = true;
            bendCount++;
        } else if (pointIdx == bend.p0Idx || pointIdx == bend.p3Idx) {
            isOuterEndpoint = true;
            bendCount++;
        }
    }

    if (isMidpoint) {
        return PointType::Midpoint;
    }

    if (isTangentPoint) {
        if (bendCount >= 2) {
            return PointType::SharedTangentPoint;
        }
        return PointType::TangentPoint;
    }

    if (isOuterEndpoint) {
        return PointType::OuterEndpoint;
    }

    return PointType::Unknown;
}

int SegmentManager::findBendContainingPoint(int pointIdx) const
{
    for (int i = 0; i < static_cast<int>(m_bends.size()); ++i) {
        const BendInfo& bend = m_bends[i];
        if (!bend.isValid) continue;

        if (pointIdx == bend.p0Idx || pointIdx == bend.t1Idx ||
            pointIdx == bend.midIdx || pointIdx == bend.t2Idx ||
            pointIdx == bend.p3Idx) {
            return i;
        }
    }
    return -1;
}

std::vector<int> SegmentManager::findAffectedBends(int pointIdx) const
{
    std::vector<int> affected;

    for (int i = 0; i < static_cast<int>(m_bends.size()); ++i) {
        const BendInfo& bend = m_bends[i];
        if (!bend.isValid) continue;

        if (pointIdx == bend.p0Idx || pointIdx == bend.t1Idx ||
            pointIdx == bend.midIdx || pointIdx == bend.t2Idx ||
            pointIdx == bend.p3Idx) {
            affected.push_back(i);
        }
    }

    return affected;
}

const BendInfo* SegmentManager::getBend(int index) const
{
    if (index < 0 || index >= static_cast<int>(m_bends.size())) {
        return nullptr;
    }
    return &m_bends[index];
}

void SegmentManager::recalculateBendWithFixedRadius(int bendIdx, int movedPointIdx)
{
    if (bendIdx < 0 || bendIdx >= static_cast<int>(m_bends.size())) return;

    BendInfo& bend = m_bends[bendIdx];
    if (!bend.isValid) return;
    if (bend.p0Idx < 0 || bend.t1Idx < 0 || bend.midIdx < 0 ||
        bend.t2Idx < 0 || bend.p3Idx < 0) return;

    double R = bend.bendRadius;  // KEEP FIXED

    // Get current positions
    double p0[3], t1[3], t2[3], p3[3];
    m_points[bend.p0Idx]->getPosition(p0[0], p0[1], p0[2]);
    m_points[bend.t1Idx]->getPosition(t1[0], t1[1], t1[2]);
    m_points[bend.t2Idx]->getPosition(t2[0], t2[1], t2[2]);
    m_points[bend.p3Idx]->getPosition(p3[0], p3[1], p3[2]);

    // Calculate direction vectors (pointing toward bend)
    double d1[3] = {t1[0] - p0[0], t1[1] - p0[1], t1[2] - p0[2]};
    double d2[3] = {t2[0] - p3[0], t2[1] - p3[1], t2[2] - p3[2]};

    double len1 = std::sqrt(d1[0]*d1[0] + d1[1]*d1[1] + d1[2]*d1[2]);
    double len2 = std::sqrt(d2[0]*d2[0] + d2[1]*d2[1] + d2[2]*d2[2]);

    if (len1 < 1e-10 || len2 < 1e-10) {
        qDebug() << "recalculateBendWithFixedRadius: degenerate line segment";
        return;
    }

    // Normalize
    d1[0] /= len1; d1[1] /= len1; d1[2] /= len1;
    d2[0] /= len2; d2[1] /= len2; d2[2] /= len2;

    // Find PI (Point of Intersection)
    double w0[3] = {t1[0] - t2[0], t1[1] - t2[1], t1[2] - t2[2]};
    double a = d1[0]*d1[0] + d1[1]*d1[1] + d1[2]*d1[2];  // = 1
    double b = d1[0]*d2[0] + d1[1]*d2[1] + d1[2]*d2[2];
    double c = d2[0]*d2[0] + d2[1]*d2[1] + d2[2]*d2[2];  // = 1
    double d = d1[0]*w0[0] + d1[1]*w0[1] + d1[2]*w0[2];
    double e = d2[0]*w0[0] + d2[1]*w0[1] + d2[2]*w0[2];

    double denom = a*c - b*b;
    if (std::abs(denom) < 1e-10) {
        qDebug() << "recalculateBendWithFixedRadius: lines are parallel";
        return;
    }

    double t_pi = (b*e - c*d) / denom;
    double s_pi = (a*e - b*d) / denom;

    // PI position (average for skew lines)
    double pi1[3] = {t1[0] + t_pi * d1[0], t1[1] + t_pi * d1[1], t1[2] + t_pi * d1[2]};
    double pi2[3] = {t2[0] + s_pi * d2[0], t2[1] + s_pi * d2[1], t2[2] + s_pi * d2[2]};
    double pi[3] = {(pi1[0] + pi2[0]) / 2.0, (pi1[1] + pi2[1]) / 2.0, (pi1[2] + pi2[2]) / 2.0};

    // Calculate bend angle
    double cosAngle = d1[0]*d2[0] + d1[1]*d2[1] + d1[2]*d2[2];
    if (cosAngle > 1.0) cosAngle = 1.0;
    if (cosAngle < -1.0) cosAngle = -1.0;
    double includedAngle = std::acos(cosAngle);
    double bendAngle = M_PI - includedAngle;

    if (bendAngle < 0.01 || bendAngle > M_PI - 0.01) {
        qDebug() << "recalculateBendWithFixedRadius: lines nearly collinear";
        return;
    }

    // Calculate tangent distance with FIXED radius
    double tangentDist = R * std::tan(bendAngle / 2.0);

    // New T1, T2 positions (back from PI along line directions)
    double newT1[3] = {pi[0] - tangentDist * d1[0], pi[1] - tangentDist * d1[1], pi[2] - tangentDist * d1[2]};
    double newT2[3] = {pi[0] - tangentDist * d2[0], pi[1] - tangentDist * d2[1], pi[2] - tangentDist * d2[2]};

    // Calculate BendAxis = d1 x d2
    double bendAxis[3] = {
        d1[1]*d2[2] - d1[2]*d2[1],
        d1[2]*d2[0] - d1[0]*d2[2],
        d1[0]*d2[1] - d1[1]*d2[0]
    };
    double axisLen = std::sqrt(bendAxis[0]*bendAxis[0] + bendAxis[1]*bendAxis[1] + bendAxis[2]*bendAxis[2]);
    if (axisLen > 1e-10) {
        bendAxis[0] /= axisLen; bendAxis[1] /= axisLen; bendAxis[2] /= axisLen;
    }

    // toCenter = d1 x BendAxis
    double toCenter[3] = {
        d1[1]*bendAxis[2] - d1[2]*bendAxis[1],
        d1[2]*bendAxis[0] - d1[0]*bendAxis[2],
        d1[0]*bendAxis[1] - d1[1]*bendAxis[0]
    };
    double toCenterLen = std::sqrt(toCenter[0]*toCenter[0] + toCenter[1]*toCenter[1] + toCenter[2]*toCenter[2]);
    if (toCenterLen > 1e-10) {
        toCenter[0] /= toCenterLen; toCenter[1] /= toCenterLen; toCenter[2] /= toCenterLen;
    }

    // Arc center
    double center[3] = {newT1[0] + toCenter[0] * R, newT1[1] + toCenter[1] * R, newT1[2] + toCenter[2] * R};

    // Midpoint M = Center + normalize(PI - Center) * R
    double bis[3] = {pi[0] - center[0], pi[1] - center[1], pi[2] - center[2]};
    double bisLen = std::sqrt(bis[0]*bis[0] + bis[1]*bis[1] + bis[2]*bis[2]);
    if (bisLen > 1e-10) {
        bis[0] /= bisLen; bis[1] /= bisLen; bis[2] /= bisLen;
    }
    double newMid[3] = {center[0] + R * bis[0], center[1] + R * bis[1], center[2] + R * bis[2]};

    // Update point positions
    m_points[bend.t1Idx]->setPosition(newT1[0], newT1[1], newT1[2]);
    m_points[bend.t2Idx]->setPosition(newT2[0], newT2[1], newT2[2]);
    m_points[bend.midIdx]->setPosition(newMid[0], newMid[1], newMid[2]);

    // Update bend info
    bend.bendAngle = bendAngle * 180.0 / M_PI;
    bend.planeNormal = {bendAxis[0], bendAxis[1], bendAxis[2]};
    bend.planeOrigin = {newT1[0], newT1[1], newT1[2]};

    // Update arc segment
    if (bend.arcIdx >= 0 && bend.arcIdx < static_cast<int>(m_segments.size())) {
        m_segments[bend.arcIdx].centerX = center[0];
        m_segments[bend.arcIdx].centerY = center[1];
        m_segments[bend.arcIdx].centerZ = center[2];
        m_segments[bend.arcIdx].normal = {bendAxis[0], bendAxis[1], bendAxis[2]};
    }

    qDebug() << "recalculateBendWithFixedRadius: bend" << bendIdx
             << "radius=" << R << "angle=" << bend.bendAngle;
}

void SegmentManager::handleSharedPointDrag(int pointIdx)
{
    std::vector<int> affected = findAffectedBends(pointIdx);

    qDebug() << "handleSharedPointDrag: point" << pointIdx << "affects" << affected.size() << "bends";

    if (affected.empty()) return;

    if (affected.size() == 1) {
        // Single bend affected
        recalculateBendWithFixedRadius(affected[0], pointIdx);
    } else if (affected.size() >= 2) {
        // Shared point between bends
        // Sort by bend index to ensure correct order
        std::sort(affected.begin(), affected.end());

        // Recalculate the earlier bend first (keep its P0 fixed)
        recalculateBendWithFixedRadius(affected[0], pointIdx);

        // Then recalculate the later bend (keep its P3 fixed)
        recalculateBendWithFixedRadius(affected[1], pointIdx);

        // Forward propagate to any bends after affected[1]
        if (affected[1] + 1 < static_cast<int>(m_bends.size())) {
            propagateForward(affected[1] + 1);
        }
    }

    updateVisualization();
}

void SegmentManager::propagateForward(int startBendIdx)
{
    qDebug() << "propagateForward: starting from bend" << startBendIdx;

    for (int i = startBendIdx; i < static_cast<int>(m_bends.size()); ++i) {
        // Recalculate this bend with fixed radius
        recalculateBendWithFixedRadius(i, -1);

        // Update rotation angle
        if (i > 0) {
            updateRotationAngle(i);
        }
    }
}

void SegmentManager::updateRotationAngle(int bendIdx)
{
    if (bendIdx <= 0 || bendIdx >= static_cast<int>(m_bends.size())) {
        return;
    }

    const BendInfo& prevBend = m_bends[bendIdx - 1];
    BendInfo& currBend = m_bends[bendIdx];

    if (!prevBend.isValid || !currBend.isValid) {
        currBend.rotationAngle = 0;
        return;
    }

    // Get normal vectors of both bend planes
    const auto& n1 = prevBend.planeNormal;
    const auto& n2 = currBend.planeNormal;

    // Calculate angle between planes
    double cosTheta = n1[0]*n2[0] + n1[1]*n2[1] + n1[2]*n2[2];
    if (cosTheta > 1.0) cosTheta = 1.0;
    if (cosTheta < -1.0) cosTheta = -1.0;
    double theta = std::acos(cosTheta);

    // Determine sign using cross product and tube axis direction
    // Tube axis is approximately the direction from prevBend.t2 to currBend.t1
    double tubeAxis[3];
    if (prevBend.t2Idx >= 0 && currBend.t1Idx >= 0) {
        double pt2[3], ct1[3];
        m_points[prevBend.t2Idx]->getPosition(pt2[0], pt2[1], pt2[2]);
        m_points[currBend.t1Idx]->getPosition(ct1[0], ct1[1], ct1[2]);
        tubeAxis[0] = ct1[0] - pt2[0];
        tubeAxis[1] = ct1[1] - pt2[1];
        tubeAxis[2] = ct1[2] - pt2[2];

        double axisLen = std::sqrt(tubeAxis[0]*tubeAxis[0] + tubeAxis[1]*tubeAxis[1] + tubeAxis[2]*tubeAxis[2]);
        if (axisLen > 1e-10) {
            tubeAxis[0] /= axisLen; tubeAxis[1] /= axisLen; tubeAxis[2] /= axisLen;

            // Cross product n1 x n2
            double cross[3] = {
                n1[1]*n2[2] - n1[2]*n2[1],
                n1[2]*n2[0] - n1[0]*n2[2],
                n1[0]*n2[1] - n1[1]*n2[0]
            };

            // Dot with tube axis to determine sign
            double sign = cross[0]*tubeAxis[0] + cross[1]*tubeAxis[1] + cross[2]*tubeAxis[2];
            if (sign < 0) theta = -theta;
        }
    }

    currBend.rotationAngle = theta * 180.0 / M_PI;

    qDebug() << "updateRotationAngle: bend" << bendIdx << "rotation=" << currBend.rotationAngle << "degrees";
}
