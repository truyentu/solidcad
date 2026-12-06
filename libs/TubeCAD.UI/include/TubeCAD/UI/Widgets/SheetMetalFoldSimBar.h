// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SheetMetalFoldSimBar.h
// Layer-4 INS-SW-12 UP-05 Widgets:
//  1) SheetMetalFoldSimBar: 0..100% Fold Sim slider, Gooseneck/Straight Punch selector,
//     Min Clearance readout & mandatory "Advisory Pre-Check" label (Q5, zero NC/G-code).
//  2) PressBrakeDfmHudCard: 4-Rule Live Press-Brake DFM card with [Locate] zoom buttons.
#pragma once

#include <QFrame>
#include <QRect>
#include <QString>

#include <vector>

class QLabel;
class QPushButton;
class QSlider;
class QVBoxLayout;

namespace TubeCAD::UI {

struct FoldSimBarView {
    double progressPct = 65.0;
    double activeBendAngleDeg = 58.5;
    int punchTypeIndex = 0; // 0 = Gooseneck, 1 = Straight
    double vDieWidthMm = 16.0;
    double minClearanceMm = 14.2;
    bool hasCollision = false;
    QString sequenceSummary = QStringLiteral("Seq: B1 -> B2");
    QString advisoryLabel = QStringLiteral("Advisory Pre-Check");
};

class SheetMetalFoldSimBar final : public QFrame {
    Q_OBJECT

public:
    explicit SheetMetalFoldSimBar(QWidget* parent = nullptr);

    void setState(const FoldSimBarView& view);
    double progressPct() const noexcept { return m_progressPct; }
    int punchTypeIndex() const noexcept { return m_punchType; }
    QString advisoryLabelText() const;

    void setDarkTheme(bool dark);
    void repositionInParent(const QRect& parentRect);

signals:
    void progressChanged(double progressPct);
    void punchTypeChanged(int punchTypeIndex);
    void closeRequested();

private:
    void applyThemeStyle();
    void updatePunchButtonStyles();

    QLabel* m_titleLabel = nullptr;
    QLabel* m_pctReadout = nullptr;
    QSlider* m_slider = nullptr;
    QPushButton* m_gooseneckBtn = nullptr;
    QPushButton* m_straightBtn = nullptr;
    QPushButton* m_closeBtn = nullptr;
    QLabel* m_leftHint = nullptr;
    QLabel* m_clearanceLabel = nullptr;
    QLabel* m_rightHint = nullptr;

    double m_progressPct = 65.0;
    int m_punchType = 0;
    bool m_hasCollision = false;
    bool m_darkTheme = false;
    bool m_updating = false;
};

struct PressBrakeDfmRuleSummary {
    QString title;
    bool passed = true;
    bool isError = false;
    int firstViolationIndex = -1;
};

class PressBrakeDfmHudCard final : public QFrame {
    Q_OBJECT

public:
    explicit PressBrakeDfmHudCard(QWidget* parent = nullptr);

    void setRuleSummaries(const std::vector<PressBrakeDfmRuleSummary>& rules, bool allClear);
    void setDarkTheme(bool dark);
    void repositionTopLeft(const QRect& parentRect);
    int ruleRowCount() const noexcept { return m_ruleCount; }

signals:
    void locateViolationRequested(int violationIndex);
    void closeRequested();

private:
    void applyThemeStyle();

    QLabel* m_headerLabel = nullptr;
    QPushButton* m_closeBtn = nullptr;
    QVBoxLayout* m_rowsLayout = nullptr;
    int m_ruleCount = 0;
    bool m_allClear = true;
    bool m_darkTheme = false;
};

} // namespace TubeCAD::UI
