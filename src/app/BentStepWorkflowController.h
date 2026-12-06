/**
 * @file BentStepWorkflowController.h
 * @brief Controller for bent STEP tube import, unfolding preview, export, and STEP-only conversion
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <core/export/StraightSurfaceService.h>
#include <core/tube/TubeReferenceTypes.h>
#include <core/tube/YbcCalculator.h>

#include <memory>
#include <vector>

class QAction;
class QDockWidget;
class QThread;
class QWidget;
class TubeFeatureListPanel;
class VTKViewerWidget;

namespace TubeCAD::App {
class TubeConversionSession;
}

class BentStepWorkflowController : public QObject
{
    Q_OBJECT

public:
    BentStepWorkflowController(QWidget* parentWidget,
                               VTKViewerWidget* vtkWidget,
                               QDockWidget* tubeFeatureListDock,
                               TubeFeatureListPanel* tubeFeatureListPanel,
                               QObject* parent = nullptr);
    ~BentStepWorkflowController() override;

    void setExportActions(QAction* straightAction,
                          QAction* ybcAction,
                          QAction* reportAction);
    void setFeatureListWidgets(QDockWidget* dock, TubeFeatureListPanel* panel);

public slots:
    void onImportBentStep();
    void onConvertBentToStraight();
    void onExportBentStraightSurface();
    void onExportBentYbc();
    void onExportBentReport();
    void onConvertStepOnlyTube();

signals:
    void statusMessage(const QString& message);
    void bentStepImported(const QString& fileName);
    void bentStepConverted(const QString& summary);

private:
    QString chooseSafeExportPath(const QString& title,
                                 const QString& filter,
                                 const QString& selfOverwriteWarning) const;
    void setExportActionsEnabled(bool straightEnabled, bool ybcEnabled, bool reportEnabled);
    void startTrackedWorker(QThread* worker);

    QPointer<QWidget> m_parentWidget;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<QDockWidget> m_tubeFeatureListDock;
    QPointer<TubeFeatureListPanel> m_tubeFeatureListPanel;

    QPointer<QAction> m_exportBentStraightAction;
    QPointer<QAction> m_exportBentYbcAction;
    QPointer<QAction> m_exportBentReportAction;

    std::vector<QPointer<QThread>> m_activeWorkers;
    std::unique_ptr<TubeCAD::App::TubeConversionSession> m_tubeSession;
    TubeCAD::Export::StraightSurfaceOutput m_bentStraightOutput;
    TubeCAD::Tube::TubeDatum m_bentDatum;
    TubeCAD::Tube::YbcResult m_bentYbc;
    double m_bentOuterRadiusMm = 0.0;
    QString m_bentInputStepPath;
    QString m_bentSourceFingerprint;
    int m_bentExportRevision = -1;
};
