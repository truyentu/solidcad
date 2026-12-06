// src/app/UnifiedShopExportController.h
// Unified Stage B-4 Shop Export & Cut-List BOM controller reading TubeFrameAssembly + PartDocument.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class FusionShellController;
class MainWindow;
class ProjectPersistenceController;
class RollCageProject;
class SolidWorksPayloadController;
class TubeFrameController;
class TubePanelController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::AppShell {

class UnifiedShopExportController : public QObject {
    Q_OBJECT

public:
    struct Deps {
        QPointer<MainWindow> mainWindow;
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<FusionShellController> fusionShell;
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<TubeFrameController> tubeFrameController;
        QPointer<ProjectPersistenceController> persistenceController;
        QPointer<TubePanelController> tubePanelController;
        QPointer<SolidWorksPayloadController> solidWorksController;
        RollCageProject* rollCageProject = nullptr;
        std::function<void(const QString&)> statusCallback;
    };

    explicit UnifiedShopExportController(Deps deps, QObject* parent = nullptr);
    ~UnifiedShopExportController() override = default;

    void openCutListBomDialog();
    bool exportCutListCsv(double densityGCm3 = 7.85);
    bool exportFabricationPack(double densityGCm3 = 7.85);
    bool exportUnifiedPartStep();
    bool exportUnifiedFlatPlateDxf();
    bool exportTubeStepUnified();
    bool exportTubeLraUnified();
    bool exportSelectedStraightTubeUnified();
    bool exportAllStraightTubesUnified();

    void setSelectedTubeMemberId(int memberId) noexcept { m_selectedTubeMemberId = memberId; }

private:
    QString resolveExportStem() const;
    void emitStatus(const QString& msg) const;

    Deps m_deps;
    int m_selectedTubeMemberId = -1;
};

} // namespace TubeCAD::AppShell
