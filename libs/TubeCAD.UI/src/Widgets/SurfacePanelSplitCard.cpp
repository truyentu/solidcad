// libs/TubeCAD.UI/src/Widgets/SurfacePanelSplitCard.cpp
#include <TubeCAD/UI/Widgets/SurfacePanelSplitCard.h>

#include <QAbstractItemView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace TubeCAD::UI {

// ============================================================================
// SurfacePanelSplitCard (INS-SF-04/F04 — Dynamic panelUid table + P5 Worker)
// ============================================================================

QColor SurfacePanelSplitCard::colorForPanelIndex(int index)
{
    static const QColor kPalette[] = {
        QColor(56, 189, 248),  // Sky Blue
        QColor(52, 211, 153),  // Emerald
        QColor(245, 158, 11),  // Amber
        QColor(167, 139, 250), // Violet
        QColor(251, 113, 133), // Rose
        QColor(45, 212, 191)   // Teal
    };
    const int n = static_cast<int>(sizeof(kPalette) / sizeof(kPalette[0]));
    return kPalette[std::abs(index) % n];
}

SurfacePanelSplitCard::SurfacePanelSplitCard(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SurfacePanelSplitCard"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFrameShape(QFrame::NoFrame);
    setFixedWidth(286);
    hide();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 10);
    root->setSpacing(6);

    auto* hdr = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("Split Panels + Gap (P5)"), this);
    title->setObjectName(QStringLiteral("CardTitle"));
    m_countBadge = new QLabel(QStringLiteral("0 Panels"), this);
    m_countBadge->setObjectName(QStringLiteral("CountBadge"));
    auto* closeBtn = new QPushButton(QStringLiteral("\u00D7"), this);
    closeBtn->setObjectName(QStringLiteral("CardCloseBtn"));
    closeBtn->setFixedSize(22, 22);
    connect(closeBtn, &QPushButton::clicked, this, &SurfacePanelSplitCard::closeRequested);
    hdr->addWidget(title, 1);
    hdr->addWidget(m_countBadge);
    hdr->addWidget(closeBtn);
    root->addLayout(hdr);

    auto* paramRow = new QHBoxLayout();
    paramRow->setSpacing(5);
    paramRow->addWidget(new QLabel(QStringLiteral("Gap:"), this));
    m_gapSpin = new QDoubleSpinBox(this);
    m_gapSpin->setObjectName(QStringLiteral("SplitGapSpin"));
    m_gapSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_gapSpin->setRange(0.50, 20.00);
    m_gapSpin->setSingleStep(0.50);
    m_gapSpin->setDecimals(2);
    m_gapSpin->setValue(4.00);
    m_gapSpin->setSuffix(QStringLiteral(" mm"));
    paramRow->addWidget(m_gapSpin, 1);

    m_joinCombo = new QComboBox(this);
    m_joinCombo->setObjectName(QStringLiteral("SplitJoinCombo"));
    m_joinCombo->addItems({QStringLiteral("Round"), QStringLiteral("Miter")});
    paramRow->addWidget(m_joinCombo);
    root->addLayout(paramRow);

    auto* subHdr = new QLabel(QStringLiteral("Dynamic panelUid (SplitPanelsResult::panels)"), this);
    subHdr->setObjectName(QStringLiteral("SubCaption"));
    root->addWidget(subHdr);

    m_table = new QTableWidget(0, 4, this);
    m_table->setObjectName(QStringLiteral("SplitPanelsTable"));
    m_table->setHorizontalHeaderLabels({QStringLiteral("UID"), QStringLiteral("Panel Name"),
                                        QStringLiteral("Faces"), QStringLiteral("Gap")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->setMinimumHeight(88);
    m_table->setMaximumHeight(136);
    connect(m_table, &QTableWidget::itemChanged, this, &SurfacePanelSplitCard::onTableItemChanged);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
        if (m_populating || !m_table) return;
        const int row = m_table->currentRow();
        if (row < 0) return;
        if (auto* uidItem = m_table->item(row, 0)) {
            emit panelSelected(uidItem->data(Qt::UserRole).toULongLong());
        }
    });
    root->addWidget(m_table);

    m_workerRow = new QFrame(this);
    m_workerRow->setObjectName(QStringLiteral("WorkerBox"));
    auto* wLay = new QVBoxLayout(m_workerRow);
    wLay->setContentsMargins(6, 5, 6, 5);
    wLay->setSpacing(4);
    auto* wTop = new QHBoxLayout();
    m_workerLabel = new QLabel(QStringLiteral("L4 Worker ready (Solid > 50f / Shell > 200f)"), m_workerRow);
    m_cancelWorkerBtn = new QPushButton(QStringLiteral("Cancel"), m_workerRow);
    m_cancelWorkerBtn->setObjectName(QStringLiteral("DangerBtn"));
    m_cancelWorkerBtn->setFixedHeight(20);
    connect(m_cancelWorkerBtn, &QPushButton::clicked, this, &SurfacePanelSplitCard::cancelWorkerRequested);
    wTop->addWidget(m_workerLabel, 1);
    wTop->addWidget(m_cancelWorkerBtn);
    m_workerBar = new QProgressBar(m_workerRow);
    m_workerBar->setRange(0, 100);
    m_workerBar->setValue(0);
    m_workerBar->setFixedHeight(8);
    m_workerBar->setTextVisible(false);
    wLay->addLayout(wTop);
    wLay->addWidget(m_workerBar);
    m_workerRow->hide();
    root->addWidget(m_workerRow);

    m_statusBanner = new QLabel(QStringLiteral("Ready — Sketch drag preview < 50 ms · Apply runs L4 Worker"), this);
    m_statusBanner->setObjectName(QStringLiteral("StatusBanner"));
    m_statusBanner->setWordWrap(true);
    root->addWidget(m_statusBanner);

    auto* btnRow = new QHBoxLayout();
    m_applyBtn = new QPushButton(QStringLiteral("Apply Split"), this);
    m_applyBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    connect(m_applyBtn, &QPushButton::clicked, this, [this]() {
        emit applySplitRequested(gapMm(), cornerJoinStyleIndex());
    });
    m_exportBtn = new QPushButton(QStringLiteral("Export STEP\u2026"), this);
    m_exportBtn->setObjectName(QStringLiteral("ExportStepBtn"));
    connect(m_exportBtn, &QPushButton::clicked, this, &SurfacePanelSplitCard::exportPanelsStepRequested);
    btnRow->addWidget(m_applyBtn, 1);
    btnRow->addWidget(m_exportBtn);
    root->addLayout(btnRow);

    applyThemeStyle();
    adjustSize();
}

void SurfacePanelSplitCard::setPanels(const std::vector<SurfacePanelRowInfo>& panels,
                                      double measuredGapMinMm,
                                      double measuredGapMaxMm)
{
    m_populating = true;
    m_hasError = false;
    m_table->setRowCount(static_cast<int>(panels.size()));
    for (int i = 0; i < static_cast<int>(panels.size()); ++i) {
        const auto& p = panels[static_cast<size_t>(i)];
        auto* uidItem = new QTableWidgetItem(QStringLiteral("uid_%1").arg(p.panelUid));
        uidItem->setData(Qt::UserRole, static_cast<qulonglong>(p.panelUid));
        uidItem->setFlags(uidItem->flags() & ~Qt::ItemIsEditable);
        uidItem->setForeground(colorForPanelIndex(i));

        auto* nameItem = new QTableWidgetItem(
            p.name.trimmed().isEmpty() ? QStringLiteral("Panel_%1").arg(p.panelUid) : p.name);
        nameItem->setFlags(nameItem->flags() | Qt::ItemIsEditable);

        auto* faceItem = new QTableWidgetItem(QString::number(p.faceCount));
        faceItem->setFlags(faceItem->flags() & ~Qt::ItemIsEditable);
        faceItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        auto* gapItem = new QTableWidgetItem(QStringLiteral("%1").arg(p.measuredGapMm, 0, 'f', 2));
        gapItem->setFlags(gapItem->flags() & ~Qt::ItemIsEditable);
        gapItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        m_table->setItem(i, 0, uidItem);
        m_table->setItem(i, 1, nameItem);
        m_table->setItem(i, 2, faceItem);
        m_table->setItem(i, 3, gapItem);
        m_table->setRowHeight(i, 22);
    }
    m_countBadge->setText(QStringLiteral("%1 Panels").arg(panels.size()));
    if (!panels.empty()) {
        m_statusBanner->setText(QStringLiteral("\u2713 %1/%1 Valid · Gap %2..%3 mm · Hungary UID stable")
                                    .arg(panels.size())
                                    .arg(measuredGapMinMm, 0, 'f', 2)
                                    .arg(measuredGapMaxMm, 0, 'f', 2));
    }
    m_populating = false;
    applyThemeStyle();
    adjustSize();
}

int SurfacePanelSplitCard::panelRowCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

void SurfacePanelSplitCard::setGapMm(double gapMm)
{
    if (!m_gapSpin) return;
    const QSignalBlocker b(m_gapSpin);
    m_gapSpin->setValue(std::clamp(gapMm, 0.50, 20.00));
}

double SurfacePanelSplitCard::gapMm() const
{
    return m_gapSpin ? m_gapSpin->value() : 4.0;
}

int SurfacePanelSplitCard::cornerJoinStyleIndex() const
{
    return m_joinCombo ? m_joinCombo->currentIndex() : 0;
}

void SurfacePanelSplitCard::setWorkerProgress(bool active, const QString& stageText, int pct)
{
    if (!m_workerRow) return;
    m_workerRow->setVisible(active);
    if (active) {
        if (m_workerLabel) m_workerLabel->setText(stageText.isEmpty() ? QStringLiteral("Splitting Panels...") : stageText);
        if (m_workerBar) m_workerBar->setValue(std::clamp(pct, 0, 100));
    }
    if (m_applyBtn) m_applyBtn->setEnabled(!active);
    adjustSize();
}

void SurfacePanelSplitCard::setDiagnosticError(const QString& errorCode, const QString& message)
{
    m_hasError = true;
    if (m_statusBanner) {
        m_statusBanner->setText(QStringLiteral("[%1] %2").arg(errorCode, message));
    }
    applyThemeStyle();
}

void SurfacePanelSplitCard::clearDiagnosticError()
{
    m_hasError = false;
    applyThemeStyle();
}

void SurfacePanelSplitCard::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    applyThemeStyle();
}

void SurfacePanelSplitCard::repositionInParent(const QRect& parentRect)
{
    if (!parentRect.isValid()) return;
    setMaximumHeight(std::max(240, parentRect.height() - 156));
    adjustSize();
    move(12, 52);
    if (isVisible()) raise();
}

void SurfacePanelSplitCard::onTableItemChanged(QTableWidgetItem* item)
{
    if (m_populating || !item || item->column() != 1 || !m_table) return;
    if (auto* uidItem = m_table->item(item->row(), 0)) {
        emit panelRenamed(uidItem->data(Qt::UserRole).toULongLong(), item->text());
    }
}

void SurfacePanelSplitCard::applyThemeStyle()
{
    const QString bannerBg = m_hasError
        ? (m_darkTheme ? QStringLiteral("#450A0A") : QStringLiteral("#FEE2E2"))
        : (m_darkTheme ? QStringLiteral("#134E4A") : QStringLiteral("#F0FDFA"));
    const QString bannerFg = m_hasError
        ? (m_darkTheme ? QStringLiteral("#FCA5A5") : QStringLiteral("#B91C1C"))
        : (m_darkTheme ? QStringLiteral("#5EEAD4") : QStringLiteral("#0F766E"));
    const QString bannerBd = m_hasError ? QStringLiteral("#EF4444") : QStringLiteral("#14B8A6");

    if (m_darkTheme) {
        setStyleSheet(QStringLiteral(
            "#SurfacePanelSplitCard { background: #1E242E; border: 1px solid #3B4657; border-radius: 9px; }"
            "#SurfacePanelSplitCard QLabel { color: #E2E8F0; font-size: 8.2pt; background: transparent; }"
            "#CardTitle { color: #5EEAD4; font-weight: 700; font-size: 9.2pt; }"
            "#CountBadge { background: #134E4A; color: #5EEAD4; border: 1px solid #14B8A6; border-radius: 4px; padding: 1px 6px; font-size: 7.5pt; font-weight: 700; }"
            "#SubCaption { color: #94A3B8; font-size: 7.6pt; }"
            "#StatusBanner { background: %1; color: %2; border: 1px solid %3; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 600; }"
            "#WorkerBox { background: #111827; border: 1px solid #14B8A6; border-radius: 5px; }"
            "QTableWidget { background: #11161D; color: #F8FAFC; gridline-color: #2B3444; border: 1px solid #353F4F; border-radius: 4px; font-size: 8pt; }"
            "QTableWidget::item:selected { background: #0284C7; color: #FFFFFF; }"
            "QTableWidget::item:selected:!active { background: #1E3A5F; color: #E2E8F0; }"
            "QHeaderView::section { background: #1E293B; color: #94A3B8; border: none; padding: 3px; font-size: 7.6pt; font-weight: 700; }"
            "QDoubleSpinBox, QComboBox { background: #11161D; color: #F8FAFC; border: 1px solid #475569; border-radius: 4px; padding: 2px 6px; }"
            "QComboBox::drop-down { width: 18px; border: none; background: transparent; }"
            "QComboBox::down-arrow { image: url(:/icons/fusion/chevron_down_dark.png); width: 10px; height: 10px; border: none; }"
            "QComboBox QAbstractItemView { background: #1E242E; color: #F8FAFC; selection-background-color: #0284C7; }"
            "QPushButton { background: #27303E; color: #E2E8F0; border: 1px solid #475569; border-radius: 5px; padding: 4px 8px; font-size: 8.2pt; font-weight: 600; }"
            "QPushButton#PrimaryBtn { background: #0D9488; color: #FFFFFF; border-color: #14B8A6; }"
            "QPushButton#DangerBtn { background: #7F1D1D; color: #FECACA; border-color: #EF4444; padding: 1px 6px; font-size: 7.5pt; }")
                          .arg(bannerBg, bannerFg, bannerBd));
    } else {
        setStyleSheet(QStringLiteral(
            "#SurfacePanelSplitCard { background: #FFFFFF; border: 1px solid #CBD5E1; border-radius: 9px; }"
            "#SurfacePanelSplitCard QLabel { color: #1E293B; font-size: 8.2pt; background: transparent; }"
            "#CardTitle { color: #0F766E; font-weight: 700; font-size: 9.2pt; }"
            "#CountBadge { background: #CCFBF1; color: #0F766E; border: 1px solid #5EEAD4; border-radius: 4px; padding: 1px 6px; font-size: 7.5pt; font-weight: 700; }"
            "#SubCaption { color: #64748B; font-size: 7.6pt; }"
            "#StatusBanner { background: %1; color: %2; border: 1px solid %3; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 600; }"
            "#WorkerBox { background: #F0FDFA; border: 1px solid #5EEAD4; border-radius: 5px; }"
            "QTableWidget { background: #FFFFFF; color: #0F172A; gridline-color: #E2E8F0; border: 1px solid #CBD5E1; border-radius: 4px; font-size: 8pt; }"
            "QTableWidget::item:selected { background: #0284C7; color: #FFFFFF; }"
            "QTableWidget::item:selected:!active { background: #DBEAFE; color: #0F172A; }"
            "QHeaderView::section { background: #F1F5F9; color: #475569; border: none; padding: 3px; font-size: 7.6pt; font-weight: 700; }"
            "QDoubleSpinBox, QComboBox { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 4px; padding: 2px 6px; }"
            "QComboBox::drop-down { width: 18px; border: none; background: transparent; }"
            "QComboBox::down-arrow { image: url(:/icons/fusion/chevron_down_light.png); width: 10px; height: 10px; border: none; }"
            "QComboBox QAbstractItemView { background: #FFFFFF; color: #0F172A; selection-background-color: #E0F2FE; selection-color: #0369A1; }"
            "QPushButton { background: #F1F5F9; color: #1E293B; border: 1px solid #CBD5E1; border-radius: 5px; padding: 4px 8px; font-size: 8.2pt; font-weight: 600; }"
            "QPushButton#PrimaryBtn { background: #0D9488; color: #FFFFFF; border-color: #0F766E; }"
            "QPushButton#DangerBtn { background: #FEE2E2; color: #B91C1C; border-color: #FCA5A5; padding: 1px 6px; font-size: 7.5pt; }")
                          .arg(bannerBg, bannerFg, bannerBd));
    }
}

} // namespace TubeCAD::UI
