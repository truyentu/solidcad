/**
 * @file FeaturePropertyPanel.h
 * @brief Property panel for editing feature parameters
 */

#pragma once

#include <QWidget>
#include <QMap>

class QFormLayout;
class QDoubleSpinBox;
class QCheckBox;
class QComboBox;
class QLineEdit;
class QPushButton;
class QLabel;

// Forward declarations
namespace TubeCAD::Model {
    class IFeature;
}

/**
 * @class FeaturePropertyPanel
 * @brief Dynamic property editor for features
 *
 * Displays editable properties based on feature type:
 * - ExtrudeFeature: depth, direction mode
 * - RevolveFeature: angle, axis
 * - FilletFeature: radius, edge selection
 * - BooleanFeature: operation type
 * - TubeFeature: diameter, bend radius
 */
class FeaturePropertyPanel : public QWidget
{
    Q_OBJECT

public:
    explicit FeaturePropertyPanel(QWidget* parent = nullptr);
    ~FeaturePropertyPanel() override;

    void setFeature(TubeCAD::Model::IFeature* feature);
    void clearFeature();

signals:
    void featureModified(int featureId);
    void applyChanges();

private slots:
    void onApplyClicked();
    void onValueChanged();

private:
    void setupUI();
    void clearProperties();

    void setupExtrudeProperties();
    void setupCutExtrudeProperties();
    void setupRevolveProperties();
    void setupFilletProperties();
    void setupBooleanProperties();
    void setupTubeProperties();
    void setupChamferProperties();
    void setupCutRevolveProperties();

    void applyExtrudeChanges();
    void applyCutExtrudeChanges();
    void applyRevolveChanges();
    void applyFilletChanges();
    void applyBooleanChanges();
    void applyTubeChanges();
    void applyChamferChanges();
    void applyCutRevolveChanges();

    QFormLayout* m_formLayout;
    QLabel* m_titleLabel;
    QLabel* m_typeLabel;

    // Common properties
    QLineEdit* m_nameEdit;

    // Property widgets (created dynamically)
    QDoubleSpinBox* m_depthSpin;
    QDoubleSpinBox* m_angleSpin;
    QDoubleSpinBox* m_radiusSpin;
    QDoubleSpinBox* m_diameterSpin;
    QDoubleSpinBox* m_bendRadiusSpin;
    QCheckBox* m_symmetricCheck;
    QCheckBox* m_throughAllCheck;
    QCheckBox* m_flipDirectionCheck;
    QCheckBox* m_filletAllEdgesCheck;
    QCheckBox* m_chamferAllEdgesCheck;
    QComboBox* m_directionCombo;
    QComboBox* m_booleanTypeCombo;
    QDoubleSpinBox* m_distanceSpin;
    QDoubleSpinBox* m_distance2Spin;

    QPushButton* m_applyButton;

    TubeCAD::Model::IFeature* m_currentFeature;
    bool m_modified;
};
