/**
 * @file SketchActiveToolIndicator.h
 * @brief SOLIDWORKS-style Sketch 2D active tool feedback: Ribbon :checked sync, toggle-off on re-click,
 *        custom HiDPI Pencil+Glyph QCursor, floating HUD tool pill, and Undo-backed Delete key handling
 */

#pragma once

#include <QCursor>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class FusionShellController;
class QEvent;
class QFrame;
class QLabel;
class QPushButton;
class QUndoStack;
class QWidget;
class SketchFabController;
class SketchFastAssistant;
class SketchInteractorStyle;
class SketchSessionController;

namespace TubeCAD::UI {
class WorkflowRibbonBar;
}

class SketchActiveToolIndicator : public QObject
{
    Q_OBJECT

public:
    explicit SketchActiveToolIndicator(
        QWidget* viewportWidget,
        TubeCAD::UI::WorkflowRibbonBar* ribbonBar,
        SketchInteractorStyle* sketchStyle,
        QObject* parent = nullptr);
    ~SketchActiveToolIndicator() override;

    // Implemented in SketchActiveToolBridge.cpp for full TubeCAD workbench integration
    void bindExtendedControllers(
        FusionShellController* fusionShell,
        SketchSessionController* sketchSession,
        SketchFastAssistant* fastAssistant,
        SketchFabController* fabController,
        QUndoStack* undoStack);

    void setExtraToolHooks(
        std::function<QString()> extraCmdResolver,
        std::function<void()> extraDeactivateFn,
        std::function<bool()> deleteWithUndoFn = {});

    void setInSketchMode(bool active);
    bool isInSketchMode() const noexcept { return m_inSketchMode; }

    QString activeCommandId() const { return m_activeCommandId; }
    QString resolveAuthoritativeCommandId() const;
    bool isHudPillVisible() const;
    QString hudPillText() const;

    void deactivateActiveTool();
    void syncUi();

    static bool shouldToggleOffOnRetrigger(const QString& currentActiveCmd, const QString& triggeredCmd);
    static QCursor buildSketchToolCursor(const QString& commandId);

signals:
    void statusMessage(const QString& message);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    static QString mapCommandToRibbonButtonId(const QString& commandId);
    static QString formatHudToolPrompt(const QString& commandId);
    void repositionHudPill();
    void installToggleableRibbonWrappers();

    QPointer<QWidget> m_viewport;
    QPointer<TubeCAD::UI::WorkflowRibbonBar> m_ribbon;
    SketchInteractorStyle* m_sketchStyle = nullptr;

    QPointer<FusionShellController> m_fusionShell;
    QPointer<SketchSessionController> m_sketchSession;
    QPointer<SketchFastAssistant> m_fastAssistant;
    QPointer<SketchFabController> m_fabController;
    QPointer<QUndoStack> m_undoStack;

    std::function<QString()> m_extraCmdResolver;
    std::function<void()> m_extraDeactivateFn;
    std::function<bool()> m_deleteWithUndoFn;
    std::function<void(const QString&, bool)> m_ribbonCheckedSyncFn;

    QPointer<QFrame> m_hudPill;
    QPointer<QLabel> m_pillLabel;
    QPointer<QPushButton> m_pillCloseBtn;

    bool m_inSketchMode = false;
    bool m_appliedCustomCursor = false;
    QString m_activeCommandId;
};
