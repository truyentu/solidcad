/**
 * @file FeaturePropertyPanel.cpp
 * @brief Property panel implementation
 */

#include "FeaturePropertyPanel.h"

#include <QFormLayout>
#include <QVBoxLayout>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QGroupBox>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#endif

FeaturePropertyPanel::FeaturePropertyPanel(QWidget* parent)
    : QWidget(parent)
    , m_formLayout(nullptr)
    , m_titleLabel(nullptr)
    , m_typeLabel(nullptr)
    , m_nameEdit(nullptr)
    , m_depthSpin(nullptr)
    , m_angleSpin(nullptr)
    , m_radiusSpin(nullptr)
    , m_diameterSpin(nullptr)
    , m_bendRadiusSpin(nullptr)
    , m_symmetricCheck(nullptr)
    , m_throughAllCheck(nullptr)
    , m_flipDirectionCheck(nullptr)
    , m_filletAllEdgesCheck(nullptr)
    , m_chamferAllEdgesCheck(nullptr)
    , m_directionCombo(nullptr)
    , m_booleanTypeCombo(nullptr)
    , m_distanceSpin(nullptr)
    , m_distance2Spin(nullptr)
    , m_applyButton(nullptr)
    , m_currentFeature(nullptr)
    , m_modified(false)
{
    setupUI();
}

FeaturePropertyPanel::~FeaturePropertyPanel() = default;

void FeaturePropertyPanel::setupUI()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);

    // Title
    m_titleLabel = new QLabel(tr("No feature selected"), this);
    m_titleLabel->setStyleSheet("font-weight: bold; font-size: 14px;");
    mainLayout->addWidget(m_titleLabel);

    m_typeLabel = new QLabel(this);
    m_typeLabel->setStyleSheet("color: gray;");
    mainLayout->addWidget(m_typeLabel);

    // Form layout for properties
    QGroupBox* propsGroup = new QGroupBox(tr("Properties"), this);
    m_formLayout = new QFormLayout(propsGroup);
    mainLayout->addWidget(propsGroup);

    // Name edit
    m_nameEdit = new QLineEdit(this);
    m_formLayout->addRow(tr("Name:"), m_nameEdit);
    connect(m_nameEdit, &QLineEdit::textChanged, this, &FeaturePropertyPanel::onValueChanged);

    // Apply button
    m_applyButton = new QPushButton(tr("Apply"), this);
    m_applyButton->setEnabled(false);
    mainLayout->addWidget(m_applyButton);
    connect(m_applyButton, &QPushButton::clicked, this, &FeaturePropertyPanel::onApplyClicked);

    mainLayout->addStretch();
}

void FeaturePropertyPanel::clearProperties()
{
    // Remove all rows except the name row
    while (m_formLayout->rowCount() > 1) {
        m_formLayout->removeRow(1);
    }

    // Reset all property widgets
    m_depthSpin = nullptr;
    m_angleSpin = nullptr;
    m_radiusSpin = nullptr;
    m_diameterSpin = nullptr;
    m_bendRadiusSpin = nullptr;
    m_symmetricCheck = nullptr;
    m_throughAllCheck = nullptr;
    m_flipDirectionCheck = nullptr;
    m_filletAllEdgesCheck = nullptr;
    m_chamferAllEdgesCheck = nullptr;
    m_directionCombo = nullptr;
    m_booleanTypeCombo = nullptr;
    m_distanceSpin = nullptr;
    m_distance2Spin = nullptr;
}

void FeaturePropertyPanel::setFeature(TubeCAD::Model::IFeature* feature)
{
#ifdef TUBECAD_NEW_MODEL
    m_currentFeature = feature;
    clearProperties();

    if (!feature) {
        clearFeature();
        return;
    }

    m_titleLabel->setText(feature->name());
    m_typeLabel->setText(feature->typeName());
    m_nameEdit->setText(feature->name());

    QString typeName = feature->typeName();

    if (typeName == "ExtrudeFeature") {
        setupExtrudeProperties();
    } else if (typeName == "CutExtrudeFeature") {
        setupCutExtrudeProperties();
    } else if (typeName == "RevolveFeature") {
        setupRevolveProperties();
    } else if (typeName == "FilletFeature") {
        setupFilletProperties();
    } else if (typeName == "BooleanFeature") {
        setupBooleanProperties();
    } else if (typeName == "ChamferFeature") {
        setupChamferProperties();
    } else if (typeName == "CutRevolveFeature") {
        setupCutRevolveProperties();
    } else if (typeName == "TubeFeature") {
        setupTubeProperties();
    }

    m_modified = false;
    m_applyButton->setEnabled(false);
#else
    Q_UNUSED(feature)
#endif
}

void FeaturePropertyPanel::clearFeature()
{
    m_currentFeature = nullptr;
    m_titleLabel->setText(tr("No feature selected"));
    m_typeLabel->clear();
    m_nameEdit->clear();
    clearProperties();
    m_modified = false;
    m_applyButton->setEnabled(false);
}

void FeaturePropertyPanel::setupExtrudeProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* extrude = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(m_currentFeature);
    if (!extrude) return;

    // Depth
    m_depthSpin = new QDoubleSpinBox(this);
    m_depthSpin->setRange(0.1, 10000.0);
    m_depthSpin->setDecimals(2);
    m_depthSpin->setSuffix(" mm");
    m_depthSpin->setValue(extrude->depth());
    m_formLayout->addRow(tr("Depth:"), m_depthSpin);
    connect(m_depthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);

    // Direction mode
    m_directionCombo = new QComboBox(this);
    m_directionCombo->addItem(tr("Normal"), static_cast<int>(TubeCAD::Model::ExtrudeDirection::Normal));
    m_directionCombo->addItem(tr("Symmetric"), static_cast<int>(TubeCAD::Model::ExtrudeDirection::Symmetric));
    m_directionCombo->addItem(tr("Custom"), static_cast<int>(TubeCAD::Model::ExtrudeDirection::Custom));
    m_directionCombo->setCurrentIndex(static_cast<int>(extrude->directionMode()));
    m_formLayout->addRow(tr("Direction:"), m_directionCombo);
    connect(m_directionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FeaturePropertyPanel::onValueChanged);
#endif
}

void FeaturePropertyPanel::setupCutExtrudeProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* cut = dynamic_cast<TubeCAD::Model::CutExtrudeFeature*>(m_currentFeature);
    if (!cut) return;

    // Depth
    m_depthSpin = new QDoubleSpinBox(this);
    m_depthSpin->setRange(0.1, 10000.0);
    m_depthSpin->setDecimals(2);
    m_depthSpin->setSuffix(" mm");
    m_depthSpin->setValue(cut->depth());
    m_formLayout->addRow(tr("Depth:"), m_depthSpin);
    connect(m_depthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);

    // Through All
    m_throughAllCheck = new QCheckBox(this);
    m_throughAllCheck->setChecked(cut->isThroughAll());
    m_formLayout->addRow(tr("Through All:"), m_throughAllCheck);
    connect(m_throughAllCheck, &QCheckBox::toggled, this, &FeaturePropertyPanel::onValueChanged);

    // Flip Direction
    m_flipDirectionCheck = new QCheckBox(this);
    m_flipDirectionCheck->setChecked(cut->isFlipDirection());
    m_formLayout->addRow(tr("Flip Direction:"), m_flipDirectionCheck);
    connect(m_flipDirectionCheck, &QCheckBox::toggled, this, &FeaturePropertyPanel::onValueChanged);
#endif
}

void FeaturePropertyPanel::setupRevolveProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* revolve = dynamic_cast<TubeCAD::Model::RevolveFeature*>(m_currentFeature);
    if (!revolve) return;

    // Angle
    m_angleSpin = new QDoubleSpinBox(this);
    m_angleSpin->setRange(1.0, 360.0);
    m_angleSpin->setDecimals(1);
    m_angleSpin->setSuffix(" deg");
    m_angleSpin->setValue(revolve->angle());
    m_formLayout->addRow(tr("Angle:"), m_angleSpin);
    connect(m_angleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);
#endif
}

void FeaturePropertyPanel::setupFilletProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* fillet = dynamic_cast<TubeCAD::Model::FilletFeature*>(m_currentFeature);
    if (!fillet) return;

    // Radius
    m_radiusSpin = new QDoubleSpinBox(this);
    m_radiusSpin->setRange(0.1, 1000.0);
    m_radiusSpin->setDecimals(2);
    m_radiusSpin->setSuffix(" mm");
    m_radiusSpin->setValue(fillet->radius());
    m_formLayout->addRow(tr("Radius:"), m_radiusSpin);
    connect(m_radiusSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);

    // Fillet All Edges
    m_filletAllEdgesCheck = new QCheckBox(this);
    m_filletAllEdgesCheck->setChecked(fillet->isFilletAllEdges());
    m_formLayout->addRow(tr("All Edges:"), m_filletAllEdgesCheck);
    connect(m_filletAllEdgesCheck, &QCheckBox::toggled, this, &FeaturePropertyPanel::onValueChanged);
#endif
}

void FeaturePropertyPanel::setupBooleanProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* boolean = dynamic_cast<TubeCAD::Model::BooleanFeature*>(m_currentFeature);
    if (!boolean) return;

    // Boolean type
    m_booleanTypeCombo = new QComboBox(this);
    m_booleanTypeCombo->addItem(tr("Union"), static_cast<int>(TubeCAD::Model::BooleanType::Union));
    m_booleanTypeCombo->addItem(tr("Cut"), static_cast<int>(TubeCAD::Model::BooleanType::Cut));
    m_booleanTypeCombo->addItem(tr("Intersection"), static_cast<int>(TubeCAD::Model::BooleanType::Intersection));
    m_booleanTypeCombo->setCurrentIndex(static_cast<int>(boolean->booleanType()));
    m_formLayout->addRow(tr("Operation:"), m_booleanTypeCombo);
    connect(m_booleanTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FeaturePropertyPanel::onValueChanged);
#endif
}

void FeaturePropertyPanel::setupTubeProperties()
{
    // Tube properties (from existing TubeFeature)
    m_diameterSpin = new QDoubleSpinBox(this);
    m_diameterSpin->setRange(1.0, 500.0);
    m_diameterSpin->setDecimals(2);
    m_diameterSpin->setSuffix(" mm");
    m_diameterSpin->setValue(25.4);  // Default 1 inch
    m_formLayout->addRow(tr("Diameter:"), m_diameterSpin);
    connect(m_diameterSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);

    m_bendRadiusSpin = new QDoubleSpinBox(this);
    m_bendRadiusSpin->setRange(10.0, 1000.0);
    m_bendRadiusSpin->setDecimals(2);
    m_bendRadiusSpin->setSuffix(" mm");
    m_bendRadiusSpin->setValue(76.2);  // Default 3 inch
    m_formLayout->addRow(tr("Bend Radius:"), m_bendRadiusSpin);
    connect(m_bendRadiusSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);
}

void FeaturePropertyPanel::setupChamferProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* chamfer = dynamic_cast<TubeCAD::Model::ChamferFeature*>(m_currentFeature);
    if (!chamfer) return;

    // Distance 1
    m_distanceSpin = new QDoubleSpinBox(this);
    m_distanceSpin->setRange(0.1, 1000.0);
    m_distanceSpin->setDecimals(2);
    m_distanceSpin->setSuffix(" mm");
    m_distanceSpin->setValue(chamfer->distance());
    m_formLayout->addRow(tr("Distance:"), m_distanceSpin);
    connect(m_distanceSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);

    // Distance 2 (for asymmetric chamfer)
    m_distance2Spin = new QDoubleSpinBox(this);
    m_distance2Spin->setRange(0.1, 1000.0);
    m_distance2Spin->setDecimals(2);
    m_distance2Spin->setSuffix(" mm");
    m_distance2Spin->setValue(chamfer->distance2());
    m_formLayout->addRow(tr("Distance 2:"), m_distance2Spin);
    connect(m_distance2Spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);

    // Chamfer All Edges
    m_chamferAllEdgesCheck = new QCheckBox(this);
    m_chamferAllEdgesCheck->setChecked(chamfer->isChamferAllEdges());
    m_formLayout->addRow(tr("All Edges:"), m_chamferAllEdgesCheck);
    connect(m_chamferAllEdgesCheck, &QCheckBox::toggled, this, &FeaturePropertyPanel::onValueChanged);
#endif
}

void FeaturePropertyPanel::setupCutRevolveProperties()
{
#ifdef TUBECAD_NEW_MODEL
    auto* cutRevolve = dynamic_cast<TubeCAD::Model::CutRevolveFeature*>(m_currentFeature);
    if (!cutRevolve) return;

    // Angle
    m_angleSpin = new QDoubleSpinBox(this);
    m_angleSpin->setRange(1.0, 360.0);
    m_angleSpin->setDecimals(1);
    m_angleSpin->setSuffix(" deg");
    m_angleSpin->setValue(cutRevolve->angle());
    m_formLayout->addRow(tr("Angle:"), m_angleSpin);
    connect(m_angleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &FeaturePropertyPanel::onValueChanged);
#endif
}

void FeaturePropertyPanel::onValueChanged()
{
    m_modified = true;
    m_applyButton->setEnabled(true);
}

void FeaturePropertyPanel::onApplyClicked()
{
#ifdef TUBECAD_NEW_MODEL
    if (!m_currentFeature || !m_modified) return;

    // Update name
    if (m_nameEdit && m_nameEdit->text() != m_currentFeature->name()) {
        m_currentFeature->setName(m_nameEdit->text());
    }

    QString typeName = m_currentFeature->typeName();

    if (typeName == "ExtrudeFeature") {
        applyExtrudeChanges();
    } else if (typeName == "CutExtrudeFeature") {
        applyCutExtrudeChanges();
    } else if (typeName == "RevolveFeature") {
        applyRevolveChanges();
    } else if (typeName == "FilletFeature") {
        applyFilletChanges();
    } else if (typeName == "BooleanFeature") {
        applyBooleanChanges();
    } else if (typeName == "ChamferFeature") {
        applyChamferChanges();
    } else if (typeName == "CutRevolveFeature") {
        applyCutRevolveChanges();
    } else if (typeName == "TubeFeature") {
        applyTubeChanges();
    }

    m_currentFeature->setDirty(true);
    m_modified = false;
    m_applyButton->setEnabled(false);

    emit featureModified(m_currentFeature->id());
    emit applyChanges();
#endif
}

void FeaturePropertyPanel::applyExtrudeChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* extrude = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(m_currentFeature);
    if (!extrude) return;

    if (m_depthSpin) {
        extrude->setDepth(m_depthSpin->value());
    }
    if (m_directionCombo) {
        extrude->setDirectionMode(
            static_cast<TubeCAD::Model::ExtrudeDirection>(m_directionCombo->currentData().toInt())
        );
    }
#endif
}

void FeaturePropertyPanel::applyCutExtrudeChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* cut = dynamic_cast<TubeCAD::Model::CutExtrudeFeature*>(m_currentFeature);
    if (!cut) return;

    if (m_depthSpin) {
        cut->setDepth(m_depthSpin->value());
    }
    if (m_throughAllCheck) {
        cut->setThroughAll(m_throughAllCheck->isChecked());
    }
    if (m_flipDirectionCheck) {
        cut->setFlipDirection(m_flipDirectionCheck->isChecked());
    }
#endif
}

void FeaturePropertyPanel::applyRevolveChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* revolve = dynamic_cast<TubeCAD::Model::RevolveFeature*>(m_currentFeature);
    if (!revolve) return;

    if (m_angleSpin) {
        revolve->setAngle(m_angleSpin->value());
    }
#endif
}

void FeaturePropertyPanel::applyFilletChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* fillet = dynamic_cast<TubeCAD::Model::FilletFeature*>(m_currentFeature);
    if (!fillet) return;

    if (m_radiusSpin) {
        fillet->setRadius(m_radiusSpin->value());
    }
    if (m_filletAllEdgesCheck) {
        fillet->setFilletAllEdges(m_filletAllEdgesCheck->isChecked());
    }
#endif
}

void FeaturePropertyPanel::applyBooleanChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* boolean = dynamic_cast<TubeCAD::Model::BooleanFeature*>(m_currentFeature);
    if (!boolean) return;

    if (m_booleanTypeCombo) {
        boolean->setBooleanType(
            static_cast<TubeCAD::Model::BooleanType>(m_booleanTypeCombo->currentData().toInt())
        );
    }
#endif
}

void FeaturePropertyPanel::applyTubeChanges()
{
    // TubeFeature changes - handled by existing tube panel
}

void FeaturePropertyPanel::applyChamferChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* chamfer = dynamic_cast<TubeCAD::Model::ChamferFeature*>(m_currentFeature);
    if (!chamfer) return;

    if (m_distanceSpin) {
        chamfer->setDistance(m_distanceSpin->value());
    }
    if (m_distance2Spin) {
        chamfer->setDistance2(m_distance2Spin->value());
    }
    if (m_chamferAllEdgesCheck) {
        chamfer->setChamferAllEdges(m_chamferAllEdgesCheck->isChecked());
    }
#endif
}

void FeaturePropertyPanel::applyCutRevolveChanges()
{
#ifdef TUBECAD_NEW_MODEL
    auto* cutRevolve = dynamic_cast<TubeCAD::Model::CutRevolveFeature*>(m_currentFeature);
    if (!cutRevolve) return;

    if (m_angleSpin) {
        cutRevolve->setAngle(m_angleSpin->value());
    }
#endif
}
