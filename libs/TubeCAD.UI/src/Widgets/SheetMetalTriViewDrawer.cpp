// libs/TubeCAD.UI/src/Widgets/SheetMetalTriViewDrawer.cpp
#include <TubeCAD/UI/Widgets/SheetMetalTriViewDrawer.h>

#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace TubeCAD::UI {

namespace {
constexpr int kColId = 0;
constexpr int kColSeq = 1;
constexpr int kColDir = 2;
constexpr int kColAngle = 3;
constexpr int kColRadius = 4;
constexpr int kColKFac = 5;
constexpr int kColBa = 6;
constexpr int kColType = 7;
constexpr int kColDfm = 8;
constexpr int kColCount = 9;
} // namespace

SheetMetalTriViewDrawer::SheetMetalTriViewDrawer(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SheetMetalTriViewDrawer"));
    setMinimumWidth(380);
    setMaximumWidth(640);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Header strip
    auto* hdr = new QFrame(this);
    hdr->setObjectName(QStringLiteral("TriViewHeader"));
    hdr->setFixedHeight(32);
    auto* hdrLay = new QHBoxLayout(hdr);
    hdrLay->setContentsMargins(10, 4, 8, 4);
    hdrLay->setSpacing(6);

    m_titleLabel = new QLabel(QStringLiteral("LIVE 2D FLAT (1:1)"), hdr);
    m_titleLabel->setObjectName(QStringLiteral("TriViewTitle"));
    m_partCombo = new QComboBox(hdr);
    m_partCombo->setObjectName(QStringLiteral("TriViewPartCombo"));
    m_partCombo->setMaximumWidth(116);
    m_partCombo->hide();
    connect(m_partCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (m_updating || idx < 0) return;
        emit activePartChanged(m_partCombo->itemData(idx).toInt());
    });

    m_syncBadge = new QLabel(QStringLiteral("2-Way"), hdr);
    m_syncBadge->setObjectName(QStringLiteral("TriViewSyncBadge"));

    m_fitBtn = new QPushButton(QStringLiteral("Fit"), hdr);
    m_fitBtn->setObjectName(QStringLiteral("TriViewFitBtn"));
    m_fitBtn->setFixedSize(32, 20);
    connect(m_fitBtn, &QPushButton::clicked, this, [this]() { if (m_canvas) m_canvas->resetView(); });

    m_closeBtn = new QPushButton(QStringLiteral("X"), hdr);
    m_closeBtn->setObjectName(QStringLiteral("TriViewCloseBtn"));
    m_closeBtn->setFixedSize(22, 20);
    connect(m_closeBtn, &QPushButton::clicked, this, &SheetMetalTriViewDrawer::closeRequested);

    hdrLay->addWidget(m_titleLabel, 1);
    hdrLay->addWidget(m_partCombo);
    hdrLay->addWidget(m_syncBadge);
    hdrLay->addWidget(m_fitBtn);
    hdrLay->addWidget(m_closeBtn);
    root->addWidget(hdr);

    // Vertical splitter: Top = 2D Canvas + DXF Legend, Bottom = Interactive Bend Table
    m_splitter = new QSplitter(Qt::Vertical, this);
    m_splitter->setHandleWidth(4);
    m_splitter->setChildrenCollapsible(false);

    // Top container
    auto* topHost = new QWidget(m_splitter);
    auto* topLay = new QVBoxLayout(topHost);
    topLay->setContentsMargins(6, 4, 6, 4);
    topLay->setSpacing(4);

    m_canvas = new SheetFlatPatternCanvas2D(topHost);
    connect(m_canvas, &SheetFlatPatternCanvas2D::bendLineClicked, this, [this](int bid) {
        setSelectedBendId(bid);
        emit bendSelected(bid);
    });
    connect(m_canvas, &SheetFlatPatternCanvas2D::dfmMarkerClicked, this, &SheetMetalTriViewDrawer::dfmMarkerClicked);
    topLay->addWidget(m_canvas, 1);

    // 5-Layer DXF Legend Bar
    m_legendBar = new QFrame(topHost);
    m_legendBar->setObjectName(QStringLiteral("TriViewDxfLegend"));
    m_legendBar->setFixedHeight(22);
    auto* legLay = new QHBoxLayout(m_legendBar);
    legLay->setContentsMargins(8, 2, 8, 2);
    legLay->setSpacing(10);
    auto addLeg = [&](const QString& txt, const QString& colorHex) {
        auto* l = new QLabel(txt, m_legendBar);
        l->setStyleSheet(QStringLiteral("color:%1; font-size:10px; font-weight:600;").arg(colorHex));
        legLay->addWidget(l);
    };
    addLeg(QStringLiteral("[=] CUT_OUTER"), QStringLiteral("#475569"));
    addLeg(QStringLiteral("[=] CUT_INNER"), QStringLiteral("#0284C7"));
    addLeg(QStringLiteral("[--] BEND_UP"), QStringLiteral("#10B981"));
    addLeg(QStringLiteral("[-.-] BEND_DN"), QStringLiteral("#D97706"));
    addLeg(QStringLiteral("[--] ETCH"), QStringLiteral("#D946EF"));
    legLay->addStretch(1);
    topLay->addWidget(m_legendBar);

    // Bottom container: Interactive Bend Table
    auto* botHost = new QWidget(m_splitter);
    auto* botLay = new QVBoxLayout(botHost);
    botLay->setContentsMargins(6, 4, 6, 6);
    botLay->setSpacing(4);

    auto* tblHdr = new QHBoxLayout();
    tblHdr->setContentsMargins(2, 0, 2, 0);
    m_tableTitle = new QLabel(QStringLiteral("INTERACTIVE BEND TABLE (Click = Sync | Inline Edit)"), botHost);
    m_tableTitle->setObjectName(QStringLiteral("TriViewTableTitle"));
    m_csvBtn = new QPushButton(QStringLiteral("CSV Ready"), botHost);
    m_csvBtn->setObjectName(QStringLiteral("TriViewCsvBtn"));
    m_csvBtn->setFixedHeight(20);
    connect(m_csvBtn, &QPushButton::clicked, this, &SheetMetalTriViewDrawer::exportCsvRequested);
    tblHdr->addWidget(m_tableTitle, 1);
    tblHdr->addWidget(m_csvBtn);
    botLay->addLayout(tblHdr);

    m_table = new QTableWidget(0, kColCount, botHost);
    m_table->setObjectName(QStringLiteral("InteractiveBendTable"));
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("ID"), QStringLiteral("Seq"), QStringLiteral("Dir"),
        QStringLiteral("Angle"), QStringLiteral("R (mm)"), QStringLiteral("K-Fac"),
        QStringLiteral("BA"), QStringLiteral("Type"), QStringLiteral("DFM")
    });
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(24);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    const int widths[kColCount] = {34, 32, 34, 48, 48, 44, 44, 68, 52};
    for (int c = 0; c < kColCount; ++c) m_table->setColumnWidth(c, widths[c]);

    connect(m_table, &QTableWidget::cellClicked, this, &SheetMetalTriViewDrawer::onTableRowClicked);
    connect(m_table, &QTableWidget::cellChanged, this, &SheetMetalTriViewDrawer::onTableCellChanged);
    botLay->addWidget(m_table, 1);

    m_tipLabel = new QLabel(
        QStringLiteral("Tip: Edit Seq #, R, K-Factor or toggle Bend/Rip directly in table - 3D & 2D recompute live (< 40 ms)."),
        botHost);
    m_tipLabel->setObjectName(QStringLiteral("TriViewTipBox"));
    m_tipLabel->setWordWrap(true);
    botLay->addWidget(m_tipLabel);

    m_splitter->addWidget(topHost);
    m_splitter->addWidget(botHost);
    m_splitter->setStretchFactor(0, 55);
    m_splitter->setStretchFactor(1, 45);
    root->addWidget(m_splitter, 1);

    applyThemeStyle();
}

void SheetMetalTriViewDrawer::setPartList(const std::vector<std::pair<int, QString>>& parts, int activePartId)
{
    m_updating = true;
    m_partCombo->clear();
    int activeIdx = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        m_partCombo->addItem(parts[i].second, parts[i].first);
        if (parts[i].first == activePartId) activeIdx = static_cast<int>(i);
    }
    m_partCombo->setVisible(parts.size() > 1);
    if (!parts.empty()) m_partCombo->setCurrentIndex(activeIdx);
    m_updating = false;
}

void SheetMetalTriViewDrawer::setFlatPatternData(const FlatPatternCanvasData& data)
{
    if (m_canvas) m_canvas->setFlatPatternData(data);
    if (m_titleLabel) {
        if (data.valid) {
            m_titleLabel->setText(QStringLiteral("LIVE 2D FLAT (%1 x %2 mm)")
                                      .arg(data.blankLengthMm, 0, 'f', 1)
                                      .arg(data.blankWidthMm, 0, 'f', 1));
        } else {
            m_titleLabel->setText(QStringLiteral("LIVE 2D FLAT (1:1)"));
        }
    }
}

void SheetMetalTriViewDrawer::setBendTableRows(const std::vector<BendTableRowView>& rows)
{
    m_updating = true;
    m_rows = rows;
    m_table->setRowCount(static_cast<int>(rows.size()));

    for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
        const auto& row = rows[static_cast<std::size_t>(r)];
        const bool sel = (row.bendId == m_selectedBendId);

        auto setCell = [&](int col, const QString& text, bool editable, const QColor& fg = QColor()) {
            auto* it = new QTableWidgetItem(text);
            it->setData(Qt::UserRole, row.bendId);
            if (!editable || m_readOnly) it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            if (fg.isValid()) it->setForeground(QBrush(fg));
            if (col != kColId && col != kColDfm) it->setTextAlignment(Qt::AlignCenter);
            m_table->setItem(r, col, it);
        };

        setCell(kColId, QStringLiteral("%1B%2").arg(sel ? QStringLiteral("* ") : QString()).arg(row.bendId), false,
                sel ? QColor(QStringLiteral("#0696D7")) : QColor());
        setCell(kColSeq, QString::number(row.sequenceOrder), true);
        setCell(kColDir, row.isBendUp ? QStringLiteral("UP") : QStringLiteral("DN"), false,
                row.isBendUp ? QColor(QStringLiteral("#10B981")) : QColor(QStringLiteral("#D97706")));
        setCell(kColAngle, QStringLiteral("%1\u00B0").arg(row.angleDeg, 0, 'f', 1), false);
        setCell(kColRadius, QString::number(row.insideRadiusMm, 'f', 2), true);
        setCell(kColKFac, QString::number(row.kFactor, 'f', 2), true);
        setCell(kColBa, QString::number(row.bendAllowanceMm, 'f', 2), false);

        auto* typeCombo = new QComboBox(m_table);
        typeCombo->setObjectName(QStringLiteral("bendTypeCombo_%1").arg(row.bendId));
        typeCombo->addItems({QStringLiteral("Bend"), QStringLiteral("Rip")});
        typeCombo->setCurrentIndex(row.isRip ? 1 : 0);
        typeCombo->setEnabled(!m_readOnly);
        const int bid = row.bendId;
        connect(typeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, bid](int idx) {
            if (m_updating || m_readOnly) return;
            BendInlineEditRequest req;
            req.bendId = bid;
            req.isRip = (idx == 1);
            emit bendInlineEdited(req);
        });
        m_table->setCellWidget(r, kColType, typeCombo);

        setCell(kColDfm, row.dfmLabel, false,
                row.hasDfmAlert ? QColor(QStringLiteral("#EF4444")) : QColor(QStringLiteral("#10B981")));
        if (sel) m_table->selectRow(r);
    }
    m_updating = false;
}

void SheetMetalTriViewDrawer::setSelectedBendId(int bendId)
{
    m_selectedBendId = bendId;
    if (m_canvas) m_canvas->setSelectedBendId(bendId);
    m_updating = true;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        const int bid = bendIdForRow(r);
        if (QTableWidgetItem* idItem = m_table->item(r, kColId)) {
            idItem->setText(QStringLiteral("%1B%2").arg(bid == bendId ? QStringLiteral("* ") : QString()).arg(bid));
        }
        if (bid == bendId) m_table->selectRow(r);
    }
    m_updating = false;
}

void SheetMetalTriViewDrawer::setRecomputeLatencyMs(double ms)
{
    if (!m_syncBadge) return;
    if (m_readOnly) {
        m_syncBadge->setText(QStringLiteral("Read-Only (Rolled Back)"));
    } else if (ms > 0.0) {
        m_syncBadge->setText(QStringLiteral("Sync %1 ms").arg(ms, 0, 'f', 1));
    } else {
        m_syncBadge->setText(QStringLiteral("2-Way"));
    }
}

void SheetMetalTriViewDrawer::setReadOnlyMode(bool readOnly)
{
    m_readOnly = readOnly;
    if (m_table) {
        m_table->setEditTriggers(readOnly
            ? QAbstractItemView::NoEditTriggers
            : (QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed));
    }
    setRecomputeLatencyMs(0.0);
    setBendTableRows(m_rows);
}

void SheetMetalTriViewDrawer::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_canvas) m_canvas->setDarkTheme(dark);
    applyThemeStyle();
}

int SheetMetalTriViewDrawer::bendRowCount() const { return m_table ? m_table->rowCount() : 0; }

int SheetMetalTriViewDrawer::bendIdForRow(int row) const
{
    if (!m_table || row < 0 || row >= m_table->rowCount()) return -1;
    if (QTableWidgetItem* it = m_table->item(row, kColId)) return it->data(Qt::UserRole).toInt();
    return -1;
}

void SheetMetalTriViewDrawer::onTableRowClicked(int row, int)
{
    const int bid = bendIdForRow(row);
    if (bid < 0) return;
    setSelectedBendId(bid);
    emit bendSelected(bid);
}

void SheetMetalTriViewDrawer::onTableCellChanged(int row, int col)
{
    if (m_updating || m_readOnly) return;
    const int bid = bendIdForRow(row);
    QTableWidgetItem* it = m_table->item(row, col);
    if (bid < 0 || !it) return;

    bool ok = false;
    const QString txt = it->text().trimmed();
    BendInlineEditRequest req;
    req.bendId = bid;
    if (col == kColSeq) {
        QString digits = txt;
        digits.remove(QLatin1Char('#'));
        const int seq = digits.toInt(&ok);
        if (!ok || seq < 1) { setBendTableRows(m_rows); return; }
        req.sequenceOrder = seq;
    } else if (col == kColRadius) {
        const double rVal = txt.toDouble(&ok);
        if (!ok || rVal < 0.05 || rVal > 100.0) { setBendTableRows(m_rows); return; }
        req.insideRadiusMm = rVal;
    } else if (col == kColKFac) {
        const double kVal = txt.toDouble(&ok);
        if (!ok || kVal <= 0.01 || kVal >= 0.99) { setBendTableRows(m_rows); return; }
        req.kFactor = kVal;
    } else {
        return;
    }
    emit bendInlineEdited(req);
}

void SheetMetalTriViewDrawer::applyThemeStyle()
{
    if (m_darkTheme) {
        setStyleSheet(QStringLiteral(
            "#SheetMetalTriViewDrawer { background:#111827; border-left:2px solid #0EA5E9; }"
            "#TriViewHeader { background:#1E293B; border-bottom:1px solid #334155; }"
            "#TriViewTitle { color:#38BDF8; font-weight:700; font-size:11px; }"
            "#TriViewSyncBadge { color:#94A3B8; font-size:10px; }"
            "#TriViewTableTitle { color:#E2E8F0; font-weight:700; font-size:11px; }"
            "#TriViewDxfLegend { background:#0F172A; border:1px solid #1E293B; border-radius:4px; }"
            "#TriViewCsvBtn, #TriViewFitBtn, #TriViewCloseBtn { background:#1E293B; color:#38BDF8; border:1px solid #334155; border-radius:4px; padding:1px 6px; font-size:10px; font-weight:600; }"
            "#TriViewCsvBtn:hover, #TriViewFitBtn:hover, #TriViewCloseBtn:hover { background:#0284C7; color:#FFFFFF; }"
            "#InteractiveBendTable { background:#0F172A; alternate-background-color:#172033; color:#E2E8F0; gridline-color:#1E293B; border:1px solid #334155; font-size:11px; }"
            "#InteractiveBendTable QHeaderView::section { background:#1E293B; color:#94A3B8; border:none; border-bottom:1px solid #334155; padding:3px; font-size:10px; font-weight:600; }"
            "#TriViewTipBox { background:#0C4A6E; color:#E0F2FE; border:1px solid #0284C7; border-radius:5px; padding:5px 8px; font-size:10px; }"));
    } else {
        setStyleSheet(QStringLiteral(
            "#SheetMetalTriViewDrawer { background:#F8FAFC; border-left:2px solid #0696D7; }"
            "#TriViewHeader { background:#FFFFFF; border-bottom:1px solid #CBD5E1; }"
            "#TriViewTitle { color:#0369A1; font-weight:700; font-size:11px; }"
            "#TriViewSyncBadge { color:#475569; font-size:10px; }"
            "#TriViewTableTitle { color:#0F172A; font-weight:700; font-size:11px; }"
            "#TriViewDxfLegend { background:#FFFFFF; border:1px solid #E2E8F0; border-radius:4px; }"
            "#TriViewCsvBtn, #TriViewFitBtn, #TriViewCloseBtn { background:#F0F9FF; color:#0369A1; border:1px solid #BAE6FD; border-radius:4px; padding:1px 6px; font-size:10px; font-weight:600; }"
            "#TriViewCsvBtn:hover, #TriViewFitBtn:hover, #TriViewCloseBtn:hover { background:#0696D7; color:#FFFFFF; }"
            "#InteractiveBendTable { background:#FFFFFF; alternate-background-color:#F8FAFC; color:#0F172A; gridline-color:#E2E8F0; border:1px solid #CBD5E1; font-size:11px; }"
            "#InteractiveBendTable QHeaderView::section { background:#F1F5F9; color:#475569; border:none; border-bottom:1px solid #CBD5E1; padding:3px; font-size:10px; font-weight:600; }"
            "#TriViewTipBox { background:#F0F9FF; color:#0369A1; border:1px solid #7DD3FC; border-radius:5px; padding:5px 8px; font-size:10px; }"));
    }
}

} // namespace TubeCAD::UI
