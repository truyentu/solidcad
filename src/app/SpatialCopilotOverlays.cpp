// src/app/SpatialCopilotOverlays.cpp
// Layer 4 Spatial Co-Pilot Non-Intrusive UI Widgets (Photo Booth & Dark Sky themed, 5-Zone compliant).
#include "SpatialCopilotOverlays.h"

#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace TubeCAD {

// ============================================================================
// CopilotModeStripWidget
// ============================================================================

CopilotModeStripWidget::CopilotModeStripWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("CopilotModeStripWidget"));
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(3);

    m_hintBtn = new QPushButton(this);
    m_hintBtn->setObjectName(QStringLiteral("CopilotSilentHintBtn"));
    m_hintBtn->setCursor(Qt::PointingHandCursor);
    m_hintBtn->setFixedHeight(20);
    m_hintBtn->hide();
    connect(m_hintBtn, &QPushButton::clicked, this, &CopilotModeStripWidget::silentHintActionClicked);
    lay->addWidget(m_hintBtn);

    auto makeModeBtn = [&](const QString& objName, const QString& text, const QString& tip, Workspace::CopilotLevel lv) {
        auto* b = new QToolButton(this);
        b->setObjectName(objName);
        b->setText(text);
        b->setToolTip(tip);
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setFixedHeight(20);
        connect(b, &QToolButton::clicked, this, [this, lv]() {
            setLevel(lv);
            emit levelSelected(lv);
        });
        lay->addWidget(b);
        return b;
    };

    m_btnL0 = makeModeBtn(QStringLiteral("CopilotBtnL0"), QStringLiteral("L0 Off"),
                          QStringLiteral("L0 Offline (Default): 0 MB sidecar, 0 IPC pipe, 0 network"),
                          Workspace::CopilotLevel::L0_Offline);
    m_btnL1 = makeModeBtn(QStringLiteral("CopilotBtnL1"), QStringLiteral("L1 Assist"),
                          QStringLiteral("L1 Silent Assistant: 1-click SolveSpace fix, STL M-bolt advisor & early DFM"),
                          Workspace::CopilotLevel::L1_SilentAssist);
    m_btnL2 = makeModeBtn(QStringLiteral("CopilotBtnL2"), QStringLiteral("L2 Ghost"),
                          QStringLiteral("L2 Ghost Auto-Complete: Local IPC + 3D Ghost Preview (Tab to Accept, Esc to Reject)"),
                          Workspace::CopilotLevel::L2_GhostAutoComplete);
    m_btnL3 = makeModeBtn(QStringLiteral("CopilotBtnL3"), QStringLiteral("L3 Agent"),
                          QStringLiteral("L3 Goal-Directed ROI Agent: Ctrl+K Sidecar VerifierLoop + CADCodeVerify"),
                          Workspace::CopilotLevel::L3_GoalAgent);

    m_btnCtrlK = new QToolButton(this);
    m_btnCtrlK->setObjectName(QStringLiteral("CopilotBtnCtrlK"));
    m_btnCtrlK->setText(QStringLiteral("✦ Ctrl+K"));
    m_btnCtrlK->setToolTip(QStringLiteral("Open Spatial Co-Pilot Goal Palette (Ctrl+K)"));
    m_btnCtrlK->setCursor(Qt::PointingHandCursor);
    m_btnCtrlK->setFixedHeight(20);
    connect(m_btnCtrlK, &QToolButton::clicked, this, &CopilotModeStripWidget::ctrlKRequested);
    lay->addWidget(m_btnCtrlK);

    setLevel(Workspace::CopilotLevel::L0_Offline);
    applyTheme(false);
}

void CopilotModeStripWidget::setLevel(Workspace::CopilotLevel level)
{
    m_level = level;
    const QSignalBlocker b0(m_btnL0), b1(m_btnL1), b2(m_btnL2), b3(m_btnL3);
    m_btnL0->setChecked(level == Workspace::CopilotLevel::L0_Offline);
    m_btnL1->setChecked(level == Workspace::CopilotLevel::L1_SilentAssist);
    m_btnL2->setChecked(level == Workspace::CopilotLevel::L2_GhostAutoComplete);
    m_btnL3->setChecked(level == Workspace::CopilotLevel::L3_GoalAgent);
}

void CopilotModeStripWidget::setSilentHint(const SilentAssistHint& hint)
{
    if (!m_hintBtn) return;
    if (!hint.active || hint.summaryText.isEmpty()) {
        m_hintBtn->hide();
        return;
    }
    const QString label = hint.actionLabel.isEmpty()
        ? hint.summaryText
        : QStringLiteral("%1  [%2]").arg(hint.summaryText, hint.actionLabel);
    m_hintBtn->setText(label);
    m_hintBtn->setToolTip(hint.summaryText);
    m_hintBtn->show();
}

void CopilotModeStripWidget::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    const QString bg = darkSky ? QStringLiteral("#1e293b") : QStringLiteral("#e2e8f0");
    const QString fg = darkSky ? QStringLiteral("#cbd5e1") : QStringLiteral("#334155");
    const QString bdr = darkSky ? QStringLiteral("#334155") : QStringLiteral("#cbd5e1");
    const QString chkBg = darkSky ? QStringLiteral("#0284c7") : QStringLiteral("#0369a1");
    setStyleSheet(QStringLiteral(
        "QToolButton { background:%1; color:%2; border:1px solid %3; border-radius:3px; padding:0 6px; font-size:11px; font-weight:600; }"
        "QToolButton:checked { background:%4; color:#ffffff; border-color:%4; }"
        "QToolButton#CopilotBtnCtrlK { background:#0f766e; color:#ffffff; border-color:#0d9488; }"
        "QPushButton#CopilotSilentHintBtn { background:#f59e0b; color:#0f172a; border:1px solid #d97706; border-radius:3px; padding:0 8px; font-size:11px; font-weight:700; }")
        .arg(bg, fg, bdr, chkBg));
}

// ============================================================================
// CopilotGhostBannerWidget
// ============================================================================

CopilotGhostBannerWidget::CopilotGhostBannerWidget(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("CopilotGhostBannerWidget"));
    setAttribute(Qt::WA_StyledBackground, true);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(12, 7, 12, 7);
    lay->setSpacing(8);

    m_titleLabel = new QLabel(QStringLiteral("✦ Ghost Preview"), this);
    m_titleLabel->setObjectName(QStringLiteral("CopilotGhostTitleLabel"));
    lay->addWidget(m_titleLabel);

    m_dfmBadge = new QLabel(QStringLiteral("✓ DFM Verified"), this);
    m_dfmBadge->setObjectName(QStringLiteral("CopilotDfmBadge"));
    lay->addWidget(m_dfmBadge);

    lay->addSpacing(6);

    m_acceptBtn = new QPushButton(QStringLiteral("✓ Accept (Tab)"), this);
    m_acceptBtn->setObjectName(QStringLiteral("CopilotAcceptGhostBtn"));
    m_acceptBtn->setCursor(Qt::PointingHandCursor);
    connect(m_acceptBtn, &QPushButton::clicked, this, &CopilotGhostBannerWidget::acceptClicked);
    lay->addWidget(m_acceptBtn);

    m_tuneBtn = new QPushButton(QStringLiteral("✎ Tune in Card"), this);
    m_tuneBtn->setObjectName(QStringLiteral("CopilotTuneGhostBtn"));
    m_tuneBtn->setCursor(Qt::PointingHandCursor);
    connect(m_tuneBtn, &QPushButton::clicked, this, &CopilotGhostBannerWidget::tuneInCardClicked);
    lay->addWidget(m_tuneBtn);

    m_rejectBtn = new QPushButton(QStringLiteral("✕ Reject (Esc)"), this);
    m_rejectBtn->setObjectName(QStringLiteral("CopilotRejectGhostBtn"));
    m_rejectBtn->setCursor(Qt::PointingHandCursor);
    connect(m_rejectBtn, &QPushButton::clicked, this, &CopilotGhostBannerWidget::rejectClicked);
    lay->addWidget(m_rejectBtn);

    applyTheme(false);
    hide();
}

void CopilotGhostBannerWidget::setProposalSummary(const QString& intent,
                                                  bool dfmVerified,
                                                  double rewardTotal,
                                                  const QString& diagSummary,
                                                  bool canTuneInCard)
{
    m_dfmVerified = dfmVerified;
    m_titleLabel->setText(QStringLiteral("✦ Ghost: %1").arg(intent.isEmpty() ? QStringLiteral("AI Proposal") : intent));
    m_dfmBadge->setText(dfmVerified
        ? QStringLiteral("✓ DFM Verified (R=%1)").arg(rewardTotal, 0, 'f', 1)
        : QStringLiteral("⚠ DFM Check (R=%1)").arg(rewardTotal, 0, 'f', 1));
    m_dfmBadge->setToolTip(diagSummary);
    if (m_tuneBtn) m_tuneBtn->setVisible(canTuneInCard);
    applyTheme(m_darkSky);
    adjustSize();
}

void CopilotGhostBannerWidget::repositionInViewport(const QWidget* viewport)
{
    if (!viewport) return;
    adjustSize();
    const int x = std::max(12, (viewport->width() - width()) / 2);
    int y = std::max(12, viewport->height() - height() - 16);
    for (QObject* ch : viewport->children()) {
        auto* w = qobject_cast<QWidget*>(ch);
        if (!w || w == this || !w->isVisibleTo(viewport)) continue;
        const QString nm = w->objectName();
        if (nm == QLatin1String("SurfaceInspectionStrip") || nm == QLatin1String("SheetMetalFoldSimBar")) {
            y = std::min(y, std::max(12, w->y() - height() - 8));
        }
    }
    move(x, y);
    raise();
}

void CopilotGhostBannerWidget::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    const QString panelBg = darkSky ? QStringLiteral("rgba(15, 23, 42, 238)") : QStringLiteral("rgba(255, 255, 255, 244)");
    const QString panelFg = darkSky ? QStringLiteral("#f8fafc") : QStringLiteral("#0f172a");
    const QString bdr = darkSky ? QStringLiteral("#38bdf8") : QStringLiteral("#0284c7");
    const QString badgeBg = m_dfmVerified ? QStringLiteral("#059669") : QStringLiteral("#d97706");
    const QString secBg = darkSky ? QStringLiteral("#334155") : QStringLiteral("#e2e8f0");

    setStyleSheet(QStringLiteral(
        "QFrame#CopilotGhostBannerWidget { background:%1; border:1.5px solid %3; border-radius:7px; }"
        "QLabel#CopilotGhostTitleLabel { color:%2; font-size:12px; font-weight:700; background:transparent; }"
        "QLabel#CopilotDfmBadge { background:%4; color:#ffffff; border-radius:4px; padding:2px 7px; font-size:11px; font-weight:700; }"
        "QPushButton#CopilotAcceptGhostBtn { background:#0284c7; color:#ffffff; border:none; border-radius:4px; padding:4px 10px; font-size:11px; font-weight:700; }"
        "QPushButton#CopilotAcceptGhostBtn:hover { background:#0369a1; }"
        "QPushButton#CopilotTuneGhostBtn, QPushButton#CopilotRejectGhostBtn { background:%5; color:%2; border:1px solid #64748b; border-radius:4px; padding:4px 9px; font-size:11px; font-weight:600; }")
        .arg(panelBg, panelFg, bdr, badgeBg, secBg));
}

// ============================================================================
// CopilotCtrlKPaletteWidget
// ============================================================================

CopilotCtrlKPaletteWidget::CopilotCtrlKPaletteWidget(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("CopilotCtrlKPaletteWidget"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(560);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 10);
    root->setSpacing(7);

    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(8);
    m_headerLabel = new QLabel(QStringLiteral("✦ Spatial Co-Pilot (Ctrl+K)"), this);
    m_headerLabel->setObjectName(QStringLiteral("CopilotCtrlKTitle"));
    topRow->addWidget(m_headerLabel);

    m_contextChip = new QLabel(QStringLiteral("ROI: Active Scene"), this);
    m_contextChip->setObjectName(QStringLiteral("CopilotContextChip"));
    topRow->addWidget(m_contextChip, 1);

    m_modelCombo = new QComboBox(this);
    m_modelCombo->setObjectName(QStringLiteral("CopilotModelCombo"));
    m_modelCombo->addItem(QStringLiteral("MockDeterministic (Offline)"), QStringLiteral("mock-deterministic"));
    m_modelCombo->addItem(QStringLiteral("Antigravity (Live Bridge)"), QStringLiteral("antigravity-bridge"));
    m_modelCombo->addItem(QStringLiteral("Local Ollama (qwen2.5-coder)"), QStringLiteral("ollama:qwen2.5-coder:14b"));
    m_modelCombo->addItem(QStringLiteral("OpenAI Compatible (env)"), QStringLiteral("openai:gpt-4o"));
    m_modelCombo->addItem(QStringLiteral("Gemini (env)"), QStringLiteral("gemini:gemini-2.5-pro"));
    const QString envModel = qEnvironmentVariable("TUBECAD_AI_MODEL").trimmed();
    if (!envModel.isEmpty()) {
        m_modelCombo->insertItem(0, QStringLiteral("Env (%1)").arg(envModel), envModel);
        m_modelCombo->setCurrentIndex(0);
    }
    topRow->addWidget(m_modelCombo);

    m_closeBtn = new QToolButton(this);
    m_closeBtn->setObjectName(QStringLiteral("CopilotCtrlKCloseBtn"));
    m_closeBtn->setText(QStringLiteral("✕"));
    connect(m_closeBtn, &QToolButton::clicked, this, &CopilotCtrlKPaletteWidget::closeRequested);
    topRow->addWidget(m_closeBtn);
    root->addLayout(topRow);

    auto* inputRow = new QHBoxLayout();
    inputRow->setSpacing(6);
    m_promptEdit = new QLineEdit(this);
    m_promptEdit->setObjectName(QStringLiteral("CopilotCtrlKInput"));
    m_promptEdit->setPlaceholderText(QStringLiteral("Describe 3D feature, scan bracket, or roll-cage notch (Enter to preview)..."));
    connect(m_promptEdit, &QLineEdit::returnPressed, this, [this]() {
        if (!m_promptEdit->text().trimmed().isEmpty()) {
            emit submitPromptRequested(m_promptEdit->text().trimmed(), selectedModelSpec());
        }
    });
    inputRow->addWidget(m_promptEdit, 1);

    m_runBtn = new QPushButton(QStringLiteral("Generate Ghost"), this);
    m_runBtn->setObjectName(QStringLiteral("CopilotCtrlKRunBtn"));
    m_runBtn->setCursor(Qt::PointingHandCursor);
    connect(m_runBtn, &QPushButton::clicked, this, [this]() {
        if (m_busy) {
            emit cancelRequested();
            return;
        }
        const QString p = m_promptEdit->text().trimmed().isEmpty()
            ? QStringLiteral("Create an 8 mm bolted flange bracket with 4x M10 holes")
            : m_promptEdit->text().trimmed();
        m_promptEdit->setText(p);
        emit submitPromptRequested(p, selectedModelSpec());
    });
    inputRow->addWidget(m_runBtn);
    root->addLayout(inputRow);

    auto* presetRow = new QHBoxLayout();
    presetRow->setSpacing(5);
    auto addPreset = [&](const QString& objName, const QString& label, const QString& prompt) {
        auto* chip = new QPushButton(label, this);
        chip->setObjectName(objName);
        chip->setCursor(Qt::PointingHandCursor);
        connect(chip, &QPushButton::clicked, this, [this, prompt]() {
            m_promptEdit->setText(prompt);
            emit submitPromptRequested(prompt, selectedModelSpec());
        });
        m_presetBtns.push_back(chip);
        presetRow->addWidget(chip);
    };
    addPreset(QStringLiteral("CopilotPresetFlange"), QStringLiteral("+ Bolted Flange 10mm"),
              QStringLiteral("Create a 10 mm bolted flange bracket plate with 4x M10 holes"));
    addPreset(QStringLiteral("CopilotPresetSlot"), QStringLiteral("+ Slotted Bracket"),
              QStringLiteral("Create a 6 mm slotted mounting bracket plate"));
    addPreset(QStringLiteral("CopilotPresetRollCage"), QStringLiteral("+ Roll Cage ID Notch"),
              QStringLiteral("Build bent roll cage hoop with cross tube Laser ID notch and corner gusset"));
    addPreset(QStringLiteral("CopilotPresetSheet"), QStringLiteral("+ Sheet U-Channel"),
              QStringLiteral("Build an SS400-2.0-V16 sheet metal U-channel bracket with safe normal cut and laser etch"));
    presetRow->addStretch(1);
    root->addLayout(presetRow);

    m_statusLabel = new QLabel(QStringLiteral("Ready — Non-destructive Ghost Preview verified by C++ Sandbox Worker."), this);
    m_statusLabel->setObjectName(QStringLiteral("CopilotCtrlKStatusLabel"));
    m_statusLabel->setMinimumWidth(0);
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    root->addWidget(m_statusLabel);

    applyTheme(false);
    hide();
}

CopilotCtrlKPaletteWidget::~CopilotCtrlKPaletteWidget()
{
    if (m_siblingFilterInstalled && qApp) {
        qApp->removeEventFilter(this);
        m_siblingFilterInstalled = false;
    }
}

void CopilotCtrlKPaletteWidget::setContextBadgeText(const QString& text)
{
    if (m_contextChip) m_contextChip->setText(text);
}

void CopilotCtrlKPaletteWidget::setBusyState(bool busy, const QString& statusText)
{
    m_busy = busy;
    if (m_runBtn) {
        m_runBtn->setEnabled(true);
        m_runBtn->setText(busy ? QStringLiteral("✕ Cancel") : QStringLiteral("Generate Ghost"));
    }
    if (m_promptEdit) m_promptEdit->setEnabled(!busy);
    if (m_modelCombo) m_modelCombo->setEnabled(!busy);
    for (QPushButton* btn : m_presetBtns) {
        if (btn) btn->setEnabled(!busy);
    }
    if (m_statusLabel && !statusText.isEmpty()) m_statusLabel->setText(statusText);
}

QString CopilotCtrlKPaletteWidget::promptText() const { return m_promptEdit ? m_promptEdit->text() : QString(); }
void CopilotCtrlKPaletteWidget::setPromptText(const QString& text) { if (m_promptEdit) m_promptEdit->setText(text); }

QString CopilotCtrlKPaletteWidget::selectedModelSpec() const
{
    return m_modelCombo ? m_modelCombo->currentData().toString() : QStringLiteral("mock-deterministic");
}

bool CopilotCtrlKPaletteWidget::selectModelSpec(const QString& modelSpec)
{
    if (!m_modelCombo) return false;
    const QString target = modelSpec.trimmed();
    for (int i = 0; i < m_modelCombo->count(); ++i) {
        if (m_modelCombo->itemData(i).toString().compare(target, Qt::CaseInsensitive) == 0) {
            m_modelCombo->setCurrentIndex(i);
            return true;
        }
    }
    return false;
}

void CopilotCtrlKPaletteWidget::focusPromptInput()
{
    if (m_promptEdit) {
        m_promptEdit->setFocus(Qt::ShortcutFocusReason);
        m_promptEdit->selectAll();
    }
}

void CopilotCtrlKPaletteWidget::repositionInViewport(const QWidget* viewport)
{
    if (!viewport || m_repositioning) return;
    m_repositioning = true;
    if (isVisible()) {
        if (auto* parentW = parentWidget()) {
            if (auto* dfmHud = parentW->findChild<QWidget*>(QStringLiteral("PressBrakeDfmHudCard"));
                dfmHud && dfmHud->isVisible()) {
                m_hidDfmHud = true;
                dfmHud->hide();
            }
        }
    }
    int leftObstacleRight = 0;
    for (QObject* ch : viewport->children()) {
        auto* w = qobject_cast<QWidget*>(ch);
        if (!w || w == this || !w->isVisibleTo(viewport)) continue;
        const QString nm = w->objectName();
        if (nm == QLatin1String("SurfacePanelSplitCard") || nm == QLatin1String("SurfaceDiagnosticThickenCard") ||
            nm == QLatin1String("SurfaceWorkflowCard") || nm == QLatin1String("SurfaceModelingCard")) {
            leftObstacleRight = std::max(leftObstacleRight, w->geometry().right());
        }
    }
    const int availRight = (leftObstacleRight > 0)
        ? (viewport->width() - (leftObstacleRight + 10) - 12)
        : (viewport->width() - 24);
    const int targetW = std::clamp(availRight, 360, 560);
    const bool compactPresets = (targetW < 510);
    for (std::size_t i = 0; i < m_presetBtns.size(); ++i) {
        if (m_presetBtns[i]) m_presetBtns[i]->setVisible(!compactPresets || i < 2ULL);
    }
    if (m_contextChip) m_contextChip->setVisible(targetW >= 470);
    setFixedWidth(targetW);
    adjustSize();
    int x = std::max(12, (viewport->width() - width()) / 2);
    if (leftObstacleRight > 0 && leftObstacleRight + 10 > x) {
        x = std::min(std::max(12, viewport->width() - width() - 12), leftObstacleRight + 10);
    }
    move(x, 54);
    raise();
    m_repositioning = false;
}

void CopilotCtrlKPaletteWidget::showEvent(QShowEvent* event)
{
    QFrame::showEvent(event);
    if (!m_siblingFilterInstalled && qApp) {
        qApp->installEventFilter(this);
        m_siblingFilterInstalled = true;
    }
    if (QWidget* p = parentWidget()) {
        repositionInViewport(p);
    }
}

void CopilotCtrlKPaletteWidget::hideEvent(QHideEvent* event)
{
    QFrame::hideEvent(event);
    if (m_siblingFilterInstalled && qApp) {
        qApp->removeEventFilter(this);
        m_siblingFilterInstalled = false;
    }
    if (m_hidDfmHud) {
        m_hidDfmHud = false;
        if (auto* parentW = parentWidget()) {
            if (auto* dfmHud = parentW->findChild<QWidget*>(QStringLiteral("PressBrakeDfmHudCard"))) {
                dfmHud->show();
                dfmHud->raise();
            }
        }
    }
}

bool CopilotCtrlKPaletteWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (!m_repositioning && isVisible() && event && parentWidget()) {
        const QEvent::Type t = event->type();
        if (t == QEvent::Show || t == QEvent::Hide || t == QEvent::Move || t == QEvent::Resize) {
            if (auto* w = qobject_cast<QWidget*>(watched); w && w != this && w->parentWidget() == parentWidget()) {
                const QString nm = w->objectName();
                if (nm == QLatin1String("SurfacePanelSplitCard") || nm == QLatin1String("SurfaceDiagnosticThickenCard") ||
                    nm == QLatin1String("SurfaceWorkflowCard") || nm == QLatin1String("SurfaceModelingCard")) {
                    repositionInViewport(parentWidget());
                    QTimer::singleShot(0, this, [this]() {
                        if (isVisible() && parentWidget()) repositionInViewport(parentWidget());
                    });
                }
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

void CopilotCtrlKPaletteWidget::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    const QString bg = darkSky ? QStringLiteral("rgba(15, 23, 42, 245)") : QStringLiteral("rgba(255, 255, 255, 248)");
    const QString fg = darkSky ? QStringLiteral("#f1f5f9") : QStringLiteral("#0f172a");
    const QString subFg = darkSky ? QStringLiteral("#94a3b8") : QStringLiteral("#475569");
    const QString editBg = darkSky ? QStringLiteral("#1e293b") : QStringLiteral("#f8fafc");
    const QString chipBg = darkSky ? QStringLiteral("#334155") : QStringLiteral("#e2e8f0");

    setStyleSheet(QStringLiteral(
        "QFrame#CopilotCtrlKPaletteWidget { background:%1; border:1.5px solid #0d9488; border-radius:8px; }"
        "QLabel#CopilotCtrlKTitle { color:%2; font-size:12px; font-weight:700; background:transparent; }"
        "QLabel#CopilotContextChip { color:#0d9488; font-size:11px; font-weight:600; background:transparent; }"
        "QLabel#CopilotCtrlKStatusLabel { color:%3; font-size:11px; background:transparent; }"
        "QLineEdit#CopilotCtrlKInput { background:%4; color:%2; border:1px solid #64748b; border-radius:4px; padding:5px 8px; font-size:12px; }"
        "QComboBox { background:%4; color:%2; border:1px solid #64748b; border-radius:4px; padding:2px 6px; font-size:11px; }"
        "QPushButton#CopilotCtrlKRunBtn { background:#0d9488; color:#ffffff; border:none; border-radius:4px; padding:5px 12px; font-size:12px; font-weight:700; }"
        "QPushButton#CopilotPresetFlange, QPushButton#CopilotPresetSlot, QPushButton#CopilotPresetRollCage, QPushButton#CopilotPresetSheet { background:%5; color:%2; border:1px solid #64748b; border-radius:4px; padding:2px 8px; font-size:11px; }"
        "QToolButton#CopilotCtrlKCloseBtn { background:transparent; color:%2; border:none; font-size:12px; font-weight:700; }")
        .arg(bg, fg, subFg, editBg, chipBg));
}

} // namespace TubeCAD
