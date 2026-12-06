/**
 * @file DatumVisualizer.h
 * @brief VTK visualization for datum planes and axes
 *
 * Renders datum geometry as semi-transparent rectangles (planes)
 * and lines (axes) in the VTK viewer.
 */

#pragma once

#include <QObject>
#include <QMap>

#include <vtkSmartPointer.h>
#include <vtkActor.h>
#include <vtkRenderer.h>

class DatumManager;
struct DatumPlane;
struct DatumAxis;

class DatumVisualizer : public QObject
{
    Q_OBJECT

public:
    explicit DatumVisualizer(vtkRenderer* renderer, QObject* parent = nullptr);
    ~DatumVisualizer() override;

    /**
     * @brief Set the datum manager to visualize
     */
    void setDatumManager(DatumManager* manager);

    /**
     * @brief Get the current datum manager
     */
    DatumManager* datumManager() const { return m_datumManager; }

    // === Update ===

    /**
     * @brief Update visualization for a specific plane
     */
    void updatePlane(int id);

    /**
     * @brief Update visualization for a specific axis
     */
    void updateAxis(int id);

    /**
     * @brief Update all plane and axis visualizations
     */
    void updateAll();

    /**
     * @brief Remove all actors from renderer
     */
    void clearAll();

    // === Visibility ===

    void setPlaneVisible(int id, bool visible);
    void setAxisVisible(int id, bool visible);
    void showAllPlanes();
    void hideAllPlanes();
    void showAllAxes();
    void hideAllAxes();

    // === Selection/Highlight ===

    /**
     * @brief Highlight a plane (change color/opacity to indicate selection)
     */
    void highlightPlane(int id);

    /**
     * @brief Highlight an axis
     */
    void highlightAxis(int id);

    /**
     * @brief Clear all highlights
     */
    void clearHighlight();

    // === Picking ===

    /**
     * @brief Find which plane was picked by actor
     * @param actor The actor that was picked
     * @return Plane ID or -1 if not a plane
     */
    int findPlaneByActor(vtkActor* actor) const;

    /**
     * @brief Find which axis was picked by actor
     * @param actor The actor that was picked
     * @return Axis ID or -1 if not an axis
     */
    int findAxisByActor(vtkActor* actor) const;

    /**
     * @brief Check if actor is a resize handle
     * @param actor The actor to check
     * @param outPlaneId [out] Plane ID if it's a handle
     * @param outHandleIndex [out] Handle index (0=+X, 1=-X, 2=+Y, 3=-Y)
     * @return true if actor is a resize handle
     */
    bool isResizeHandle(vtkActor* actor, int& outPlaneId, int& outHandleIndex) const;

    // === Resize Handles ===

    /**
     * @brief Show resize handles for a plane (4 arrows at edges)
     */
    void showResizeHandles(int planeId);

    /**
     * @brief Hide resize handles
     */
    void hideResizeHandles();

    /**
     * @brief Check if resize handles are currently shown
     */
    bool areResizeHandlesVisible() const { return m_resizeHandlesPlaneId >= 0; }

    /**
     * @brief Get plane ID with active resize handles
     */
    int resizeHandlesPlaneId() const { return m_resizeHandlesPlaneId; }

    // === Display Settings ===

    void setDefaultPlaneSize(double size) { m_defaultPlaneSize = size; }
    void setDefaultAxisLength(double length) { m_defaultAxisLength = length; }

    // === Preview ===

    /**
     * @brief Show a preview plane from 3 points (semi-transparent, dashed)
     */
    void showPreviewPlane(double x1, double y1, double z1,
                          double x2, double y2, double z2,
                          double x3, double y3, double z3);

    /**
     * @brief Hide the preview plane
     */
    void hidePreviewPlane();

    /**
     * @brief Check if preview is currently shown
     */
    bool isPreviewVisible() const;

    // === Picked Points Visualization ===

    /**
     * @brief Show picked points as spheres during creation mode
     * @param points Vector of picked point coordinates
     */
    void showPickedPoints(const std::vector<std::array<double, 3>>& points);

    /**
     * @brief Update a single picked point position (for drag)
     * @param index Point index
     * @param x, y, z New position
     */
    void updatePickedPoint(int index, double x, double y, double z);

    /**
     * @brief Hide all picked points
     */
    void hidePickedPoints();

    /**
     * @brief Find picked point by actor
     * @param actor The actor that was picked
     * @return Point index or -1 if not a picked point
     */
    int findPickedPointByActor(vtkActor* actor) const;

    /**
     * @brief Find picked point by screen position (for click detection)
     * @param screenX, screenY Screen coordinates
     * @param tolerance Tolerance in pixels
     * @return Point index or -1 if no point found
     */
    int findPickedPointAtScreenPos(int screenX, int screenY, double tolerance = 15.0) const;

    /**
     * @brief Get picked point position by index
     * @param index Point index
     * @param x, y, z Output position
     * @return true if successful
     */
    bool getPickedPointPosition(int index, double& x, double& y, double& z) const;

    /**
     * @brief Get number of visible picked points
     */
    int pickedPointCount() const { return static_cast<int>(m_pickedPointActors.size()); }

private slots:
    void onPlaneCreated(int id);
    void onPlaneRemoved(int id);
    void onPlaneModified(int id);
    void onAxisCreated(int id);
    void onAxisRemoved(int id);
    void onAxisModified(int id);

private:
    /**
     * @brief Create VTK actor for a plane
     */
    vtkSmartPointer<vtkActor> createPlaneActor(const DatumPlane& plane);

    /**
     * @brief Create VTK actor for an axis
     */
    vtkSmartPointer<vtkActor> createAxisActor(const DatumAxis& axis);

    /**
     * @brief Remove plane actor from renderer
     */
    void removePlaneActor(int id);

    /**
     * @brief Remove axis actor from renderer
     */
    void removeAxisActor(int id);

    /**
     * @brief Apply visual state to plane actor
     */
    void applyPlaneVisualState(int id, bool highlighted = false);

    /**
     * @brief Render the scene
     */
    void render();

    /**
     * @brief Create resize handle actors for a plane
     */
    void createResizeHandles(int planeId);

    /**
     * @brief Remove resize handle actors
     */
    void removeResizeHandles();

    vtkRenderer* m_renderer = nullptr;
    DatumManager* m_datumManager = nullptr;

    // Actor maps
    QMap<int, vtkSmartPointer<vtkActor>> m_planeActors;
    QMap<int, vtkSmartPointer<vtkActor>> m_axisActors;

    // Resize handles (4 arrows per plane)
    struct ResizeHandle {
        vtkSmartPointer<vtkActor> actor;
        int planeId;
        int handleIndex;  // 0=+X, 1=-X, 2=+Y, 3=-Y
    };
    std::vector<ResizeHandle> m_resizeHandles;
    int m_resizeHandlesPlaneId = -1;

    // Highlight state
    int m_highlightedPlaneId = -1;
    int m_highlightedAxisId = -1;

    // Default sizes
    double m_defaultPlaneSize = 200.0;  // mm
    double m_defaultAxisLength = 300.0; // mm

    // Preview plane actor
    vtkSmartPointer<vtkActor> m_previewActor;

    // Picked points actors (for creation mode)
    std::vector<vtkSmartPointer<vtkActor>> m_pickedPointActors;
    double m_pickedPointRadius = 1.5;  // mm (30% of original 5.0)
};
