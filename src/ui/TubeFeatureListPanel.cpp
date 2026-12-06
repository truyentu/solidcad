#include "TubeFeatureListPanel.h"

#include "TubeFeatureListPresentation.h"

#include <QAbstractItemView>
#include <QBrush>
#include <QColor>
#include <QHeaderView>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace {
constexpr int kFeatureIdRole = Qt::UserRole;
constexpr int kColumnCount = 8;
}

TubeFeatureListPanel::TubeFeatureListPanel(QWidget* parent)
    : QWidget(parent)
    , m_table(new QTableWidget(this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    m_table->setColumnCount(kColumnCount);
    m_table->setHorizontalHeaderLabels({
        tr("id"), tr("kind"), tr("status"), tr("s range (mm)"),
        tr("theta global"), tr("theta local"), tr("bend gần nhất"),
        tr("#bend từ datum")
    });
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setStretchLastSection(true);
    layout->addWidget(m_table);
    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, &TubeFeatureListPanel::onRowSelected);
}

void TubeFeatureListPanel::setFeatures(
    const std::vector<TubeCAD::Import::MappedBoundaryFeature>& features,
    const std::vector<TubeCAD::Tube::ReferenceSegment>& segments)
{
    m_table->setRowCount(0);
    for (const auto& feature : features) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        populateRow(row, feature, segments);
    }
}

void TubeFeatureListPanel::clearFeatures()
{
    m_table->setRowCount(0);
}

void TubeFeatureListPanel::populateRow(
    int row,
    const TubeCAD::Import::MappedBoundaryFeature& feature,
    const std::vector<TubeCAD::Tube::ReferenceSegment>& segments)
{
    const TubeCAD::Ui::TubeFeatureListRow model =
        TubeCAD::Ui::makeFeatureListRow(feature, segments);
    const QStringList values = {
        model.id,
        model.kind,
        model.status,
        model.sRange,
        model.thetaGlobal,
        model.thetaLocal,
        model.nearestBend,
        model.bendCountFromDatum
    };

    for (int column = 0; column < kColumnCount; ++column) {
        auto* item = new QTableWidgetItem(values.at(column));
        if (column == 0) {
            item->setData(kFeatureIdRole, model.id);
        }
        if (!model.warningTooltip.isEmpty()) {
            item->setToolTip(model.warningTooltip);
        }
        if (model.warning) {
            item->setForeground(QBrush(QColor(180, 55, 30)));
        }
        m_table->setItem(row, column, item);
    }
}

void TubeFeatureListPanel::onRowSelected()
{
    const auto rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        return;
    }
    const auto* item = m_table->item(rows.front().row(), 0);
    if (item) {
        emit featureSelected(item->data(kFeatureIdRole).toString());
    }
}
