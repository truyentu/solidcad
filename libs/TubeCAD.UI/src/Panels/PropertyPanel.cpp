// libs/TubeCAD.UI/src/Panels/PropertyPanel.cpp
#include <TubeCAD/UI/Panels/PropertyPanel.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QVBoxLayout>
#include <QLabel>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QCheckBox>
#include <QGroupBox>

namespace TubeCAD::UI {

PropertyPanel::PropertyPanel(QWidget* parent)
    : QDockWidget(tr("Properties"), parent)
{
    setupUI();
}

PropertyPanel::~PropertyPanel() = default;

void PropertyPanel::setupUI() {
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);

    m_contentWidget = new QWidget(m_scrollArea);
    m_formLayout = new QFormLayout(m_contentWidget);
    m_formLayout->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    m_scrollArea->setWidget(m_contentWidget);
    setWidget(m_scrollArea);
}

void PropertyPanel::setFeature(Model::IFeature* feature) {
    clear();
    m_feature = feature;

    if (!feature) return;

    // Common properties
    buildGenericProperties(feature);

    // Type-specific properties
    if (auto* tube = dynamic_cast<Model::TubeFeature*>(feature)) {
        buildPropertiesForTube(tube);
    } else if (auto* sketch = dynamic_cast<Model::Sketch*>(feature)) {
        buildPropertiesForSketch(sketch);
    }
}

void PropertyPanel::clear() {
    // Remove all widgets from form layout
    while (m_formLayout->count() > 0) {
        auto* item = m_formLayout->takeAt(0);
        if (item->widget()) {
            delete item->widget();
        }
        delete item;
    }
    m_feature = nullptr;
}

void PropertyPanel::buildGenericProperties(Model::IFeature* feature) {
    auto* group = new QGroupBox(tr("General"), m_contentWidget);
    auto* layout = new QFormLayout(group);

    // Name
    auto* nameEdit = new QLineEdit(feature->name(), group);
    connect(nameEdit, &QLineEdit::editingFinished, this, [this, feature, nameEdit]() {
        feature->setName(nameEdit->text());
        emit propertyChanged(feature->id(), "name", nameEdit->text());
    });
    layout->addRow(tr("Name:"), nameEdit);

    // Suppressed
    auto* suppressedCheck = new QCheckBox(group);
    suppressedCheck->setChecked(feature->isSuppressed());
    connect(suppressedCheck, &QCheckBox::toggled, this, [this, feature](bool checked) {
        feature->setSuppressed(checked);
        emit propertyChanged(feature->id(), "suppressed", checked);
    });
    layout->addRow(tr("Suppressed:"), suppressedCheck);

    m_formLayout->addRow(group);
}

void PropertyPanel::buildPropertiesForTube(Model::TubeFeature* tube) {
    auto* group = new QGroupBox(tr("Tube Parameters"), m_contentWidget);
    auto* layout = new QFormLayout(group);

    // Outer Diameter
    auto* odSpinBox = new QDoubleSpinBox(group);
    odSpinBox->setRange(1.0, 500.0);
    odSpinBox->setSingleStep(0.1);
    odSpinBox->setSuffix(" mm");
    odSpinBox->setValue(tube->outerDiameter());
    connect(odSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this, tube](double value) {
        tube->setOuterDiameter(value);
        emit propertyChanged(tube->id(), "outerDiameter", value);
    });
    layout->addRow(tr("Outer Diameter:"), odSpinBox);

    // Wall Thickness
    auto* wtSpinBox = new QDoubleSpinBox(group);
    wtSpinBox->setRange(0.1, 50.0);
    wtSpinBox->setSingleStep(0.1);
    wtSpinBox->setSuffix(" mm");
    wtSpinBox->setValue(tube->wallThickness());
    connect(wtSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this, tube](double value) {
        tube->setWallThickness(value);
        emit propertyChanged(tube->id(), "wallThickness", value);
    });
    layout->addRow(tr("Wall Thickness:"), wtSpinBox);

    // Bend Radius
    auto* brSpinBox = new QDoubleSpinBox(group);
    brSpinBox->setRange(1.0, 1000.0);
    brSpinBox->setSingleStep(1.0);
    brSpinBox->setSuffix(" mm");
    brSpinBox->setValue(tube->bendRadius());
    connect(brSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this, tube](double value) {
        tube->setBendRadius(value);
        emit propertyChanged(tube->id(), "bendRadius", value);
    });
    layout->addRow(tr("Bend Radius:"), brSpinBox);

    m_formLayout->addRow(group);

    // Info group (read-only)
    auto* infoGroup = new QGroupBox(tr("Information"), m_contentWidget);
    auto* infoLayout = new QFormLayout(infoGroup);

    QString stateStr;
    switch (tube->state()) {
        case Model::TubeState::DRAWING: stateStr = tr("Drawing"); break;
        case Model::TubeState::FINISHED: stateStr = tr("Finished"); break;
        case Model::TubeState::BUILT: stateStr = tr("Built"); break;
        case Model::TubeState::TRIMMED: stateStr = tr("Trimmed"); break;
    }
    auto* stateLabel = new QLabel(stateStr, infoGroup);
    infoLayout->addRow(tr("State:"), stateLabel);

    QString modeStr = (tube->creationMode() == Model::TubeFeature::CreationMode::FromSketch)
        ? tr("From Sketch") : tr("From Centerline");
    auto* modeLabel = new QLabel(modeStr, infoGroup);
    infoLayout->addRow(tr("Mode:"), modeLabel);

    m_formLayout->addRow(infoGroup);
}

void PropertyPanel::buildPropertiesForSketch(Model::Sketch* sketch) {
    auto* group = new QGroupBox(tr("Sketch Info"), m_contentWidget);
    auto* layout = new QFormLayout(group);

    auto* entityCountLabel = new QLabel(QString::number(sketch->entityCount()), group);
    layout->addRow(tr("Entities:"), entityCountLabel);

    auto* dofLabel = new QLabel(QString::number(sketch->degreesOfFreedom()), group);
    layout->addRow(tr("DOF:"), dofLabel);

    auto* closedLabel = new QLabel(sketch->isClosed() ? tr("Yes") : tr("No"), group);
    layout->addRow(tr("Closed:"), closedLabel);

    m_formLayout->addRow(group);
}

void PropertyPanel::addDoubleProperty(const QString& label, double value,
                                      double min, double max, double step,
                                      std::function<void(double)> onChange) {
    auto* spinBox = new QDoubleSpinBox(m_contentWidget);
    spinBox->setRange(min, max);
    spinBox->setSingleStep(step);
    spinBox->setValue(value);

    connect(spinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onChange);

    m_formLayout->addRow(label, spinBox);
}

void PropertyPanel::addStringProperty(const QString& label, const QString& value,
                                      std::function<void(const QString&)> onChange) {
    auto* lineEdit = new QLineEdit(value, m_contentWidget);

    connect(lineEdit, &QLineEdit::editingFinished, this, [lineEdit, onChange]() {
        onChange(lineEdit->text());
    });

    m_formLayout->addRow(label, lineEdit);
}

void PropertyPanel::addBoolProperty(const QString& label, bool value,
                                    std::function<void(bool)> onChange) {
    auto* checkBox = new QCheckBox(m_contentWidget);
    checkBox->setChecked(value);

    connect(checkBox, &QCheckBox::toggled, this, onChange);

    m_formLayout->addRow(label, checkBox);
}

} // namespace TubeCAD::UI
