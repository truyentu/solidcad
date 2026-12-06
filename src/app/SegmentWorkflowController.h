/**
 * @file SegmentWorkflowController.h
 * @brief Controller for interactive tube line/arc/tangent-arc segment operations
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QUndoStack;
class QWidget;
class SegmentManager;
class TubeBuilder;
class TubePanelController;
class VTKViewerWidget;

class SegmentWorkflowController : public QObject
{
    Q_OBJECT

public:
    using CurrentFileProvider = std::function<QString()>;

    SegmentWorkflowController(QWidget* parentWidget,
                              VTKViewerWidget* vtkWidget,
                              SegmentManager* segmentManager,
                              TubeBuilder* tubeBuilder,
                              TubePanelController* tubePanel,
                              CurrentFileProvider currentFileProvider,
                              QObject* parent = nullptr);
    ~SegmentWorkflowController() override = default;

    void setUndoStack(QUndoStack* undoStack);
    void updateSegmentButtons();

public slots:
    void onSegmentModeChanged(int index);
    void onCreateLineSegment();
    void onCreateArcSegment();
    void onCreateTangentArc();
    void onDeleteSelectedPoint();
    void onClearAllSegments();
    void onExportSegmentsSTEP();

signals:
    void statusMessage(const QString& message);
    void segmentCreated(int index);

private:
    void bindPanelControls();
    void bindSegmentManagerSignals();

    QPointer<QWidget> m_parentWidget;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<SegmentManager> m_segmentManager;
    TubeBuilder* m_tubeBuilder = nullptr;
    QPointer<TubePanelController> m_tubePanel;
    QPointer<QUndoStack> m_undoStack;
    CurrentFileProvider m_currentFileProvider;
};
