/**
 * @file DatumManager.h
 * @brief Manager for reference geometry (planes, axes)
 *
 * Provides creation, management, and operations using datum geometry
 * for CAD operations like mirroring and transformations.
 */

#pragma once

#include <QObject>
#include <QJsonObject>
#include <vector>
#include <memory>
#include "DatumGeometry.h"

#include <TopoDS_Shape.hxx>

class DatumManager : public QObject
{
    Q_OBJECT

public:
    explicit DatumManager(QObject* parent = nullptr);
    ~DatumManager() override;

    // === Standard Planes ===

    /**
     * @brief Create the 3 standard planes (XY, XZ, YZ) at origin
     * Call this once at startup
     */
    void createStandardPlanes();

    // === Plane Creation ===

    /**
     * @brief Create a standard plane (XY, XZ, YZ) with optional offset
     * @param type Which standard plane
     * @param offset Distance from origin along normal
     * @return ID of created plane
     */
    int createPlaneFromStandard(StandardPlane type, double offset = 0.0);

    /**
     * @brief Create a plane passing through 3 points
     * @param p1, p2, p3 The three points
     * @param name Optional custom name
     * @return ID of created plane, or -1 if points are collinear
     */
    int createPlaneFrom3Points(const gp_Pnt& p1, const gp_Pnt& p2, const gp_Pnt& p3,
                                const QString& name = QString());

    /**
     * @brief Create a midplane between 2 points
     * The plane passes through the midpoint and is perpendicular to the line
     * @param p1, p2 The two points
     * @param name Optional custom name
     * @return ID of created plane
     */
    int createMidplane(const gp_Pnt& p1, const gp_Pnt& p2,
                       const QString& name = QString());

    /**
     * @brief Create a midplane between 2 existing planes
     * The plane is parallel to both and located at their midpoint
     * @param planeId1 First plane ID
     * @param planeId2 Second plane ID
     * @param name Optional custom name
     * @return ID of created plane, or -1 if planes not found or not parallel
     */
    int createMidplaneBetweenPlanes(int planeId1, int planeId2,
                                     const QString& name = QString());

    /**
     * @brief Create a plane from a point and normal direction
     * @param point A point on the plane
     * @param normal Normal direction of the plane
     * @param name Optional custom name
     * @return ID of created plane
     */
    int createPlaneFromPointAndNormal(const gp_Pnt& point, const gp_Dir& normal,
                                       const QString& name = QString());

    /**
     * @brief Create a plane parallel to an existing plane with offset
     * @param basePlaneId ID of the base plane
     * @param offset Distance from base plane (positive = along normal)
     * @param name Optional custom name
     * @return ID of created plane, or -1 if base plane not found
     */
    int createOffsetPlane(int basePlaneId, double offset,
                          const QString& name = QString());

    // === Axis Creation ===

    /**
     * @brief Create an axis from 2 points
     * @param p1 Start point (origin of axis)
     * @param p2 End point (defines direction)
     * @param name Optional custom name
     * @return ID of created axis
     */
    int createAxisFrom2Points(const gp_Pnt& p1, const gp_Pnt& p2,
                              const QString& name = QString());

    /**
     * @brief Create a plane containing two intersecting axes
     * The plane normal is the cross product of the two axis directions.
     * If axes don't intersect, uses the origin of the first axis.
     * @param axis1Id First axis ID
     * @param axis2Id Second axis ID
     * @param name Optional custom name
     * @return ID of created plane, or -1 if axes are parallel or not found
     */
    int createPlaneFrom2Axes(int axis1Id, int axis2Id,
                              const QString& name = QString());

    // === Snap/Query Operations ===

    /**
     * @brief Project a point onto an axis (find nearest point on axis line)
     * @param point The point to project
     * @param axisId The axis to project onto
     * @return The projected point on the axis
     */
    gp_Pnt projectPointOnAxis(const gp_Pnt& point, int axisId) const;

    /**
     * @brief Find the nearest axis to a given point
     * @param point The query point
     * @param maxDistance Maximum distance to consider (snap radius)
     * @param outProjectedPoint [out] The projected point on the nearest axis
     * @param outDistance [out] The distance from point to projected point
     * @return Axis ID, or -1 if no axis within maxDistance
     */
    int findNearestAxis(const gp_Pnt& point, double maxDistance,
                        gp_Pnt& outProjectedPoint, double& outDistance) const;

    // === Query ===

    const DatumPlane* getPlane(int id) const;
    DatumPlane* getPlane(int id);
    const DatumAxis* getAxis(int id) const;
    DatumAxis* getAxis(int id);

    const std::vector<DatumPlane>& planes() const { return m_planes; }
    const std::vector<DatumAxis>& axes() const { return m_axes; }

    int planeCount() const { return static_cast<int>(m_planes.size()); }
    int axisCount() const { return static_cast<int>(m_axes.size()); }

    /**
     * @brief Find plane by name
     * @return Plane ID or -1 if not found
     */
    int findPlaneByName(const QString& name) const;

    // === Operations using Datums ===

    /**
     * @brief Mirror a shape across a plane
     * @param shape Shape to mirror
     * @param planeId ID of datum plane
     * @return Mirrored shape (null if failed)
     */
    TopoDS_Shape mirrorShape(const TopoDS_Shape& shape, int planeId) const;

    /**
     * @brief Mirror a single point across a plane
     * @param point Point to mirror
     * @param planeId ID of datum plane
     * @return Mirrored point
     */
    gp_Pnt mirrorPoint(const gp_Pnt& point, int planeId) const;

    /**
     * @brief Mirror multiple points across a plane
     * @param points Points to mirror
     * @param planeId ID of datum plane
     * @return Mirrored points
     */
    std::vector<gp_Pnt> mirrorPoints(const std::vector<gp_Pnt>& points,
                                      int planeId) const;

    // === Management ===

    /**
     * @brief Remove a plane by ID
     * @return true if removed, false if not found or locked
     */
    bool removePlane(int id);

    /**
     * @brief Remove an axis by ID
     * @return true if removed, false if not found or locked
     */
    bool removeAxis(int id);

    /**
     * @brief Clear all datums (including standard planes)
     */
    void clearAll();

    /**
     * @brief Clear only user-created datums, keep standard planes
     */
    void clearUserDatums();

    // === Visibility ===

    void setPlaneVisible(int id, bool visible);
    void setAxisVisible(int id, bool visible);
    void setAllPlanesVisible(bool visible);
    void setAllAxesVisible(bool visible);

    /**
     * @brief Set the display size of a plane
     * @param id Plane ID
     * @param size New display size in mm
     */
    void setPlaneDisplaySize(int id, double size);

    // === Persistence ===

    /**
     * @brief Serialize all datums to JSON
     */
    QJsonObject toJson() const;

    /**
     * @brief Load datums from JSON
     * @param json JSON object containing datum data
     * @return true if successful
     */
    bool fromJson(const QJsonObject& json);

signals:
    void planeCreated(int id);
    void planeRemoved(int id);
    void planeModified(int id);
    void axisCreated(int id);
    void axisRemoved(int id);
    void axisModified(int id);

private:
    int generatePlaneId();
    int generateAxisId();
    QString generatePlaneName(PlaneCreationMode mode);
    QString generateAxisName();

    // Find index in vector by ID
    int findPlaneIndex(int id) const;
    int findAxisIndex(int id) const;

    std::vector<DatumPlane> m_planes;
    std::vector<DatumAxis> m_axes;
    int m_nextPlaneId = 1;
    int m_nextAxisId = 1;
    int m_planeNameCounter = 1;
    int m_axisNameCounter = 1;
};
