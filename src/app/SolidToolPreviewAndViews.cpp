/**
 * @file SolidToolPreviewAndViews.cpp
 * @brief Implements SolidToolController In-Place modified-body preview, Generated-face highlights, and Browser/Tree sync
 */

#include "SolidToolController.h"

#include "FusionShellController.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/WrenchClearanceOverlay.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <solid/HoleWizardTool.h>
#include <solid/SolidToolHelpers.h>
#include <QTreeWidgetItem>
#include <type_traits>
#endif

void SolidToolController::syncLiveMetricBanner()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    auto* tool = m_coordinator ? m_coordinator->activeTool() : nullptr;
    if (const auto* metrics = (card && tool) ? dynamic_cast<const TubeCAD::App::ISolidToolMetrics*>(tool) : nullptr) {
        card->setLiveMetric(QStringLiteral("status"), metrics->liveMetricText(), metrics->liveMetricSeverity());
    }
#endif
}

void SolidToolController::syncCardProperties()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_coordinator || !m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    const auto* metrics = dynamic_cast<const TubeCAD::App::ISolidToolMetrics*>(m_coordinator->activeTool());
    if (!card || !metrics) return;
    for (const auto& [key, propVal] : metrics->syncedCardProperties()) {
        std::visit([card, &key](const auto& v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (!std::is_same_v<T, std::vector<TubeCAD::App::PickHit>>) {
                card->syncPropertyValue(key, QVariant::fromValue(v));
            } else {
                card->setPickSlotCount(0, static_cast<int>(v.size()));
            }
        }, propVal);
    }
#endif
}

void SolidToolController::syncWrenchPreview()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* active = m_coordinator ? m_coordinator->activeTool() : nullptr;
    const auto* metrics = dynamic_cast<const TubeCAD::App::ISolidToolMetrics*>(active);
    int replacedFeatId = -1;
    if (metrics && metrics->replacesTargetBodyInPreview(&replacedFeatId)) {
        bool isCut = false;
        const TopoDS_Shape modBody = metrics->buildPreviewShape(isCut);
        if (!modBody.IsNull() && m_partDocument && m_vtkWidget) {
            BRep_Builder bb;
            TopoDS_Compound comp;
            bb.MakeCompound(comp);
            TopoDS_Shape single = modBody;
            int count = 1;
            bb.Add(comp, modBody);
            for (const auto& b : m_partDocument->bodyRegistry().activeBodies()) {
                if (b.sourceFeatureId != replacedFeatId && !b.shape.IsNull() && !m_hiddenBodyIds.count(b.bodyId)) {
                    bb.Add(comp, b.shape);
                    ++count;
                }
            }
            m_vtkWidget->setPartDocumentShape(count == 1 ? single : TopoDS_Shape(comp));
            m_vtkWidget->setFeatureShapeVisible(true);
            m_inPlacePreviewActive = true;
            if (m_featurePreviewOverlay) {
                m_featurePreviewOverlay->setPreviewShape(metrics->buildHighlightedFacesShape(), false, true);
            }
        } else {
            if (m_inPlacePreviewActive) {
                m_inPlacePreviewActive = false;
                applyVisibleBodiesToViewport(false);
            }
            if (m_featurePreviewOverlay) {
                m_featurePreviewOverlay->setPreviewShape(TopoDS_Shape(), false, false);
            }
        }
    } else {
        if (m_inPlacePreviewActive) {
            m_inPlacePreviewActive = false;
            applyVisibleBodiesToViewport(false);
        }
        if (m_featurePreviewOverlay) {
            bool isCut = false;
            m_featurePreviewOverlay->setPreviewShape(
                metrics ? metrics->buildPreviewShape(isCut) : TopoDS_Shape(), isCut, false);
        }
    }

    if (!m_wrenchOverlay) return;
    const auto* holeTool = dynamic_cast<const TubeCAD::App::HoleWizardTool*>(active);
    if (!holeTool) { m_wrenchOverlay->clear(); return; }
    const auto ps = holeTool->previewState();
    if (!ps.valid) { m_wrenchOverlay->clear(); return; }
    m_wrenchOverlay->update(ps.origin, ps.axis, ps.socketRadiusMm, ps.socketLengthMm, ps.collision);
#endif
}

void SolidToolController::applyVisibleBodiesToViewport(bool resetViewIfFirstBody)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_partDocument || !m_vtkWidget) return;
    std::unordered_set<int> liveIds;
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    TopoDS_Shape singleShape;
    int visibleCount = 0;
    for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
        liveIds.insert(body.bodyId);
        if (!body.shape.IsNull() && !m_hiddenBodyIds.count(body.bodyId)) {
            builder.Add(compound, body.shape);
            singleShape = body.shape;
            ++visibleCount;
        }
    }
    for (auto it = m_hiddenBodyIds.begin(); it != m_hiddenBodyIds.end();) {
        if (liveIds.count(*it)) ++it;
        else it = m_hiddenBodyIds.erase(it);
    }
    if (visibleCount > 0) {
        m_vtkWidget->setPartDocumentShape(visibleCount == 1 ? singleShape : TopoDS_Shape(compound));
        m_vtkWidget->setFeatureShapeVisible(true);
        if (resetViewIfFirstBody && (!m_scanState || !m_scanState->hasRawMesh())) {
            m_vtkWidget->setViewIsometric();
            m_vtkWidget->resetCamera();
        }
    } else {
        m_vtkWidget->setFeatureShapeVisible(false);
    }
#else
    Q_UNUSED(resetViewIfFirstBody);
#endif
}

void SolidToolController::refreshDocumentViews(bool resetViewIfFirstBody)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_partDocument) return;
    m_inPlacePreviewActive = false;
    applyVisibleBodiesToViewport(resetViewIfFirstBody);
    auto* browser = m_fusionShell ? m_fusionShell->sceneBrowser() : nullptr;
    auto* timeline = m_fusionShell ? m_fusionShell->timelineBar() : nullptr;
    if (browser) {
        using Cat = TubeCAD::UI::SceneBrowserPanel::Category;
        bool hadBentStep = false, bentVis = true, bentLocked = false;
        QString bentLabel;
        if (QTreeWidgetItem* bentItem = browser->findItem(QStringLiteral("bent_step"))) {
            hadBentStep = true;
            bentLabel = bentItem->text(0);
            bentVis = (bentItem->checkState(1) == Qt::Checked);
            bentLocked = (bentItem->checkState(2) == Qt::Checked);
        }
        browser->clearCategory(Cat::SolidBodies);
        if (hadBentStep) browser->addItem(Cat::SolidBodies, QStringLiteral("bent_step"), bentLabel, bentVis, bentLocked);
        for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
            browser->addItem(Cat::SolidBodies, QStringLiteral("body_%1").arg(body.bodyId),
                             body.name, !m_hiddenBodyIds.count(body.bodyId), false);
        }
    }
    for (auto* feat : m_partDocument->features()) {
        if (!feat) continue;
        if (m_featureTreeWidget) m_featureTreeWidget->updateFeature(feat->id());
        if (timeline && !feat->isSuppressed() && feat->hasShape()) {
            timeline->setSelectedNode(QStringLiteral("feature_%1").arg(feat->id()));
        }
    }
    emit solidBodyUpdated();
#else
    Q_UNUSED(resetViewIfFirstBody);
#endif
}
