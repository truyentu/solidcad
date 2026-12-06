// src/app/SketchModifyCanvasDriver.h
// Layer 4 Direct Canvas Pick + Live Yellow Preview for Fillet 2D, Chamfer 2D, Mirror 2D & Pattern 2D (Skip dots).
#pragma once

#include <Eigen/Core>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>

#include <functional>
#include <set>
#include <utility>
#include <vector>

class FusionShellController;
class SketchFabController;
class SketchVisualizer;
class VTKViewerWidget;

namespace TubeCAD::Model {
class Sketch;
}

class SketchModifyCanvasDriver : public QObject
{
    Q_OBJECT

public:
    using ActiveSketchProvider = std::function<TubeCAD::Model::Sketch*()>;

    struct SkipDotHandle {
        int flatIndex = 0;
        Eigen::Vector2d pos2D{0.0, 0.0};
        QPointF screenPos;
        bool skipped = false;
    };

    SketchModifyCanvasDriver(VTKViewerWidget* vtkWidget,
                             FusionShellController* fusionShell,
                             SketchFabController* sketchFab,
                             SketchVisualizer* visualizer,
                             ActiveSketchProvider sketchProvider,
                             QObject* parent = nullptr);
    ~SketchModifyCanvasDriver() override;

    void applyTheme(bool dark);
    void refreshPreview();

    // Headless-testable helpers for direct canvas picking & skip toggling
    static std::vector<std::pair<int, int>> findAllLineCorners(const TubeCAD::Model::Sketch& sk);
    static int findCornerNear2D(const TubeCAD::Model::Sketch& sk,
                                const std::vector<std::pair<int, int>>& corners,
                                const Eigen::Vector2d& pt2D,
                                double tolMm,
                                Eigen::Vector2d* outVertex = nullptr);
    static QString formatSkippedSet(const std::set<int>& skipped);
    static std::set<int> toggleSkipInstance(const std::set<int>& current, int flatIndex);

signals:
    void statusMessage(const QString& message);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class ModifyPreviewOverlay;

    bool isManagedCommand(const QString& cmdId) const;
    bool sketch2DToQt(const Eigen::Vector2d& pt2D, QPointF& outQt) const;
    bool qtToSketch2D(const QPointF& qtPos, Eigen::Vector2d& out2D) const;
    void buildFilletChamferPreview(const TubeCAD::Model::Sketch& sk);
    void buildMirrorPreview(const TubeCAD::Model::Sketch& sk);
    void buildPatternPreview(const TubeCAD::Model::Sketch& sk);
    void appendYellowPoly(std::vector<QPointF> poly);
    void appendVirtualSharp(const QPointF& pt);
    void syncSkipDotsToOverlay();
    void syncCardValidation();

    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<SketchFabController> m_sketchFab;
    QPointer<SketchVisualizer> m_visualizer;
    ActiveSketchProvider m_sketchProvider;

    ModifyPreviewOverlay* m_overlay = nullptr;
    bool m_darkTheme = false;
    std::vector<SkipDotHandle> m_skipDots;
};
