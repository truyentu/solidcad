// src/app/CadEvaluateAndSketchPlaneController.cpp
#include "CadEvaluateAndSketchPlaneController.h"

#include "FusionShellController.h"
#include "SectionView3DCapAndGizmo.h"
#include "SolidToolController.h"
#include "TubeFrameController.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QSignalBlocker>
#include <QToolButton>

#include <vtkActor.h>
#include <vtkActorCollection.h>
#include <vtkCallbackCommand.h>
#include <vtkCommand.h>
#include <vtkLODActor.h>
#include <vtkMapper.h>
#include <vtkMapperCollection.h>
#include <vtkNew.h>
#include <vtkPlane.h>
#include <vtkPlaneCollection.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>
#include <vector>

CadEvaluateAndSketchPlaneController::CadEvaluateAndSketchPlaneController(
    TubeCAD::Model::PartDocument* partDocument,
    FusionShellController* fusionShell,
    VTKViewerWidget* vtkWidget,
    SolidToolController* solidController,
    TubeFrameController* tubeController,
    QObject* parent)
    : QObject(parent)
    , m_partDocument(partDocument)
    , m_fusionShell(fusionShell)
    , m_vtkWidget(vtkWidget)
    , m_solidController(solidController)
    , m_tubeController(tubeController)
{
    m_vtkClipPlane = vtkSmartPointer<vtkPlane>::New();
    m_sectionCapGizmo = std::make_unique<TubeCAD::AppShell::SectionView3DCapAndGizmo>(m_vtkWidget, this);
    connect(m_sectionCapGizmo.get(), &TubeCAD::AppShell::SectionView3DCapAndGizmo::offsetDragged,
            this, [this](double newOff) {
        m_sectionOffsetMm = newOff;
        if (m_fusionShell && m_fusionShell->floatingCommandCard() &&
            m_fusionShell->floatingCommandCard()->commandId() == QLatin1String("eval.section_3d")) {
            m_fusionShell->floatingCommandCard()->syncPropertyValue(QStringLiteral("offsetMm"), m_sectionOffsetMm);
            m_fusionShell->floatingCommandCard()->syncPropertyValue(QStringLiteral("offsetSlider"), std::clamp(m_sectionOffsetMm, -250.0, 250.0));
        }
        updateSectionActorsAndClip();
    });
    connect(m_sectionCapGizmo.get(), &TubeCAD::AppShell::SectionView3DCapAndGizmo::customPlanePicked,
            this, [this](const TubeCAD::Geometry::Plane& pl, const QString& lbl) {
        m_customPickedPlane = pl; m_customPickedLabel = lbl;
        m_sectionPlaneIdx = 3; m_sectionOffsetMm = 0.0; m_sectionRotXDeg = 0.0; m_sectionRotYDeg = 0.0;
        updateSectionActorsAndClip();
        bindSection3DCard();
        emit statusMessage(tr("Section plane aligned to %1").arg(lbl));
    });
    connect(m_sectionCapGizmo.get(), &TubeCAD::AppShell::SectionView3DCapAndGizmo::statusMessage,
            this, &CadEvaluateAndSketchPlaneController::statusMessage);

    if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
        auto* card = m_fusionShell->floatingCommandCard();
        connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged,
                this, &CadEvaluateAndSketchPlaneController::onCardPropertyChanged);
        connect(card, &TubeCAD::UI::FloatingCommandCard::pickSlotSelected, this, [this](int) {
            if (m_activeCard == ActiveEvalCard::Section3D && m_sectionCapGizmo) m_sectionCapGizmo->setPickFaceMode(true);
        });
        connect(card, &TubeCAD::UI::FloatingCommandCard::selectionChipRemoved, this, [this](int slotIdx, int chipIdx) {
            if (m_activeCard == ActiveEvalCard::MassProps && slotIdx == 0 && m_massSel.removeChipAt(chipIdx)) {
                refreshMassPropsCardUi();
            }
        });
        connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested,
                this, &CadEvaluateAndSketchPlaneController::onCardCommit);
        connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested,
                this, &CadEvaluateAndSketchPlaneController::onCardCancel);
    }
    if (m_partDocument) {
        connect(m_partDocument, &TubeCAD::Model::PartDocument::recomputeFinished,
                this, &CadEvaluateAndSketchPlaneController::reapplySectionClipIfActive);
    }
    if (m_solidController) {
        connect(m_solidController, &SolidToolController::solidBodyUpdated,
                this, &CadEvaluateAndSketchPlaneController::reapplySectionClipIfActive);
    }
    if (m_tubeController) {
        connect(m_tubeController, &TubeFrameController::assemblyUpdated,
                this, &CadEvaluateAndSketchPlaneController::reapplySectionClipIfActive);
    }
    if (m_fusionShell && m_fusionShell->ribbonBar()) {
        connect(m_fusionShell->ribbonBar(), &TubeCAD::UI::WorkflowRibbonBar::activeTabChanged,
                this, [this](TubeCAD::App::WorkflowTab) {
            if (!m_sectionActive) return;
            if (m_fusionShell && m_fusionShell->ribbonBar()) {
                if (auto* btn = m_fusionShell->ribbonBar()->actionButton(QStringLiteral("eval.section_3d"))) {
                    const QSignalBlocker blocker(btn);
                    btn->setChecked(true);
                }
            }
            reapplySectionClipIfActive();
        });
    }
    if (m_vtkWidget) {
        connect(m_vtkWidget.data(), &VTKViewerWidget::viewportRayPicked,
                this, [this](double ox, double oy, double oz, double dx, double dy, double dz) {
            if (m_activeCard != ActiveEvalCard::MassProps) return;
            const Eigen::Vector3d rayO(ox, oy, oz), rayD(dx, dy, dz);
            if (!rayO.allFinite() || !rayD.allFinite() || rayD.norm() <= 1e-9) return;
            QString msg;
            if (m_massSel.toggleByRay(m_partDocument, m_tubeController, rayO, rayD.normalized(), msg)) {
                refreshMassPropsCardUi();
                if (!msg.isEmpty()) emit statusMessage(msg);
            }
        });
    }
    if (m_vtkWidget && m_vtkWidget->renderWindow()) {
        vtkNew<vtkCallbackCommand> cb;
        cb->SetClientData(this);
        cb->SetCallback([](vtkObject*, unsigned long, void* clientData, void*) {
            auto* self = static_cast<CadEvaluateAndSketchPlaneController*>(clientData);
            if (!self || !self->m_sectionActive || !self->m_vtkWidget || !self->m_vtkClipPlane) return;
            if (vtkActor* fa = self->m_vtkWidget->featureShapeActor(); fa && fa->GetMapper()) {
                auto* planes = fa->GetMapper()->GetClippingPlanes();
                if (!planes || planes->GetNumberOfItems() == 0) {
                    fa->GetMapper()->AddClippingPlane(self->m_vtkClipPlane);
                }
            }
        });
        m_renderStartObserverTag = m_vtkWidget->renderWindow()->AddObserver(vtkCommand::StartEvent, cb);
    }
    qApp->installEventFilter(this);
}

CadEvaluateAndSketchPlaneController::~CadEvaluateAndSketchPlaneController()
{
    if (m_renderStartObserverTag != 0 && m_vtkWidget && m_vtkWidget->renderWindow()) {
        m_vtkWidget->renderWindow()->RemoveObserver(m_renderStartObserverTag);
        m_renderStartObserverTag = 0;
    }
    qApp->removeEventFilter(this);
    setMassPickOverride(false);
    clearSectionClip();
    clearComMarkerActor();
}

bool CadEvaluateAndSketchPlaneController::eventFilter(QObject* watched, QEvent* event)
{
    if (m_activeCard != ActiveEvalCard::None && event &&
        (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
            onCardCancel();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void CadEvaluateAndSketchPlaneController::toggleSectionView3D(bool checked)
{
    if (!checked && m_sectionActive) {
        const bool ownedCard = (m_activeCard == ActiveEvalCard::Section3D);
        m_activeCard = ActiveEvalCard::None;
        m_sectionActive = false;
        clearSectionClip();
        if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setSection3DEnabled(false);
        if (ownedCard && m_fusionShell) m_fusionShell->hideFloatingCommandCard();
        emit statusMessage(tr("3D Section View disabled — full B-Rep & Tube geometry restored"));
        return;
    }
    if (m_beforeOpenCardHook) m_beforeOpenCardHook();
    if (m_solidController && m_solidController->hasActiveTool()) m_solidController->cancelActiveTool();
    if (m_tubeController && m_tubeController->hasActiveTool()) m_tubeController->cancelActiveTool();
    setMassPickOverride(false);
    clearComMarkerActor();

    m_sectionActive = true;
    m_activeCard = ActiveEvalCard::Section3D;
    if (m_fusionShell && m_fusionShell->ribbonBar()) {
        if (auto* btn = m_fusionShell->ribbonBar()->actionButton(QStringLiteral("eval.section_3d"))) btn->setChecked(true);
    }
    if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setSection3DEnabled(true);
    updateSectionActorsAndClip();
    bindSection3DCard();
    emit statusMessage(tr("3D Section View active — drag Offset slider to inspect internal walls & copes"));
}

void CadEvaluateAndSketchPlaneController::openMassPropertiesCard()
{
    if (m_beforeOpenCardHook) m_beforeOpenCardHook();
    if (m_solidController && m_solidController->hasActiveTool()) m_solidController->cancelActiveTool();
    if (m_tubeController && m_tubeController->hasActiveTool()) m_tubeController->cancelActiveTool();
    m_activeCard = ActiveEvalCard::MassProps;
    m_massSel.clear();
    setMassPickOverride(true);
    const auto rep = computeCurrentMassReport();
    updateComMarkerActor(rep);
    bindMassPropsCard();
    emit statusMessage(rep.valid
        ? tr("Mass Properties: %1 kg (%2 g) · Click bodies in 3D to measure individually (empty = All Active)")
              .arg(rep.massKg, 0, 'f', 4).arg(rep.massGrams, 0, 'f', 1)
        : tr("Mass Properties: create at least one 3D solid body or Roll Cage tube first"));
}

void CadEvaluateAndSketchPlaneController::closeEvalCardIfActive()
{
    if (m_activeCard == ActiveEvalCard::None) return;
    if (m_activeCard == ActiveEvalCard::MassProps) {
        setMassPickOverride(false);
        clearComMarkerActor();
    }
    m_activeCard = ActiveEvalCard::None;
}

void CadEvaluateAndSketchPlaneController::bindSection3DCard()
{
    if (!m_fusionShell || !m_fusionShell->floatingCommandCard()) return;
    TubeCAD::App::CommandDescriptor desc;
    desc.id = QStringLiteral("eval.section_3d");
    desc.label = QStringLiteral("Section View 3D");
    desc.iconPath = QStringLiteral("section_3d");

    TubeCAD::App::PropertySchema s;
    s.addField(TubeCAD::App::SegmentedToggleField{
        QStringLiteral("plane"), QStringLiteral("Section Plane"),
        {QStringLiteral("Front (XY)"), QStringLiteral("Top (XZ)"), QStringLiteral("Right (YZ)"),
         m_customPickedLabel.isEmpty() ? QStringLiteral("Custom Datum") : m_customPickedLabel},
        m_sectionPlaneIdx});
    s.addField(TubeCAD::App::PickSlotField{
        QStringLiteral("pickSectionFace"), QStringLiteral("Pick Any B-Rep Face / Datum Plane"),
        0U, m_customPickedPlane.has_value() ? 1 : 0, 1, false});
    s.addField(TubeCAD::App::SliderField{
        QStringLiteral("offsetSlider"), QStringLiteral("Live Slide"), -250.0, 250.0, std::clamp(m_sectionOffsetMm, -250.0, 250.0)});
    s.addField(TubeCAD::App::NumericExprField{
        QStringLiteral("offsetMm"), QStringLiteral("Plane Offset"), QStringLiteral("mm"), -10000.0, 10000.0, 5.0, m_sectionOffsetMm});
    s.addField(TubeCAD::App::SliderField{
        QStringLiteral("rotXDeg"), QStringLiteral("Tilt X (Pitch)"), -90.0, 90.0, std::clamp(m_sectionRotXDeg, -90.0, 90.0)});
    s.addField(TubeCAD::App::SliderField{
        QStringLiteral("rotYDeg"), QStringLiteral("Tilt Y (Yaw)"), -90.0, 90.0, std::clamp(m_sectionRotYDeg, -90.0, 90.0)});
    s.addField(TubeCAD::App::CheckboxField{
        QStringLiteral("showCap"), QStringLiteral("Show Section Cap (Solid Fill)"), m_sectionShowCap});
    s.addField(TubeCAD::App::CheckboxField{
        QStringLiteral("flip"), QStringLiteral("Flip Section Direction"), m_sectionFlip});
    s.addField(TubeCAD::App::CheckboxField{
        QStringLiteral("clipStl"), QStringLiteral("Also Clip Reference STL Mesh"), m_sectionClipStl});
    s.addField(TubeCAD::App::LiveMetricBanner{
        QStringLiteral("sec_status"), QStringLiteral("Section 3D"),
        TubeCAD::App::DiagnosticSeverity::Info,
        QStringLiteral("Offset %1 mm | Pitch %2° Yaw %3° | Cap %4")
            .arg(m_sectionOffsetMm, 0, 'f', 1).arg(m_sectionRotXDeg, 0, 'f', 0).arg(m_sectionRotYDeg, 0, 'f', 0)
            .arg(m_sectionShowCap ? QStringLiteral("ON") : QStringLiteral("OFF"))});

    auto* card = m_fusionShell->floatingCommandCard();
    card->bindSchema(desc, s);
    card->setValidationSummary(TubeCAD::App::ValidationSummary::ok());
    m_fusionShell->showFloatingCommandCard();
}

void CadEvaluateAndSketchPlaneController::bindMassPropsCard()
{
    if (!m_fusionShell || !m_fusionShell->floatingCommandCard()) return;
    TubeCAD::App::CommandDescriptor desc;
    desc.id = QStringLiteral("eval.mass_props"); desc.label = QStringLiteral("Mass Properties"); desc.iconPath = QStringLiteral("mass_props");
    const auto rep = computeCurrentMassReport();

    TubeCAD::App::PropertySchema s;
    s.addField(TubeCAD::App::PickSlotField{
        QStringLiteral("selectedBodies"), QStringLiteral("Selected Bodies (Empty = All Active)"), 0U, 0, 32, false});
    s.addField(TubeCAD::App::SegmentedToggleField{
        QStringLiteral("material"), QStringLiteral("Shop Material"),
        {QStringLiteral("1020 Steel"), QStringLiteral("4130 CrMo"), QStringLiteral("304 SS"),
         QStringLiteral("6061-T6 Al"), QStringLiteral("PETG/PLA"), QStringLiteral("Custom")}, m_materialPresetIdx});
    s.addField(TubeCAD::App::NumericExprField{QStringLiteral("density"), QStringLiteral("Density (g/cm³)"), QString(), 0.05, 25.0, 0.1, m_customDensityGCm3});
    s.addField(TubeCAD::App::CheckboxField{QStringLiteral("includeTubes"), QStringLiteral("Include Roll Cage Tubes"), m_includeRollCageTubes});
    s.addField(TubeCAD::App::CheckboxField{QStringLiteral("copyOnOk"), QStringLiteral("Copy Report to Clipboard on OK"), m_copyReportOnOk});
    s.addField(TubeCAD::App::LiveMetricBanner{
        QStringLiteral("mass_summary"), QStringLiteral("Results"),
        rep.valid ? TubeCAD::App::DiagnosticSeverity::Info : TubeCAD::App::DiagnosticSeverity::Warning, m_massSel.formatBanner(rep)});

    auto* card = m_fusionShell->floatingCommandCard();
    card->bindSchema(desc, s);
    const auto chips = m_massSel.chipLabels(m_partDocument, m_tubeController);
    card->setPickSlotCount(0, static_cast<int>(chips.size()));
    card->setSelectionChips(0, chips);
    card->setValidationSummary(TubeCAD::App::ValidationSummary::ok());
    m_fusionShell->showFloatingCommandCard();
}

void CadEvaluateAndSketchPlaneController::onCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (m_activeCard == ActiveEvalCard::None) return;
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    if (!card) return;

    if (m_activeCard == ActiveEvalCard::Section3D && card->commandId() == QLatin1String("eval.section_3d")) {
        if (key == QLatin1String("plane")) { m_sectionPlaneIdx = std::clamp(value.toInt(), 0, 3); m_sectionRotXDeg = m_sectionRotYDeg = 0.0; }
        else if (key == QLatin1String("offsetSlider")) {
            m_sectionOffsetMm = value.toDouble();
            card->syncPropertyValue(QStringLiteral("offsetMm"), m_sectionOffsetMm);
        } else if (key == QLatin1String("offsetMm")) {
            auto parsed = TubeCAD::App::NumericExprParser::evaluateMm(value.toString(), QStringLiteral("mm"));
            if (parsed.has_value()) m_sectionOffsetMm = *parsed;
        } else if (key == QLatin1String("rotXDeg")) m_sectionRotXDeg = std::clamp(value.toDouble(), -90.0, 90.0);
        else if (key == QLatin1String("rotYDeg")) m_sectionRotYDeg = std::clamp(value.toDouble(), -90.0, 90.0);
        else if (key == QLatin1String("showCap")) m_sectionShowCap = value.toBool();
        else if (key == QLatin1String("flip")) m_sectionFlip = value.toBool();
        else if (key == QLatin1String("clipStl")) m_sectionClipStl = value.toBool();
        updateSectionActorsAndClip();
        card->setLiveMetric(QStringLiteral("sec_status"),
            QStringLiteral("Offset %1 mm | Pitch %2° Yaw %3° | Cap %4")
                .arg(m_sectionOffsetMm, 0, 'f', 1).arg(m_sectionRotXDeg, 0, 'f', 0).arg(m_sectionRotYDeg, 0, 'f', 0)
                .arg(m_sectionShowCap ? QStringLiteral("ON") : QStringLiteral("OFF")),
            TubeCAD::App::DiagnosticSeverity::Info);
        return;
    }

    if (m_activeCard == ActiveEvalCard::MassProps && card->commandId() == QLatin1String("eval.mass_props")) {
        if (key == QLatin1String("material")) {
            m_materialPresetIdx = std::clamp(value.toInt(), 0, 5);
            const auto preset = static_cast<TubeCAD::Model::ShopMaterialPreset>(m_materialPresetIdx);
            if (preset != TubeCAD::Model::ShopMaterialPreset::Custom) {
                m_customDensityGCm3 = TubeCAD::Model::MassPropertiesCalculator::presetDensityGCm3(preset);
                card->syncPropertyValue(QStringLiteral("density"), m_customDensityGCm3);
            }
        } else if (key == QLatin1String("density")) {
            bool ok = false; const double d = value.toDouble(&ok);
            if (ok && d > 0.01) { m_customDensityGCm3 = d; m_materialPresetIdx = 5; }
        } else if (key == QLatin1String("includeTubes")) m_includeRollCageTubes = value.toBool();
        else if (key == QLatin1String("copyOnOk")) m_copyReportOnOk = value.toBool();

        refreshMassPropsCardUi();
    }
}

void CadEvaluateAndSketchPlaneController::onCardCommit()
{
    if (m_activeCard == ActiveEvalCard::None) return;
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    if (!card) return;
    if (m_activeCard == ActiveEvalCard::Section3D && card->commandId() == QLatin1String("eval.section_3d")) {
        m_activeCard = ActiveEvalCard::None;
        m_fusionShell->hideFloatingCommandCard();
        emit statusMessage(tr("3D Section View kept active (click 'Section 3D' again to turn off)"));
        return;
    }
    if (m_activeCard == ActiveEvalCard::MassProps && card->commandId() == QLatin1String("eval.mass_props")) {
        const auto rep = computeCurrentMassReport();
        if (m_copyReportOnOk && rep.valid && QGuiApplication::clipboard()) {
            const auto preset = static_cast<TubeCAD::Model::ShopMaterialPreset>(m_materialPresetIdx);
            QGuiApplication::clipboard()->setText(rep.formatClipboardReport(
                TubeCAD::Model::MassPropertiesCalculator::presetDisplayName(preset)));
            emit statusMessage(tr("Mass Properties (%1 kg) copied to clipboard").arg(rep.massKg, 0, 'f', 4));
        }
        m_activeCard = ActiveEvalCard::None;
        setMassPickOverride(false);
        clearComMarkerActor();
        m_fusionShell->hideFloatingCommandCard();
    }
}

void CadEvaluateAndSketchPlaneController::onCardCancel()
{
    if (m_activeCard == ActiveEvalCard::None) return;
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    if (!card) return;
    if (m_activeCard == ActiveEvalCard::Section3D && card->commandId() == QLatin1String("eval.section_3d")) {
        m_activeCard = ActiveEvalCard::None;
        m_sectionActive = false;
        clearSectionClip();
        if (m_fusionShell->ribbonBar()) {
            if (auto* btn = m_fusionShell->ribbonBar()->actionButton(QStringLiteral("eval.section_3d"))) btn->setChecked(false);
        }
        if (m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setSection3DEnabled(false);
        m_fusionShell->hideFloatingCommandCard();
        emit statusMessage(tr("3D Section View closed — full geometry restored"));
        return;
    }
    if (m_activeCard == ActiveEvalCard::MassProps && card->commandId() == QLatin1String("eval.mass_props")) {
        m_activeCard = ActiveEvalCard::None;
        setMassPickOverride(false);
        clearComMarkerActor();
        m_fusionShell->hideFloatingCommandCard();
    }
}

void CadEvaluateAndSketchPlaneController::setReferencePlaneVisualizer(ReferencePlaneVisualizer* rpv)
{
    if (m_sectionCapGizmo) m_sectionCapGizmo->setReferencePlaneVisualizer(rpv);
}

TubeCAD::Geometry::Plane CadEvaluateAndSketchPlaneController::resolveSectionPlane() const
{
    TubeCAD::Geometry::Plane base = TubeCAD::Geometry::Plane::XY();
    if (m_sectionPlaneIdx == 1) base = TubeCAD::Geometry::Plane::XZ();
    else if (m_sectionPlaneIdx == 2) base = TubeCAD::Geometry::Plane::YZ();
    else if (m_sectionPlaneIdx == 3) {
        if (m_customPickedPlane.has_value()) base = *m_customPickedPlane;
        else if (m_partDocument) {
            for (const auto& rp : m_partDocument->referencePlanes()) {
                if (!rp.isDefault) { base = rp.plane; break; }
            }
        }
    }
    return TubeCAD::AppShell::SectionView3DCapAndGizmo::computeOrientedSectionPlane(
        base, m_sectionOffsetMm, m_sectionRotXDeg, m_sectionRotYDeg, m_sectionFlip);
}

void CadEvaluateAndSketchPlaneController::reapplySectionClipIfActive()
{
    if (m_sectionActive) updateSectionActorsAndClip();
}

void CadEvaluateAndSketchPlaneController::updateSectionActorsAndClip()
{
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!ren || !m_vtkClipPlane) return;

    const auto pl = resolveSectionPlane();
    const auto o = pl.origin();
    const auto n = pl.normal();
    m_vtkClipPlane->SetOrigin(o.x(), o.y(), o.z());
    m_vtkClipPlane->SetNormal(-n.x(), -n.y(), -n.z());

    std::vector<TopoDS_Shape> tubeShapes;
    if (m_tubeController && m_tubeController->session()) {
        for (const auto& m : m_tubeController->session()->assembly.members()) {
            if (!m.activeShape().IsNull()) tubeShapes.push_back(m.activeShape());
        }
    }
    if (m_sectionCapGizmo) {
        m_sectionCapGizmo->updateVisuals(pl, m_sectionShowCap, m_partDocument, tubeShapes, m_sectionOffsetMm);
    }

    vtkActor* stlActor = m_vtkWidget->meshActor();
    vtkActor* featActor = m_vtkWidget->featureShapeActor();
    if (vtkActorCollection* actors = ren->GetActors()) {
        actors->InitTraversal();
        while (vtkActor* act = actors->GetNextActor()) {
            if (!act || act == m_comSphereActor.Get() || act == m_comCrossActor.Get() ||
                (m_sectionCapGizmo && m_sectionCapGizmo->isOwnedActor(act))) {
                continue;
            }
            vtkMapper* mapper = act->GetMapper();
            if (!mapper) continue;
            mapper->RemoveAllClippingPlanes();
            if (act == stlActor) {
                if (auto* lod = vtkLODActor::SafeDownCast(act); lod && lod->GetLODMappers()) {
                    lod->GetLODMappers()->InitTraversal();
                    while (vtkMapper* lm = lod->GetLODMappers()->GetNextItem()) {
                        lm->RemoveAllClippingPlanes();
                        if (m_sectionClipStl) lm->AddClippingPlane(m_vtkClipPlane);
                    }
                }
                if (m_sectionClipStl) mapper->AddClippingPlane(m_vtkClipPlane);
                continue;
            }
            if (act != featActor && act->GetProperty() && act->GetProperty()->GetOpacity() < 0.72) continue;
            if (auto* pd = vtkPolyData::SafeDownCast(mapper->GetInput());
                act != featActor && pd && pd->GetNumberOfPolys() == 0 && pd->GetNumberOfLines() > 0) continue;
            mapper->AddClippingPlane(m_vtkClipPlane);
        }
    }
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}

void CadEvaluateAndSketchPlaneController::clearSectionClip()
{
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!ren) return;
    if (vtkActorCollection* actors = ren->GetActors()) {
        actors->InitTraversal();
        while (vtkActor* act = actors->GetNextActor()) {
            if (!act) continue;
            if (act->GetMapper()) act->GetMapper()->RemoveAllClippingPlanes();
            if (auto* lod = vtkLODActor::SafeDownCast(act); lod && lod->GetLODMappers()) {
                lod->GetLODMappers()->InitTraversal();
                while (vtkMapper* lm = lod->GetLODMappers()->GetNextItem()) lm->RemoveAllClippingPlanes();
            }
        }
    }
    if (m_sectionCapGizmo) m_sectionCapGizmo->clearVisuals();
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}

void CadEvaluateAndSketchPlaneController::setMassPickOverride(bool active)
{
    if (!m_vtkWidget) { m_massPickOverrideActive = false; return; }
    if (active && !m_massPickOverrideActive) {
        m_massPrevPickingEnabled = m_vtkWidget->isPickingEnabled();
        m_massPickOverrideActive = true;
        m_vtkWidget->setPickingEnabled(true);
        m_vtkWidget->setRawRayPickMode(true);
    } else if (!active && m_massPickOverrideActive) {
        m_vtkWidget->setRawRayPickMode(false);
        m_vtkWidget->setPickingEnabled(m_massPrevPickingEnabled);
        m_massPickOverrideActive = false;
    }
}

void CadEvaluateAndSketchPlaneController::refreshMassPropsCardUi()
{
    const auto rep = computeCurrentMassReport();
    updateComMarkerActor(rep);
    if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
        const auto chips = m_massSel.chipLabels(m_partDocument, m_tubeController);
        card->setPickSlotCount(0, static_cast<int>(chips.size()));
        card->setSelectionChips(0, chips);
        card->setLiveMetric(QStringLiteral("mass_summary"), m_massSel.formatBanner(rep),
            rep.valid ? TubeCAD::App::DiagnosticSeverity::Info : TubeCAD::App::DiagnosticSeverity::Warning);
    }
}

TubeCAD::Model::MassPropertiesReport CadEvaluateAndSketchPlaneController::computeCurrentMassReport() const
{
    return m_massSel.computeReport(m_partDocument, m_tubeController, m_customDensityGCm3, m_includeRollCageTubes);
}

void CadEvaluateAndSketchPlaneController::updateComMarkerActor(const TubeCAD::Model::MassPropertiesReport& rep)
{
    TubeCAD::AppShell::MassPropertiesSelectionOps::updateComActors(
        m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr, m_comSphereActor, m_comCrossActor, rep);
}

void CadEvaluateAndSketchPlaneController::clearComMarkerActor()
{
    TubeCAD::AppShell::MassPropertiesSelectionOps::clearComActors(
        m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr, m_comSphereActor, m_comCrossActor);
}
