#pragma once

#include <core/export/StraightExportTypes.h>
#include <core/import/step/OdBoundaryMapper.h>
#include <core/tube/TubeReferenceTypes.h>

#include <QWidget>
#include <QString>
#include <vector>

class QTableWidget;

class TubeFeatureListPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TubeFeatureListPanel(QWidget* parent = nullptr);

    void setFeatures(
        const std::vector<TubeCAD::Import::MappedBoundaryFeature>& features,
        const std::vector<TubeCAD::Tube::ReferenceSegment>& segments = {});
    void clearFeatures();
    QTableWidget* tableWidget() const { return m_table; }

signals:
    void featureSelected(const QString& featureId);

private slots:
    void onRowSelected();

private:
    void populateRow(int row,
                     const TubeCAD::Import::MappedBoundaryFeature& feature,
                     const std::vector<TubeCAD::Tube::ReferenceSegment>& segments);
    QTableWidget* m_table = nullptr;
};

Q_DECLARE_METATYPE(TubeCAD::Import::MappedBoundaryFeature)
