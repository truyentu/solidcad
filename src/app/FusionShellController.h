/**
 * @file FusionShellController.h
 * @brief Autodesk Fusion 360 5-Zone UI Shell coordinator for TubeCAD MainWindow
 */

#pragma once

#include <QDockWidget>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QEvent;
class QMainWindow;
class QWidget;
class VTKViewerWidget;

#ifdef TUBECAD_HAS_FUSION_SHELL
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#endif

class FusionShellController : public QObject
{
    Q_OBJECT

public:
    explicit FusionShellController(QMainWindow* mainWindow,
                                   VTKViewerWidget* vtkWidget,
                                   QObject* parent = nullptr);
    ~FusionShellController() override = default;

    QWidget* buildCentralFiveZoneContainer();
    QDockWidget* buildSceneBrowserDock();
    void registerCommand(const QString& commandId, std::function<void(bool)> handler);
    bool triggerCommand(const QString& commandId);
    bool invokeCommand(const QString& commandId, bool checked);
    void populateDefaultWorkflowTabs();

    void applyDefaultTheme();
    void toggleTheme();
    QString currentThemeDisplayName() const;

    void setSketchModeActive(bool active);
    void setModeBadge(const QString& text, bool sketchAccent = false);
    void setPromptText(const QString& text);
    void setPolygonStatus(const QString& text);
    void setRibbonActionChecked(const QString& commandId, bool checked);
    void setStlOpacityUi(double opacity01);
    void showFloatingCommandCard();
    void hideFloatingCommandCard();
    static QString formatCompactTriangleCount(qint64 count);

    void recordScanLoaded(const QString& fileName,
                          qint64 rawTriangles,
                          qint64 displayTriangles = 0,
                          bool decimated = false);
    void recordSketchAdded(int sketchId, const QString& name);
    void recordSketchRemoved(int sketchId);
    void recordFeatureAdded(int featureId, const QString& name);
    void recordFeatureRemoved(int featureId);
    void recordTubeAdded(const QString& id, const QString& label);
    void recordBentStepLoaded(const QString& fileName);

#ifdef TUBECAD_HAS_FUSION_SHELL
    TubeCAD::UI::WorkflowRibbonBar* ribbonBar() const { return m_workflowRibbon; }
    TubeCAD::UI::SceneBrowserPanel* sceneBrowser() const { return m_sceneBrowser; }
    TubeCAD::UI::ViewportHudOverlay* viewportHud() const { return m_viewportHud; }
    TubeCAD::UI::FloatingCommandCard* floatingCommandCard() const { return m_floatingCommandCard; }
    TubeCAD::UI::ParametricTimelineBar* timelineBar() const { return m_timelineBar; }
    QDockWidget* sceneBrowserDock() const { return m_sceneBrowserDock; }
#endif

signals:
    void statusMessage(const QString& message);
    void finishSketchRequested();
    void themeDisplayUpdated(const QString& themeName);
    void stlTransparencySynced(bool transparent);
    void datumPlanesVisibilityRequested(bool visible);
    void referencePlanesVisibilityRequested(bool visible);
    void datumItemVisibilityRequested(const QString& browserId, bool visible);
    void sketchVisibilityRequested(int sketchId, bool visible);
    void featureShapeVisibilityRequested(bool visible);
    void solidBodyVisibilityChanged(int bodyId, bool visible);
    void cropBoxToggledRequested(bool enabled);
    void liveSliceToggledRequested(bool enabled);
    void autoClipToggledRequested(bool enabled);
    void measurePickRequested();
    void sketchModeUiChanged(bool active);
    void promptTextChanged(const QString& text);
    void polygonStatusChanged(const QString& text);
    void ribbonActionCheckedChanged(const QString& commandId, bool checked);
    void stlOpacityUiChanged(double opacity01);
    void viewportResized(const QRect& rect);
    void sceneBrowserDataChanged();
    void commandInvoked(const QString& commandId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void repositionViewportOverlays();
    void applyViewportBackgroundForTheme();
    void wireViewportHudSignals();
    void wireSceneBrowserSignals();
#ifdef TUBECAD_HAS_FUSION_SHELL
    void addBrowserAndTimelineItem(TubeCAD::UI::SceneBrowserPanel::Category category,
                                   const QString& id,
                                   const QString& browserLabel,
                                   const QString& timelineLabel,
                                   const QString& iconName,
                                   bool locked = false);
#endif

    QPointer<QMainWindow> m_mainWindow;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QHash<QString, std::function<void(bool)>> m_commandHandlers;

#ifdef TUBECAD_HAS_FUSION_SHELL
    TubeCAD::UI::ThemeManager* m_themeManager = nullptr;
    QPointer<TubeCAD::UI::WorkflowRibbonBar> m_workflowRibbon;
    QPointer<TubeCAD::UI::SceneBrowserPanel> m_sceneBrowser;
    QPointer<QDockWidget> m_sceneBrowserDock;
    QPointer<TubeCAD::UI::ViewportHudOverlay> m_viewportHud;
    QPointer<TubeCAD::UI::FloatingCommandCard> m_floatingCommandCard;
    QPointer<TubeCAD::UI::ParametricTimelineBar> m_timelineBar;
    bool m_repositioningOverlays = false;
#endif
};
