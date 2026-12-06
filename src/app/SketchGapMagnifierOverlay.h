// src/app/SketchGapMagnifierOverlay.h
// Layer 4 subtle open-endpoint dots while sketching + red Gap Magnifier rings & 1-Click Close Gaps pill.
#pragma once

#include <TubeCAD/Model/Sketch/SketchGapDiagnostics.h>

#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>

#include <functional>
#include <vector>

class QFrame;
class QLabel;
class QPushButton;
class QWidget;
class vtkRenderer;

namespace TubeCAD::Model {
class Sketch;
}

class SketchGapMagnifierOverlay : public QObject
{
    Q_OBJECT

public:
    using ActiveSketchProvider = std::function<TubeCAD::Model::Sketch*()>;
    using RendererProvider = std::function<vtkRenderer*()>;

    explicit SketchGapMagnifierOverlay(QWidget* viewportHost,
                                       RendererProvider rendererProvider,
                                       ActiveSketchProvider sketchProvider,
                                       QObject* parent = nullptr);
    ~SketchGapMagnifierOverlay() override;

    void applyTheme(bool dark);
    void refreshPassiveDots();
    void showMagnifierAlert(const TubeCAD::Model::GapDiagnosticReport& report,
                            const QString& pendingFeatureLabel = QString());
    void dismissMagnifierAlert();
    bool isMagnifierActive() const noexcept { return m_magnifierActive; }
    void clearAll();

signals:
    void closeGapsRequested();
    void dismissed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class PaintOverlay;

    bool project2DToQt(double u, double v, QPointF& outQt) const;
    void repositionActionPill();
    void rebuildProjectedMarkers();

    QPointer<QWidget> m_viewportHost;
    RendererProvider m_rendererProvider;
    ActiveSketchProvider m_sketchProvider;

    PaintOverlay* m_overlay = nullptr;
    QFrame* m_actionPill = nullptr;
    QLabel* m_pillLabel = nullptr;
    QPushButton* m_closeBtn = nullptr;
    QPushButton* m_dismissBtn = nullptr;

    TubeCAD::Model::GapDiagnosticReport m_lastReport;
    bool m_darkTheme = false;
    bool m_magnifierActive = false;
    QString m_pendingLabel;
};
