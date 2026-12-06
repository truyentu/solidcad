// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SheetMetalTriViewDrawer.h
// Layer-4 INS-SW-12 UP-01 Simultaneous Tri-View Right Drawer:
// Top = 1:1 Live 2D Flat Pattern Canvas (5 DXF layers), Bottom = Interactive Bend Table (inline R/K/Seq/Bend<->Rip).
#pragma once

#include <TubeCAD/UI/Widgets/SheetFlatPatternCanvas2D.h>

#include <QFrame>
#include <QString>

#include <optional>
#include <utility>
#include <vector>

class QComboBox;
class QLabel;
class QPushButton;
class QSplitter;
class QTableWidget;

namespace TubeCAD::UI {

struct BendTableRowView {
    int bendId = 0;
    int sequenceOrder = 1;
    bool isBendUp = true;
    bool isRip = false;
    double angleDeg = 90.0;
    double insideRadiusMm = 2.0;
    double kFactor = 0.42;
    double bendAllowanceMm = 0.0;
    bool hasDfmAlert = false;
    QString dfmLabel = QStringLiteral("OK");
};

struct BendInlineEditRequest {
    int bendId = -1;
    std::optional<int> sequenceOrder;
    std::optional<double> insideRadiusMm;
    std::optional<double> kFactor;
    std::optional<bool> isRip;
};

class SheetMetalTriViewDrawer final : public QFrame {
    Q_OBJECT

public:
    explicit SheetMetalTriViewDrawer(QWidget* parent = nullptr);

    void setPartList(const std::vector<std::pair<int, QString>>& parts, int activePartId);
    void setFlatPatternData(const FlatPatternCanvasData& data);
    void setBendTableRows(const std::vector<BendTableRowView>& rows);
    void setSelectedBendId(int bendId);
    void setRecomputeLatencyMs(double ms);
    void setReadOnlyMode(bool readOnly);
    void setDarkTheme(bool dark);

    SheetFlatPatternCanvas2D* canvas2D() const noexcept { return m_canvas; }
    QTableWidget* bendTable() const noexcept { return m_table; }
    int bendRowCount() const;
    int selectedBendId() const noexcept { return m_selectedBendId; }

signals:
    void activePartChanged(int partId);
    void bendSelected(int bendId);
    void bendInlineEdited(const TubeCAD::UI::BendInlineEditRequest& req);
    void dfmMarkerClicked(int violationIndex);
    void exportCsvRequested();
    void closeRequested();

private:
    void applyThemeStyle();
    void onTableCellChanged(int row, int col);
    void onTableRowClicked(int row, int col);
    int bendIdForRow(int row) const;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_syncBadge = nullptr;
    QComboBox* m_partCombo = nullptr;
    QPushButton* m_fitBtn = nullptr;
    QPushButton* m_closeBtn = nullptr;

    QSplitter* m_splitter = nullptr;
    SheetFlatPatternCanvas2D* m_canvas = nullptr;
    QFrame* m_legendBar = nullptr;

    QLabel* m_tableTitle = nullptr;
    QPushButton* m_csvBtn = nullptr;
    QTableWidget* m_table = nullptr;
    QLabel* m_tipLabel = nullptr;

    std::vector<BendTableRowView> m_rows;
    int m_selectedBendId = -1;
    bool m_readOnly = false;
    bool m_darkTheme = false;
    bool m_updating = false;
};

} // namespace TubeCAD::UI
