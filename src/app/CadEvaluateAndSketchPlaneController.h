// src/app/CadEvaluateAndSketchPlaneController.h
// INS-SW-08: Hardware 3D Section View (CAD + Roll Cage + optional STL) & Mass Properties + 3D COM Marker.
#pragma once

#include "MassPropertiesSelectionOps.h"
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/MassPropertiesCalculator.h>

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>
#include <optional>
#include <vtkSmartPointer.h>

class vtkActor;
class vtkPlane;
class FusionShellController;
class ReferencePlaneVisualizer;
class SolidToolController;
class TubeFrameController;
class VTKViewerWidget;

namespace TubeCAD::AppShell {
class SectionView3DCapAndGizmo;
}

namespace TubeCAD::Model {
class PartDocument;
}

class CadEvaluateAndSketchPlaneController : public QObject {
    Q_OBJECT
public:
    explicit CadEvaluateAndSketchPlaneController(
        TubeCAD::Model::PartDocument* partDocument,
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        SolidToolController* solidController,
        TubeFrameController* tubeController,
        QObject* parent = nullptr);
    ~CadEvaluateAndSketchPlaneController() override;

public slots:
    void toggleSectionView3D(bool checked);
    void openMassPropertiesCard();
    void closeEvalCardIfActive();
    void reapplySectionClipIfActive();
    bool isSectionActive() const noexcept { return m_sectionActive; }
    void setBeforeOpenCardHook(std::function<void()> hook)
    {
        if (!m_beforeOpenCardHook) {
            m_beforeOpenCardHook = std::move(hook);
        } else if (hook) {
            auto prev = std::move(m_beforeOpenCardHook);
            m_beforeOpenCardHook = [prev = std::move(prev), next = std::move(hook)]() {
                prev();
                next();
            };
        }
    }
    void setReferencePlaneVisualizer(ReferencePlaneVisualizer* rpv);

signals:
    void statusMessage(const QString& message);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class ActiveEvalCard { None, Section3D, MassProps };

    void bindSection3DCard();
    void bindMassPropsCard();
    void onCardPropertyChanged(const QString& key, const QVariant& value);
    void onCardCommit();
    void onCardCancel();

    TubeCAD::Geometry::Plane resolveSectionPlane() const;
    void updateSectionActorsAndClip();
    void clearSectionClip();

    TubeCAD::Model::MassPropertiesReport computeCurrentMassReport() const;
    void updateComMarkerActor(const TubeCAD::Model::MassPropertiesReport& rep);
    void clearComMarkerActor();
    void setMassPickOverride(bool active);
    void refreshMassPropsCardUi();

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<SolidToolController> m_solidController;
    QPointer<TubeFrameController> m_tubeController;

    ActiveEvalCard m_activeCard = ActiveEvalCard::None;

    // 3D Section View state (B2-05d: Solid Cap + Drag/Rotate Gizmo + Pick Any B-Rep/Datum Face)
    bool m_sectionActive = false;
    int m_sectionPlaneIdx = 0; // 0=Front(XY), 1=Top(XZ), 2=Right(YZ), 3=Picked/Datum
    double m_sectionOffsetMm = 0.0;
    double m_sectionRotXDeg = 0.0;
    double m_sectionRotYDeg = 0.0;
    bool m_sectionShowCap = true;
    bool m_sectionFlip = false;
    bool m_sectionClipStl = false;
    std::optional<TubeCAD::Geometry::Plane> m_customPickedPlane;
    QString m_customPickedLabel;
    vtkSmartPointer<vtkPlane> m_vtkClipPlane;
    std::unique_ptr<TubeCAD::AppShell::SectionView3DCapAndGizmo> m_sectionCapGizmo;

    // Mass Properties state (B3-04e: per-body / per-tube selection + All Active default)
    TubeCAD::AppShell::MassPropertiesSelectionOps m_massSel;
    bool m_massPickOverrideActive = false;
    bool m_massPrevPickingEnabled = false;
    int m_materialPresetIdx = 0;
    double m_customDensityGCm3 = 7.85;
    bool m_includeRollCageTubes = true;
    bool m_copyReportOnOk = true;
    vtkSmartPointer<vtkActor> m_comSphereActor;
    vtkSmartPointer<vtkActor> m_comCrossActor;
    unsigned long m_renderStartObserverTag = 0;
    std::function<void()> m_beforeOpenCardHook;
};
