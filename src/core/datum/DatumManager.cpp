/**
 * @file DatumManager.cpp
 * @brief Implementation of datum geometry manager
 */

#include "DatumManager.h"

#include <QDebug>
#include <QJsonArray>

// OpenCASCADE
#include <gp.hxx>
#include <gp_Ax2.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <GC_MakePlane.hxx>
#include <BRepBuilderAPI_Transform.hxx>

namespace {
    constexpr double EPSILON = 1e-9;
}

DatumManager::DatumManager(QObject* parent)
    : QObject(parent)
{
}

DatumManager::~DatumManager() = default;

// === Standard Planes ===

void DatumManager::createStandardPlanes()
{
    // Create XY plane (Z = 0)
    {
        DatumPlane plane;
        plane.id = generatePlaneId();
        plane.name = QStringLiteral("XY Plane");
        plane.creationMode = PlaneCreationMode::Standard;
        plane.standardType = StandardPlane::XY;
        plane.plane = gp_Pln(gp::XOY());
        plane.isLocked = true;
        plane.colorR = 0.3;
        plane.colorG = 0.3;
        plane.colorB = 0.8;  // Blue-ish
        plane.opacity = 0.25;
        m_planes.push_back(plane);
        emit planeCreated(plane.id);
    }

    // Create XZ plane (Y = 0)
    {
        DatumPlane plane;
        plane.id = generatePlaneId();
        plane.name = QStringLiteral("XZ Plane");
        plane.creationMode = PlaneCreationMode::Standard;
        plane.standardType = StandardPlane::XZ;
        plane.plane = gp_Pln(gp::ZOX());
        plane.isLocked = true;
        plane.colorR = 0.3;
        plane.colorG = 0.8;
        plane.colorB = 0.3;  // Green-ish
        plane.opacity = 0.25;
        m_planes.push_back(plane);
        emit planeCreated(plane.id);
    }

    // Create YZ plane (X = 0)
    {
        DatumPlane plane;
        plane.id = generatePlaneId();
        plane.name = QStringLiteral("YZ Plane");
        plane.creationMode = PlaneCreationMode::Standard;
        plane.standardType = StandardPlane::YZ;
        plane.plane = gp_Pln(gp::YOZ());
        plane.isLocked = true;
        plane.colorR = 0.8;
        plane.colorG = 0.3;
        plane.colorB = 0.3;  // Red-ish
        plane.opacity = 0.25;
        m_planes.push_back(plane);
        emit planeCreated(plane.id);
    }

    qDebug() << "DatumManager: Created 3 standard planes";
}

// === Plane Creation ===

int DatumManager::createPlaneFromStandard(StandardPlane type, double offset)
{
    DatumPlane plane;
    plane.id = generatePlaneId();
    plane.creationMode = PlaneCreationMode::Standard;
    plane.standardType = type;
    plane.offsetDistance = offset;

    gp_Pnt origin(0, 0, 0);
    gp_Dir normal;

    switch (type) {
        case StandardPlane::XY:
        case StandardPlane::XY_Offset:
            normal = gp_Dir(0, 0, 1);
            origin.SetZ(offset);
            plane.name = offset == 0.0 ? QStringLiteral("XY Plane")
                                        : QString("XY Plane (Z=%1)").arg(offset);
            plane.colorR = 0.3; plane.colorG = 0.3; plane.colorB = 0.8;
            break;

        case StandardPlane::XZ:
        case StandardPlane::XZ_Offset:
            normal = gp_Dir(0, 1, 0);
            origin.SetY(offset);
            plane.name = offset == 0.0 ? QStringLiteral("XZ Plane")
                                        : QString("XZ Plane (Y=%1)").arg(offset);
            plane.colorR = 0.3; plane.colorG = 0.8; plane.colorB = 0.3;
            break;

        case StandardPlane::YZ:
        case StandardPlane::YZ_Offset:
            normal = gp_Dir(1, 0, 0);
            origin.SetX(offset);
            plane.name = offset == 0.0 ? QStringLiteral("YZ Plane")
                                        : QString("YZ Plane (X=%1)").arg(offset);
            plane.colorR = 0.8; plane.colorG = 0.3; plane.colorB = 0.3;
            break;
    }

    plane.plane = gp_Pln(origin, normal);
    plane.isLocked = (offset == 0.0);  // Lock only the origin planes

    m_planes.push_back(plane);
    emit planeCreated(plane.id);

    qDebug() << "DatumManager: Created standard plane" << plane.name << "id=" << plane.id;
    return plane.id;
}

int DatumManager::createPlaneFrom3Points(const gp_Pnt& p1, const gp_Pnt& p2, const gp_Pnt& p3,
                                          const QString& name)
{
    // Check if points are collinear
    gp_Vec v1(p1, p2);
    gp_Vec v2(p1, p3);

    if (v1.Magnitude() < EPSILON || v2.Magnitude() < EPSILON) {
        qWarning() << "DatumManager: Points too close together";
        return -1;
    }

    gp_Vec normal = v1.Crossed(v2);
    if (normal.Magnitude() < EPSILON) {
        qWarning() << "DatumManager: Points are collinear, cannot create plane";
        return -1;
    }

    // Create plane using GC_MakePlane
    GC_MakePlane makePlane(p1, p2, p3);
    if (!makePlane.IsDone()) {
        qWarning() << "DatumManager: Failed to create plane from 3 points";
        return -1;
    }

    DatumPlane plane;
    plane.id = generatePlaneId();
    plane.name = name.isEmpty() ? generatePlaneName(PlaneCreationMode::ThreePoints) : name;
    plane.creationMode = PlaneCreationMode::ThreePoints;
    plane.plane = makePlane.Value()->Pln();
    plane.creationPoints = {p1, p2, p3};

    m_planes.push_back(plane);
    emit planeCreated(plane.id);

    qDebug() << "DatumManager: Created plane from 3 points" << plane.name << "id=" << plane.id;
    return plane.id;
}

int DatumManager::createMidplane(const gp_Pnt& p1, const gp_Pnt& p2, const QString& name)
{
    gp_Vec v(p1, p2);
    if (v.Magnitude() < EPSILON) {
        qWarning() << "DatumManager: Points too close for midplane";
        return -1;
    }

    // Midpoint
    gp_Pnt midpoint(
        (p1.X() + p2.X()) / 2.0,
        (p1.Y() + p2.Y()) / 2.0,
        (p1.Z() + p2.Z()) / 2.0
    );

    // Normal is the direction from p1 to p2
    gp_Dir normal(v);

    DatumPlane plane;
    plane.id = generatePlaneId();
    plane.name = name.isEmpty() ? generatePlaneName(PlaneCreationMode::TwoPoints) : name;
    plane.creationMode = PlaneCreationMode::TwoPoints;
    plane.plane = gp_Pln(midpoint, normal);
    plane.creationPoints = {p1, p2};

    m_planes.push_back(plane);
    emit planeCreated(plane.id);

    qDebug() << "DatumManager: Created midplane" << plane.name << "id=" << plane.id;
    return plane.id;
}

int DatumManager::createMidplaneBetweenPlanes(int planeId1, int planeId2, const QString& name)
{
    const DatumPlane* plane1 = getPlane(planeId1);
    const DatumPlane* plane2 = getPlane(planeId2);

    if (!plane1 || !plane2) {
        qWarning() << "DatumManager: One or both planes not found for midplane";
        return -1;
    }

    // Get normals of both planes
    gp_Dir normal1 = plane1->plane.Axis().Direction();
    gp_Dir normal2 = plane2->plane.Axis().Direction();

    // Check if planes are parallel (normals should be parallel or anti-parallel)
    double dot = normal1.Dot(normal2);
    if (std::abs(std::abs(dot) - 1.0) > 0.01) {
        qWarning() << "DatumManager: Planes are not parallel, cannot create midplane";
        return -1;
    }

    // Get locations of both planes
    gp_Pnt loc1 = plane1->plane.Location();
    gp_Pnt loc2 = plane2->plane.Location();

    // Calculate midpoint location
    gp_Pnt midLocation(
        (loc1.X() + loc2.X()) / 2.0,
        (loc1.Y() + loc2.Y()) / 2.0,
        (loc1.Z() + loc2.Z()) / 2.0
    );

    // Use the normal from first plane (they should be the same or opposite)
    gp_Dir midNormal = normal1;

    DatumPlane plane;
    plane.id = generatePlaneId();
    plane.name = name.isEmpty() ?
        QString("Midplane (%1, %2)").arg(plane1->name).arg(plane2->name) : name;
    plane.creationMode = PlaneCreationMode::TwoPoints;  // Reuse this mode
    plane.plane = gp_Pln(midLocation, midNormal);
    plane.baseRefId = planeId1;  // Store reference to first plane

    m_planes.push_back(plane);
    emit planeCreated(plane.id);

    qDebug() << "DatumManager: Created midplane between planes" << plane.name << "id=" << plane.id;
    return plane.id;
}

int DatumManager::createPlaneFromPointAndNormal(const gp_Pnt& point, const gp_Dir& normal,
                                                 const QString& name)
{
    DatumPlane plane;
    plane.id = generatePlaneId();
    plane.name = name.isEmpty() ? generatePlaneName(PlaneCreationMode::PointAndNormal) : name;
    plane.creationMode = PlaneCreationMode::PointAndNormal;
    plane.plane = gp_Pln(point, normal);
    plane.creationPoints = {point};

    m_planes.push_back(plane);
    emit planeCreated(plane.id);

    qDebug() << "DatumManager: Created plane from point+normal" << plane.name << "id=" << plane.id;
    return plane.id;
}

int DatumManager::createOffsetPlane(int basePlaneId, double offset, const QString& name)
{
    const DatumPlane* basePlane = getPlane(basePlaneId);
    if (!basePlane) {
        qWarning() << "DatumManager: Base plane not found" << basePlaneId;
        return -1;
    }

    // Get the base plane's location and normal
    gp_Pnt baseLocation = basePlane->plane.Location();
    gp_Dir baseNormal = basePlane->plane.Axis().Direction();

    // Offset the location along the normal
    gp_Pnt newLocation(
        baseLocation.X() + baseNormal.X() * offset,
        baseLocation.Y() + baseNormal.Y() * offset,
        baseLocation.Z() + baseNormal.Z() * offset
    );

    DatumPlane plane;
    plane.id = generatePlaneId();
    plane.name = name.isEmpty() ?
        QString("%1 Offset %2").arg(basePlane->name).arg(offset) : name;
    plane.creationMode = PlaneCreationMode::OffsetFromPlane;
    plane.plane = gp_Pln(newLocation, baseNormal);
    plane.baseRefId = basePlaneId;
    plane.offsetDistance = offset;

    // Inherit color from base plane
    plane.colorR = basePlane->colorR;
    plane.colorG = basePlane->colorG;
    plane.colorB = basePlane->colorB;

    m_planes.push_back(plane);
    emit planeCreated(plane.id);

    qDebug() << "DatumManager: Created offset plane" << plane.name << "id=" << plane.id;
    return plane.id;
}

// === Axis Creation ===

int DatumManager::createAxisFrom2Points(const gp_Pnt& p1, const gp_Pnt& p2, const QString& name)
{
    gp_Vec v(p1, p2);
    if (v.Magnitude() < EPSILON) {
        qWarning() << "DatumManager: Points too close for axis";
        return -1;
    }

    DatumAxis axis;
    axis.id = generateAxisId();
    axis.name = name.isEmpty() ? generateAxisName() : name;
    axis.axis = gp_Ax1(p1, gp_Dir(v));
    axis.point1 = p1;
    axis.point2 = p2;
    axis.displayLength = v.Magnitude() * 1.5;  // Extend beyond points

    m_axes.push_back(axis);
    emit axisCreated(axis.id);

    qDebug() << "DatumManager: Created axis" << axis.name << "id=" << axis.id;
    return axis.id;
}

int DatumManager::createPlaneFrom2Axes(int axis1Id, int axis2Id, const QString& name)
{
    const DatumAxis* ax1 = getAxis(axis1Id);
    const DatumAxis* ax2 = getAxis(axis2Id);

    if (!ax1 || !ax2) {
        qWarning() << "DatumManager: One or both axes not found for plane creation";
        return -1;
    }

    if (axis1Id == axis2Id) {
        qWarning() << "DatumManager: Cannot create plane from same axis";
        return -1;
    }

    // Get directions of both axes
    gp_Dir dir1 = ax1->axis.Direction();
    gp_Dir dir2 = ax2->axis.Direction();

    // Check if parallel (cross product magnitude ~ 0)
    gp_Vec cross = gp_Vec(dir1).Crossed(gp_Vec(dir2));
    if (cross.Magnitude() < 0.001) {
        qWarning() << "DatumManager: Axes are parallel, cannot create unique plane";
        return -1;
    }

    // Find intersection point of two axes (or closest point if skew)
    // For simplicity, use the origin of the first axis
    // A more complete implementation would find the actual intersection
    gp_Pnt origin = ax1->axis.Location();

    // Try to find intersection point
    // Line 1: P1 + t * D1
    // Line 2: P2 + s * D2
    // We want to find if they intersect or are close
    gp_Pnt loc1 = ax1->axis.Location();
    gp_Pnt loc2 = ax2->axis.Location();
    gp_Vec v12(loc1, loc2);  // Vector from line1 origin to line2 origin

    // Check if lines intersect (are coplanar and not parallel)
    // Mixed product (v12 . (d1 x d2)) should be ~0 for coplanar lines
    double mixedProduct = v12.Dot(cross);
    if (std::abs(mixedProduct) < 1.0) {  // Lines are approximately coplanar
        // Find intersection parameter for line 1
        // Using formula: t = (v12 x D2) . (D1 x D2) / |D1 x D2|^2
        gp_Vec v12_cross_d2 = v12.Crossed(gp_Vec(dir2));
        double t = v12_cross_d2.Dot(cross) / (cross.Magnitude() * cross.Magnitude());

        // Intersection point
        origin = gp_Pnt(
            loc1.X() + t * dir1.X(),
            loc1.Y() + t * dir1.Y(),
            loc1.Z() + t * dir1.Z()
        );
    }
    // If lines are skew, origin remains at ax1->axis.Location()

    // Normal = cross product of two directions (already computed)
    gp_Dir normal(cross);

    DatumPlane plane;
    plane.id = generatePlaneId();
    plane.name = name.isEmpty() ?
        QString("Plane (%1, %2)").arg(ax1->name).arg(ax2->name) : name;
    plane.creationMode = PlaneCreationMode::TwoAxes;
    plane.plane = gp_Pln(origin, normal);
    plane.axisRef1Id = axis1Id;
    plane.axisRef2Id = axis2Id;

    // Use a distinct color for axis-derived planes
    plane.colorR = 0.6;
    plane.colorG = 0.4;
    plane.colorB = 0.7;

    m_planes.push_back(plane);
    emit planeCreated(plane.id);

    qDebug() << "DatumManager: Created plane from 2 axes" << plane.name << "id=" << plane.id;
    return plane.id;
}

// === Snap/Query Operations ===

gp_Pnt DatumManager::projectPointOnAxis(const gp_Pnt& point, int axisId) const
{
    const DatumAxis* axis = getAxis(axisId);
    if (!axis) {
        return point;  // Return original if axis not found
    }

    // Project point onto the infinite line defined by axis
    // Formula: projected = origin + ((point - origin) . direction) * direction
    gp_Vec v(axis->axis.Location(), point);
    double param = v.Dot(gp_Vec(axis->axis.Direction()));

    return axis->axis.Location().Translated(gp_Vec(axis->axis.Direction()) * param);
}

int DatumManager::findNearestAxis(const gp_Pnt& point, double maxDistance,
                                   gp_Pnt& outProjectedPoint, double& outDistance) const
{
    int nearestAxisId = -1;
    double nearestDistance = maxDistance;
    gp_Pnt nearestProjection;

    for (const auto& axis : m_axes) {
        if (!axis.isVisible) continue;  // Skip hidden axes

        // Project point onto this axis
        gp_Vec v(axis.axis.Location(), point);
        double param = v.Dot(gp_Vec(axis.axis.Direction()));
        gp_Pnt projected = axis.axis.Location().Translated(
            gp_Vec(axis.axis.Direction()) * param);

        // Check if projection is within the axis display bounds
        // (between point1 and point2, with some tolerance)
        double axisLength = axis.point1.Distance(axis.point2);
        gp_Vec axisVec(axis.point1, axis.point2);
        gp_Vec toProjected(axis.point1, projected);
        double projParam = axisVec.IsParallel(toProjected, 0.01) ?
            toProjected.Magnitude() / axisLength : -1;

        // Allow snapping within the axis segment (with 20% extension on each end)
        if (projParam >= -0.2 && projParam <= 1.2) {
            double distance = point.Distance(projected);
            if (distance < nearestDistance) {
                nearestDistance = distance;
                nearestAxisId = axis.id;
                nearestProjection = projected;
            }
        }
    }

    if (nearestAxisId >= 0) {
        outProjectedPoint = nearestProjection;
        outDistance = nearestDistance;
    }

    return nearestAxisId;
}

// === Query ===

const DatumPlane* DatumManager::getPlane(int id) const
{
    int index = findPlaneIndex(id);
    return index >= 0 ? &m_planes[index] : nullptr;
}

DatumPlane* DatumManager::getPlane(int id)
{
    int index = findPlaneIndex(id);
    return index >= 0 ? &m_planes[index] : nullptr;
}

const DatumAxis* DatumManager::getAxis(int id) const
{
    int index = findAxisIndex(id);
    return index >= 0 ? &m_axes[index] : nullptr;
}

DatumAxis* DatumManager::getAxis(int id)
{
    int index = findAxisIndex(id);
    return index >= 0 ? &m_axes[index] : nullptr;
}

int DatumManager::findPlaneByName(const QString& name) const
{
    for (const auto& plane : m_planes) {
        if (plane.name == name) {
            return plane.id;
        }
    }
    return -1;
}

// === Operations ===

TopoDS_Shape DatumManager::mirrorShape(const TopoDS_Shape& shape, int planeId) const
{
    const DatumPlane* plane = getPlane(planeId);
    if (!plane) {
        qWarning() << "DatumManager: Plane not found for mirror" << planeId;
        return TopoDS_Shape();
    }

    if (shape.IsNull()) {
        return TopoDS_Shape();
    }

    try {
        gp_Trsf mirror;
        // SetMirror requires gp_Ax2, create from plane's position and normal
        gp_Ax2 mirrorAxis(plane->plane.Location(), plane->plane.Axis().Direction());
        mirror.SetMirror(mirrorAxis);

        BRepBuilderAPI_Transform transform(shape, mirror, true);
        if (!transform.IsDone()) {
            qWarning() << "DatumManager: Mirror transform failed";
            return TopoDS_Shape();
        }

        return transform.Shape();
    } catch (const Standard_Failure& e) {
        qWarning() << "DatumManager: Mirror exception:" << e.GetMessageString();
        return TopoDS_Shape();
    }
}

gp_Pnt DatumManager::mirrorPoint(const gp_Pnt& point, int planeId) const
{
    const DatumPlane* plane = getPlane(planeId);
    if (!plane) {
        return point;  // Return original if plane not found
    }

    gp_Trsf mirror;
    gp_Ax2 mirrorAxis(plane->plane.Location(), plane->plane.Axis().Direction());
    mirror.SetMirror(mirrorAxis);

    gp_Pnt result = point;
    result.Transform(mirror);
    return result;
}

std::vector<gp_Pnt> DatumManager::mirrorPoints(const std::vector<gp_Pnt>& points, int planeId) const
{
    const DatumPlane* plane = getPlane(planeId);
    if (!plane) {
        return points;  // Return originals if plane not found
    }

    gp_Trsf mirror;
    gp_Ax2 mirrorAxis(plane->plane.Location(), plane->plane.Axis().Direction());
    mirror.SetMirror(mirrorAxis);

    std::vector<gp_Pnt> result;
    result.reserve(points.size());

    for (const auto& pt : points) {
        gp_Pnt mirrored = pt;
        mirrored.Transform(mirror);
        result.push_back(mirrored);
    }

    return result;
}

// === Management ===

bool DatumManager::removePlane(int id)
{
    int index = findPlaneIndex(id);
    if (index < 0) {
        return false;
    }

    if (m_planes[index].isLocked) {
        qWarning() << "DatumManager: Cannot remove locked plane" << m_planes[index].name;
        return false;
    }

    m_planes.erase(m_planes.begin() + index);
    emit planeRemoved(id);
    return true;
}

bool DatumManager::removeAxis(int id)
{
    int index = findAxisIndex(id);
    if (index < 0) {
        return false;
    }

    if (m_axes[index].isLocked) {
        qWarning() << "DatumManager: Cannot remove locked axis" << m_axes[index].name;
        return false;
    }

    m_axes.erase(m_axes.begin() + index);
    emit axisRemoved(id);
    return true;
}

void DatumManager::clearAll()
{
    // Remove all planes
    while (!m_planes.empty()) {
        int id = m_planes.back().id;
        m_planes.pop_back();
        emit planeRemoved(id);
    }

    // Remove all axes
    while (!m_axes.empty()) {
        int id = m_axes.back().id;
        m_axes.pop_back();
        emit axisRemoved(id);
    }

    m_nextPlaneId = 1;
    m_nextAxisId = 1;
    m_planeNameCounter = 1;
    m_axisNameCounter = 1;
}

void DatumManager::clearUserDatums()
{
    // Remove non-locked planes
    for (auto it = m_planes.begin(); it != m_planes.end(); ) {
        if (!it->isLocked) {
            int id = it->id;
            it = m_planes.erase(it);
            emit planeRemoved(id);
        } else {
            ++it;
        }
    }

    // Remove non-locked axes
    for (auto it = m_axes.begin(); it != m_axes.end(); ) {
        if (!it->isLocked) {
            int id = it->id;
            it = m_axes.erase(it);
            emit axisRemoved(id);
        } else {
            ++it;
        }
    }
}

// === Visibility ===

void DatumManager::setPlaneVisible(int id, bool visible)
{
    DatumPlane* plane = getPlane(id);
    if (plane && plane->isVisible != visible) {
        plane->isVisible = visible;
        emit planeModified(id);
    }
}

void DatumManager::setAxisVisible(int id, bool visible)
{
    DatumAxis* axis = getAxis(id);
    if (axis && axis->isVisible != visible) {
        axis->isVisible = visible;
        emit axisModified(id);
    }
}

void DatumManager::setAllPlanesVisible(bool visible)
{
    for (auto& plane : m_planes) {
        if (plane.isVisible != visible) {
            plane.isVisible = visible;
            emit planeModified(plane.id);
        }
    }
}

void DatumManager::setAllAxesVisible(bool visible)
{
    for (auto& axis : m_axes) {
        if (axis.isVisible != visible) {
            axis.isVisible = visible;
            emit axisModified(axis.id);
        }
    }
}

void DatumManager::setPlaneDisplaySize(int id, double size)
{
    DatumPlane* plane = getPlane(id);
    if (plane && plane->displaySize != size) {
        plane->displaySize = size;
        emit planeModified(id);
    }
}

// === Persistence ===

QJsonObject DatumManager::toJson() const
{
    QJsonObject root;

    // Save planes
    QJsonArray planesArray;
    for (const auto& plane : m_planes) {
        QJsonObject planeObj;
        planeObj["id"] = plane.id;
        planeObj["name"] = plane.name;
        planeObj["creationMode"] = static_cast<int>(plane.creationMode);
        planeObj["standardType"] = static_cast<int>(plane.standardType);
        planeObj["isLocked"] = plane.isLocked;
        planeObj["isVisible"] = plane.isVisible;
        planeObj["displaySize"] = plane.displaySize;
        planeObj["opacity"] = plane.opacity;
        planeObj["colorR"] = plane.colorR;
        planeObj["colorG"] = plane.colorG;
        planeObj["colorB"] = plane.colorB;

        // Save plane geometry
        const gp_Pnt& loc = plane.plane.Location();
        const gp_Dir& dir = plane.plane.Axis().Direction();
        planeObj["locX"] = loc.X();
        planeObj["locY"] = loc.Y();
        planeObj["locZ"] = loc.Z();
        planeObj["dirX"] = dir.X();
        planeObj["dirY"] = dir.Y();
        planeObj["dirZ"] = dir.Z();

        // Save creation points
        QJsonArray pointsArray;
        for (const auto& pt : plane.creationPoints) {
            QJsonArray ptArr;
            ptArr.append(pt.X());
            ptArr.append(pt.Y());
            ptArr.append(pt.Z());
            pointsArray.append(ptArr);
        }
        planeObj["creationPoints"] = pointsArray;

        planeObj["baseRefId"] = plane.baseRefId;
        planeObj["offsetDistance"] = plane.offsetDistance;

        planesArray.append(planeObj);
    }
    root["planes"] = planesArray;

    // Save axes
    QJsonArray axesArray;
    for (const auto& axis : m_axes) {
        QJsonObject axisObj;
        axisObj["id"] = axis.id;
        axisObj["name"] = axis.name;
        axisObj["isLocked"] = axis.isLocked;
        axisObj["isVisible"] = axis.isVisible;
        axisObj["displayLength"] = axis.displayLength;
        axisObj["colorR"] = axis.colorR;
        axisObj["colorG"] = axis.colorG;
        axisObj["colorB"] = axis.colorB;

        // Save points
        axisObj["p1X"] = axis.point1.X();
        axisObj["p1Y"] = axis.point1.Y();
        axisObj["p1Z"] = axis.point1.Z();
        axisObj["p2X"] = axis.point2.X();
        axisObj["p2Y"] = axis.point2.Y();
        axisObj["p2Z"] = axis.point2.Z();

        axesArray.append(axisObj);
    }
    root["axes"] = axesArray;

    root["nextPlaneId"] = m_nextPlaneId;
    root["nextAxisId"] = m_nextAxisId;

    return root;
}

bool DatumManager::fromJson(const QJsonObject& json)
{
    clearAll();

    // Load planes
    QJsonArray planesArray = json["planes"].toArray();
    for (const auto& val : planesArray) {
        QJsonObject obj = val.toObject();

        DatumPlane plane;
        plane.id = obj["id"].toInt();
        plane.name = obj["name"].toString();
        plane.creationMode = static_cast<PlaneCreationMode>(obj["creationMode"].toInt());
        plane.standardType = static_cast<StandardPlane>(obj["standardType"].toInt());
        plane.isLocked = obj["isLocked"].toBool();
        plane.isVisible = obj["isVisible"].toBool(true);
        plane.displaySize = obj["displaySize"].toDouble(200.0);
        plane.opacity = obj["opacity"].toDouble(0.3);
        plane.colorR = obj["colorR"].toDouble(0.5);
        plane.colorG = obj["colorG"].toDouble(0.5);
        plane.colorB = obj["colorB"].toDouble(0.8);

        // Load plane geometry
        gp_Pnt loc(obj["locX"].toDouble(), obj["locY"].toDouble(), obj["locZ"].toDouble());
        gp_Dir dir(obj["dirX"].toDouble(), obj["dirY"].toDouble(), obj["dirZ"].toDouble());
        plane.plane = gp_Pln(loc, dir);

        // Load creation points
        QJsonArray pointsArray = obj["creationPoints"].toArray();
        for (const auto& ptVal : pointsArray) {
            QJsonArray ptArr = ptVal.toArray();
            if (ptArr.size() >= 3) {
                plane.creationPoints.emplace_back(
                    ptArr[0].toDouble(), ptArr[1].toDouble(), ptArr[2].toDouble());
            }
        }

        plane.baseRefId = obj["baseRefId"].toInt(-1);
        plane.offsetDistance = obj["offsetDistance"].toDouble(0.0);

        m_planes.push_back(plane);
        emit planeCreated(plane.id);
    }

    // Load axes
    QJsonArray axesArray = json["axes"].toArray();
    for (const auto& val : axesArray) {
        QJsonObject obj = val.toObject();

        DatumAxis axis;
        axis.id = obj["id"].toInt();
        axis.name = obj["name"].toString();
        axis.isLocked = obj["isLocked"].toBool();
        axis.isVisible = obj["isVisible"].toBool(true);
        axis.displayLength = obj["displayLength"].toDouble(300.0);
        axis.colorR = obj["colorR"].toDouble(0.8);
        axis.colorG = obj["colorG"].toDouble(0.2);
        axis.colorB = obj["colorB"].toDouble(0.2);

        axis.point1 = gp_Pnt(obj["p1X"].toDouble(), obj["p1Y"].toDouble(), obj["p1Z"].toDouble());
        axis.point2 = gp_Pnt(obj["p2X"].toDouble(), obj["p2Y"].toDouble(), obj["p2Z"].toDouble());

        gp_Vec v(axis.point1, axis.point2);
        if (v.Magnitude() > EPSILON) {
            axis.axis = gp_Ax1(axis.point1, gp_Dir(v));
        }

        m_axes.push_back(axis);
        emit axisCreated(axis.id);
    }

    m_nextPlaneId = json["nextPlaneId"].toInt(1);
    m_nextAxisId = json["nextAxisId"].toInt(1);

    return true;
}

// === Private ===

int DatumManager::generatePlaneId()
{
    return m_nextPlaneId++;
}

int DatumManager::generateAxisId()
{
    return m_nextAxisId++;
}

QString DatumManager::generatePlaneName(PlaneCreationMode mode)
{
    QString prefix;
    switch (mode) {
        case PlaneCreationMode::ThreePoints: prefix = "Plane3Pt"; break;
        case PlaneCreationMode::TwoPoints: prefix = "Midplane"; break;
        case PlaneCreationMode::PointAndNormal: prefix = "PlanePN"; break;
        case PlaneCreationMode::OffsetFromPlane: prefix = "OffsetPlane"; break;
        case PlaneCreationMode::LineAndPoint: prefix = "PlaneLP"; break;
        case PlaneCreationMode::TwoAxes: prefix = "Plane2Ax"; break;
        default: prefix = "Plane"; break;
    }
    return QString("%1_%2").arg(prefix).arg(m_planeNameCounter++);
}

QString DatumManager::generateAxisName()
{
    return QString("Axis_%1").arg(m_axisNameCounter++);
}

int DatumManager::findPlaneIndex(int id) const
{
    for (size_t i = 0; i < m_planes.size(); ++i) {
        if (m_planes[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int DatumManager::findAxisIndex(int id) const
{
    for (size_t i = 0; i < m_axes.size(); ++i) {
        if (m_axes[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}
