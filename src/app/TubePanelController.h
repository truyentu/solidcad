/**
 * @file TubePanelController.h
 * @brief Controller for the legacy single-tube builder & auto centerline extraction panel
 */

#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QListWidget>
#include <QObject>
#include <QPointer>
#include <QPushButton>
#include <QString>

class CenterlineExtractor;
class QProgressBar;
class QWidget;
class SegmentManager;
class StlLoader;
class TubeBuilder;
class VTKViewerWidget;
struct ExtractionResult;

class TubePanelController : public QObject
{
    Q_OBJECT

public:
    TubePanelController(QWidget* parentWidget,
                        VTKViewerWidget* vtkWidget,
                        StlLoader* stlLoader,
                        TubeBuilder* tubeBuilder,
                        CenterlineExtractor* centerlineExtractor,
                        SegmentManager* segmentManager,
                        QProgressBar* progressBar,
                        QObject* parent = nullptr);
    ~TubePanelController() override;

    QDockWidget* dockWidget() const { return m_tubePanelDock; }
    double outerDiameter() const;
    double bendRadius() const;
    void setOuterDiameter(double diameterMm);
    void setBendRadius(double bendRadiusMm);
    void setAutoExtractEnabled(bool enabled);
    void setTransparentMeshChecked(bool checked);
    void setDragModeChecked(bool checked);

    // Accessors for SegmentWorkflowController binding
    QComboBox* segmentModeCombo() const { return m_segmentModeCombo; }
    QPushButton* createLineButton() const { return m_createLineBtn; }
    QPushButton* createArcButton() const { return m_createArcBtn; }
    QPushButton* createTangentArcButton() const { return m_createTangentArcBtn; }
    QPushButton* deletePointButton() const { return m_deletePointBtn; }
    QPushButton* clearSegmentsButton() const { return m_clearSegmentsBtn; }
    QPushButton* exportSegmentsButton() const { return m_exportSegmentsBtn; }

public slots:
    void addPIPoint(double x, double y, double z);
    void addCenterlinePoint(double x, double y, double z,
                            double axisX, double axisY, double axisZ,
                            double radius);
    void onRemovePIPoint();
    void onClearPIPoints();
    void onBuildTube();
    void onAutoExtractCenterline();
    void onExtractionProgress(int percent, const QString& stage);
    void onExtractionComplete(const ExtractionResult& result);
    void onExportSTEP();
    void onExportLRA();
    void updatePIPointList();

signals:
    void statusMessage(const QString& message);
    void tubeBuilt(const QString& label);
    void centerlineExtracted(int pointCount, int bendCount);

private:
    void buildDockPanel();

    QPointer<QWidget> m_parentWidget;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<StlLoader> m_stlLoader;
    TubeBuilder* m_tubeBuilder = nullptr;
    QPointer<CenterlineExtractor> m_centerlineExtractor;
    QPointer<SegmentManager> m_segmentManager;
    QPointer<QProgressBar> m_progressBar;

    QPointer<QDockWidget> m_tubePanelDock;
    QPointer<QListWidget> m_piPointList;
    QPointer<QDoubleSpinBox> m_diameterSpin;
    QPointer<QDoubleSpinBox> m_bendRadiusSpin;
    QPointer<QPushButton> m_autoExtractBtn;
    QPointer<QPushButton> m_buildButton;
    QPointer<QPushButton> m_exportStepBtn;
    QPointer<QPushButton> m_exportLraBtn;

    QPointer<QComboBox> m_segmentModeCombo;
    QPointer<QPushButton> m_createLineBtn;
    QPointer<QPushButton> m_createArcBtn;
    QPointer<QPushButton> m_createTangentArcBtn;
    QPointer<QPushButton> m_deletePointBtn;
    QPointer<QPushButton> m_clearSegmentsBtn;
    QPointer<QPushButton> m_exportSegmentsBtn;
    QPointer<QCheckBox> m_transparentMeshCheck;
    QPointer<QCheckBox> m_dragModeCheck;
};
