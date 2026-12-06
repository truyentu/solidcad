/**
 * @file DatumPointOverlay.h
 * @brief VTK 3D Datum Point overlay + SolidWorks Orange/Cyan-Blue hover & selection glow for Datum Points & Axes
 */

#pragma once

#include <Eigen/Core>

#include <QMap>
#include <QObject>
#include <QString>

#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkProp.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

#include <vector>

class DatumManager;

struct DatumPointItem {
    int id = -1;
    QString name;
    Eigen::Vector3d position = Eigen::Vector3d::Zero();
    bool isVisible = true;
};

struct DatumDraftPreviewPoint {
    QString label;
    Eigen::Vector3d position = Eigen::Vector3d::Zero();
    bool isResult = false;
};

struct DatumDraftPreviewSegment {
    Eigen::Vector3d start = Eigen::Vector3d::Zero();
    Eigen::Vector3d end = Eigen::Vector3d::Zero();
    QString label;
    bool isConstruction = false;
};

class DatumPointOverlay : public QObject
{
    Q_OBJECT

public:
    explicit DatumPointOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~DatumPointOverlay() override;

    void setDatumManager(DatumManager* manager) { m_datumManager = manager; }

    int addPoint(const QString& name, const Eigen::Vector3d& position);
    bool removePoint(int id);
    void clearPoints();
    void setPointVisible(int id, bool visible);
    const DatumPointItem* point(int id) const;
    std::vector<DatumPointItem> points() const;

    // SolidWorks Hover (Orange) & Selection (Cyan-Blue) for Datum Points
    void setHoveredPoint(int id);
    void setSelectedPoint(int id);
    int hoveredPointId() const { return m_hoveredPointId; }
    int selectedPointId() const { return m_selectedPointId; }

    // SolidWorks Hover (Orange) & Selection (Cyan-Blue) Glow Overlay for Datum Axes / Lines
    void setHoveredAxis(int axisId);
    void setSelectedAxis(int axisId);
    int hoveredAxisId() const { return m_hoveredAxisId; }
    int selectedAxisId() const { return m_selectedAxisId; }
    void clearAllHighlights();

    // Screen-space picking (works cleanly even on thin lines and over STL)
    int findPointAtScreenPos(int screenX, int screenY, double tolerancePx = 14.0) const;
    int findPointNearWorldRay(const Eigen::Vector3d& rayOrigin,
                              const Eigen::Vector3d& rayDir,
                              double tolerancePx = 18.0) const;
    int findAxisAtScreenPos(int screenX, int screenY, double tolerancePx = 12.0) const;
    int findAxisNearWorldRay(const Eigen::Vector3d& rayOrigin,
                             const Eigen::Vector3d& rayDir,
                             double tolerancePx = 15.0) const;

    // Live 3D draft preview while creating Datum Point / Datum Line (shown immediately on pick, before OK)
    void setDraftPreview(const std::vector<DatumDraftPreviewPoint>& pts,
                         const std::vector<DatumDraftPreviewSegment>& segs);
    void clearDraftPreview();

signals:
    void pointSelectionChanged(int pointId);
    void axisSelectionChanged(int axisId);

private:
    struct PointVisual {
        DatumPointItem data;
        vtkSmartPointer<vtkActor> sphereActor;
        vtkSmartPointer<vtkActor> crossActor;
        vtkSmartPointer<vtkBillboardTextActor3D> labelActor;
    };

    void applyPointStyle(int id);
    void updatePointVisibility(int id);
    void rebuildAxisGlowActor(int axisId, bool isSelected);
    void removeDraftActors();
    void removeAllActors();
    void render();

    vtkWeakPointer<vtkRenderer> m_renderer;
    DatumManager* m_datumManager = nullptr;

    QMap<int, PointVisual> m_points;
    int m_nextPointId = 1;
    int m_hoveredPointId = -1;
    int m_selectedPointId = -1;

    int m_hoveredAxisId = -1;
    int m_selectedAxisId = -1;
    vtkSmartPointer<vtkActor> m_hoverAxisActor;
    vtkSmartPointer<vtkActor> m_selectedAxisActor;
    vtkSmartPointer<vtkBillboardTextActor3D> m_axisLabelActor;
    std::vector<vtkSmartPointer<vtkProp>> m_draftActors;
};
