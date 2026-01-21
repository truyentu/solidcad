// libs/TubeCAD.UI/src/Toolbars/TubeToolbar.cpp
#include <TubeCAD/UI/Toolbars/TubeToolbar.h>
#include <QAction>
#include <QLabel>

namespace TubeCAD::UI {

TubeToolbar::TubeToolbar(QWidget* parent)
    : QToolBar(tr("Tube Tools"), parent)
{
    setupActions();
    setupParameterWidgets();
    updateActionStates();
}

void TubeToolbar::setupActions() {
    m_newTubeAction = addAction(tr("New Tube"));
    m_newTubeAction->setShortcut(Qt::Key_N);
    connect(m_newTubeAction, &QAction::triggered, this, &TubeToolbar::newTubeRequested);

    m_editTubeAction = addAction(tr("Edit Tube"));
    m_editTubeAction->setShortcut(Qt::Key_E);
    connect(m_editTubeAction, &QAction::triggered, this, &TubeToolbar::editTubeRequested);

    addSeparator();

    m_finishAction = addAction(tr("Finish"));
    m_finishAction->setShortcut(Qt::Key_Return);
    connect(m_finishAction, &QAction::triggered, this, &TubeToolbar::finishTubeRequested);

    m_cancelAction = addAction(tr("Cancel"));
    m_cancelAction->setShortcut(Qt::Key_Escape);
    connect(m_cancelAction, &QAction::triggered, this, &TubeToolbar::cancelTubeRequested);

    addSeparator();

    m_buildAllAction = addAction(tr("Build All"));
    m_buildAllAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    connect(m_buildAllAction, &QAction::triggered, this, &TubeToolbar::buildAllRequested);

    m_trimAction = addAction(tr("Trim"));
    connect(m_trimAction, &QAction::triggered, this, &TubeToolbar::trimIntersectionsRequested);

    auto* detectNodesAction = addAction(tr("Detect Nodes"));
    connect(detectNodesAction, &QAction::triggered, this, &TubeToolbar::detectNodesRequested);

    addSeparator();

    m_autoArcAction = addAction(tr("Auto Arc"));
    m_autoArcAction->setCheckable(true);
    m_autoArcAction->setChecked(true);
    connect(m_autoArcAction, &QAction::toggled, this, &TubeToolbar::autoArcChanged);

    addSeparator();

    auto* exportAction = addAction(tr("Export Bend Data"));
    connect(exportAction, &QAction::triggered, this, &TubeToolbar::exportBendDataRequested);
}

void TubeToolbar::setupParameterWidgets() {
    addSeparator();

    // Outer Diameter
    addWidget(new QLabel(tr("OD:"), this));
    m_odSpinBox = new QDoubleSpinBox(this);
    m_odSpinBox->setRange(1.0, 500.0);
    m_odSpinBox->setSingleStep(0.1);
    m_odSpinBox->setSuffix(" mm");
    m_odSpinBox->setValue(50.8);  // 2"
    m_odSpinBox->setToolTip(tr("Outer Diameter"));
    connect(m_odSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &TubeToolbar::outerDiameterChanged);
    addWidget(m_odSpinBox);

    // Wall Thickness
    addWidget(new QLabel(tr("Wall:"), this));
    m_wtSpinBox = new QDoubleSpinBox(this);
    m_wtSpinBox->setRange(0.1, 50.0);
    m_wtSpinBox->setSingleStep(0.1);
    m_wtSpinBox->setSuffix(" mm");
    m_wtSpinBox->setValue(3.0);
    m_wtSpinBox->setToolTip(tr("Wall Thickness"));
    connect(m_wtSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &TubeToolbar::wallThicknessChanged);
    addWidget(m_wtSpinBox);

    // Bend Radius
    addWidget(new QLabel(tr("BR:"), this));
    m_brSpinBox = new QDoubleSpinBox(this);
    m_brSpinBox->setRange(1.0, 1000.0);
    m_brSpinBox->setSingleStep(1.0);
    m_brSpinBox->setSuffix(" mm");
    m_brSpinBox->setValue(76.2);  // 3"
    m_brSpinBox->setToolTip(tr("Default Bend Radius"));
    connect(m_brSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &TubeToolbar::bendRadiusChanged);
    addWidget(m_brSpinBox);
}

void TubeToolbar::updateActionStates() {
    m_finishAction->setEnabled(m_isDrawing || m_isEditing);
    m_cancelAction->setEnabled(m_isDrawing || m_isEditing);
    m_newTubeAction->setEnabled(!m_isDrawing && !m_isEditing);
    m_editTubeAction->setEnabled(!m_isDrawing && !m_isEditing);
}

void TubeToolbar::setDrawingMode(bool drawing) {
    m_isDrawing = drawing;
    updateActionStates();
}

void TubeToolbar::setEditingMode(bool editing) {
    m_isEditing = editing;
    updateActionStates();
}

double TubeToolbar::outerDiameter() const {
    return m_odSpinBox ? m_odSpinBox->value() : 50.8;
}

double TubeToolbar::wallThickness() const {
    return m_wtSpinBox ? m_wtSpinBox->value() : 3.0;
}

double TubeToolbar::bendRadius() const {
    return m_brSpinBox ? m_brSpinBox->value() : 76.2;
}

bool TubeToolbar::autoArcEnabled() const {
    return m_autoArcAction ? m_autoArcAction->isChecked() : true;
}

void TubeToolbar::setOuterDiameter(double od) {
    if (m_odSpinBox) {
        m_odSpinBox->blockSignals(true);
        m_odSpinBox->setValue(od);
        m_odSpinBox->blockSignals(false);
    }
}

void TubeToolbar::setWallThickness(double wt) {
    if (m_wtSpinBox) {
        m_wtSpinBox->blockSignals(true);
        m_wtSpinBox->setValue(wt);
        m_wtSpinBox->blockSignals(false);
    }
}

void TubeToolbar::setBendRadius(double br) {
    if (m_brSpinBox) {
        m_brSpinBox->blockSignals(true);
        m_brSpinBox->setValue(br);
        m_brSpinBox->blockSignals(false);
    }
}

void TubeToolbar::setAutoArcEnabled(bool enabled) {
    if (m_autoArcAction) {
        m_autoArcAction->blockSignals(true);
        m_autoArcAction->setChecked(enabled);
        m_autoArcAction->blockSignals(false);
    }
}

} // namespace TubeCAD::UI
