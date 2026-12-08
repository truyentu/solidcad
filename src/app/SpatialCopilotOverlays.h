// src/app/SpatialCopilotOverlays.h
// Layer 4 Spatial Co-Pilot Non-Intrusive UI Widgets (L0..L3 Mode Strip, Ghost Banner, Ctrl+K ROI Palette).
#pragma once

#include <TubeCAD/Workspace/LocalIpcBridge.h>

#include <QFrame>
#include <QString>
#include <QWidget>
#include <vector>

#include <vector>

class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;

namespace TubeCAD {

enum class SilentHintKind {
    None = 0,
    SolveSpaceConflict,
    BoltSizeSuggestion,
    EarlyDfmWarning
};

struct SilentAssistHint {
    bool active = false;
    SilentHintKind kind = SilentHintKind::None;
    QString summaryText;
    QString actionLabel;
    int targetSketchId = -1;
    int targetConstraintId = -1;
    QString suggestedBoltSize;
};

/**
 * @brief Compact L0..L3 mode selector + L1 silent hint pill embedded inside Zone 5 GuidedPromptBar.
 */
class CopilotModeStripWidget : public QWidget {
    Q_OBJECT

public:
    explicit CopilotModeStripWidget(QWidget* parent = nullptr);

    void setLevel(Workspace::CopilotLevel level);
    void setSilentHint(const SilentAssistHint& hint);
    void applyTheme(bool darkSky);

signals:
    void levelSelected(TubeCAD::Workspace::CopilotLevel level);
    void ctrlKRequested();
    void silentHintActionClicked();

private:
    QToolButton* m_btnL0 = nullptr;
    QToolButton* m_btnL1 = nullptr;
    QToolButton* m_btnL2 = nullptr;
    QToolButton* m_btnL3 = nullptr;
    QToolButton* m_btnCtrlK = nullptr;
    QPushButton* m_hintBtn = nullptr;
    Workspace::CopilotLevel m_level = Workspace::CopilotLevel::L0_Offline;
    bool m_darkSky = false;
};

/**
 * @brief Floating bottom-center confirmation banner for L2/L3 3D Ghost Previews:
 *        [✦ Ghost Preview | ✓ DFM Verified]  [✓ Accept (Tab)] [✎ Tune in Card] [✕ Reject (Esc)]
 */
class CopilotGhostBannerWidget : public QFrame {
    Q_OBJECT

public:
    explicit CopilotGhostBannerWidget(QWidget* parent = nullptr);

    void setProposalSummary(const QString& intent,
                            bool dfmVerified,
                            double rewardTotal,
                            const QString& diagSummary,
                            bool canTuneInCard = true);
    void repositionInViewport(const QWidget* viewport);
    void applyTheme(bool darkSky);

signals:
    void acceptClicked();
    void tuneInCardClicked();
    void rejectClicked();

private:
    QLabel* m_titleLabel = nullptr;
    QLabel* m_dfmBadge = nullptr;
    QPushButton* m_acceptBtn = nullptr;
    QPushButton* m_tuneBtn = nullptr;
    QPushButton* m_rejectBtn = nullptr;
    bool m_dfmVerified = true;
    bool m_darkSky = false;
};

/**
 * @brief Floating top-center Ctrl+K Goal-Directed ROI Agent Palette (L3).
 */
class CopilotCtrlKPaletteWidget : public QFrame {
    Q_OBJECT

public:
    explicit CopilotCtrlKPaletteWidget(QWidget* parent = nullptr);
    ~CopilotCtrlKPaletteWidget() override;

    void setContextBadgeText(const QString& text);
    void setBusyState(bool busy, const QString& statusText);
    bool isBusy() const noexcept { return m_busy; }
    QString promptText() const;
    void setPromptText(const QString& text);
    QString selectedModelSpec() const;
    bool selectModelSpec(const QString& modelSpec);
    void focusPromptInput();
    void repositionInViewport(const QWidget* viewport);
    void applyTheme(bool darkSky);

signals:
    void submitPromptRequested(const QString& prompt, const QString& modelSpec);
    void cancelRequested();
    void closeRequested();

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QLabel* m_headerLabel = nullptr;
    QLabel* m_contextChip = nullptr;
    QComboBox* m_modelCombo = nullptr;
    QToolButton* m_closeBtn = nullptr;
    QLineEdit* m_promptEdit = nullptr;
    QPushButton* m_runBtn = nullptr;
    std::vector<QPushButton*> m_presetBtns;
    QLabel* m_statusLabel = nullptr;
    bool m_busy = false;
    bool m_darkSky = false;
    bool m_hidDfmHud = false;
    bool m_siblingFilterInstalled = false;
    bool m_repositioning = false;
};

} // namespace TubeCAD
