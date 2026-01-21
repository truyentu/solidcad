// libs/TubeCAD.UI/include/TubeCAD/UI/Panels/PropertyPanel.h
#pragma once

#include <QDockWidget>
#include <QFormLayout>
#include <QScrollArea>
#include <memory>
#include <functional>

namespace TubeCAD::Model {
class IFeature;
class TubeFeature;
class Sketch;
}

namespace TubeCAD::UI {

/**
 * @brief Property panel for editing selected feature
 */
class PropertyPanel : public QDockWidget {
    Q_OBJECT

public:
    explicit PropertyPanel(QWidget* parent = nullptr);
    ~PropertyPanel() override;

    void setFeature(Model::IFeature* feature);
    void clear();

signals:
    void propertyChanged(int featureId, const QString& property, const QVariant& value);

private:
    void setupUI();
    void buildPropertiesForTube(Model::TubeFeature* tube);
    void buildPropertiesForSketch(Model::Sketch* sketch);
    void buildGenericProperties(Model::IFeature* feature);

    void addDoubleProperty(const QString& label, double value,
                           double min, double max, double step,
                           std::function<void(double)> onChange);

    void addStringProperty(const QString& label, const QString& value,
                           std::function<void(const QString&)> onChange);

    void addBoolProperty(const QString& label, bool value,
                         std::function<void(bool)> onChange);

    QScrollArea* m_scrollArea;
    QWidget* m_contentWidget;
    QFormLayout* m_formLayout;
    Model::IFeature* m_feature = nullptr;
};

} // namespace TubeCAD::UI
