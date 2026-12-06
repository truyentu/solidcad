/**
 * @file SolidWorksPayloadController.h
 * @brief Controller for SolidWorks tube payload import and straight-notched tube export
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class QWidget;
class RollCageProject;
class VTKViewerWidget;

class SolidWorksPayloadController : public QObject
{
    Q_OBJECT

public:
    SolidWorksPayloadController(QWidget* parentWidget,
                                VTKViewerWidget* vtkWidget,
                                RollCageProject* rollCageProject,
                                QObject* parent = nullptr);
    ~SolidWorksPayloadController() override = default;

    void setRollCageProject(RollCageProject* project);

public slots:
    void onImportSolidWorksTubePayload();
    void onExportSelectedStraightNotchedTube();
    void onExportAllStraightNotchedTubes();

signals:
    void statusMessage(const QString& message);
    void payloadImported(const QString& tubeName);

private:
    QPointer<QWidget> m_parentWidget;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<RollCageProject> m_rollCageProject;
};
