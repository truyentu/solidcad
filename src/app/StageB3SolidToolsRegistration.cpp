// src/app/StageB3SolidToolsRegistration.cpp
#include "StageB3SolidToolsRegistration.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <solid/CombineBodiesTool.h>
#include <solid/FilletChamferTool.h>
#include <solid/Mirror3DTool.h>
#include <solid/MoveCopyBodyTool.h>
#include <solid/SolidModifyTools.h>
#include <solid/SolidPatternTransformTools.h>

#include <QPointer>
#include <memory>
#endif

namespace TubeCAD::AppShell {

void registerStageB3SolidTools(TubeCAD::App::CommandRegistry& registry,
                               TubeCAD::Model::PartDocument* doc)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    const QPointer<TubeCAD::Model::PartDocument> docPtr(doc);
    registry.registerTool([docPtr]() {
        return std::make_unique<TubeCAD::App::CombineBodiesTool>(docPtr.data());
    });
    registry.registerTool([docPtr]() {
        return std::make_unique<TubeCAD::App::Mirror3DTool>(docPtr.data());
    });
#else
    Q_UNUSED(registry); Q_UNUSED(doc);
#endif
}

void syncStageB3CardChips(TubeCAD::App::IInteractiveTool* activeTool,
                          TubeCAD::UI::FloatingCommandCard* card)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!activeTool || !card) return;
    if (auto* comb = dynamic_cast<TubeCAD::App::CombineBodiesTool*>(activeTool)) {
        const auto mainChips = comb->mainChipLabels();
        const auto toolChips = comb->toolChipLabels();
        card->setPickSlotCount(0, static_cast<int>(mainChips.size()));
        card->setSelectionChips(0, mainChips);
        card->setPickSlotCount(1, static_cast<int>(toolChips.size()));
        card->setSelectionChips(1, toolChips);
        card->setActivePickSlot(comb->activeSlot());
    } else if (auto* mir = dynamic_cast<TubeCAD::App::Mirror3DTool*>(activeTool)) {
        const auto pChips = mir->planeChipLabels();
        const auto tChips = mir->targetChipLabels();
        card->setPickSlotCount(0, static_cast<int>(pChips.size()));
        card->setSelectionChips(0, pChips);
        card->setPickSlotCount(1, static_cast<int>(tChips.size()));
        card->setSelectionChips(1, tChips);
    } else if (auto* pat = dynamic_cast<TubeCAD::App::Pattern3DTool*>(activeTool)) {
        const auto aChips = pat->axisChipLabels();
        const auto tChips = pat->targetChipLabels();
        const auto sChips = pat->skipChipLabels();
        card->setPickSlotCount(0, static_cast<int>(aChips.size()));
        card->setSelectionChips(0, aChips);
        card->setPickSlotCount(1, static_cast<int>(tChips.size()));
        card->setSelectionChips(1, tChips);
        card->setPickSlotCount(2, static_cast<int>(sChips.size()));
        card->setSelectionChips(2, sChips);
    } else if (auto* fc = dynamic_cast<TubeCAD::App::FilletChamferTool*>(activeTool)) {
        const auto chips = fc->chipLabels();
        card->setPickSlotCount(0, static_cast<int>(chips.size()));
        card->setSelectionChips(0, chips);
    } else if (auto* sh = dynamic_cast<TubeCAD::App::ShellTool*>(activeTool)) {
        const auto chips = sh->chipLabels();
        card->setPickSlotCount(0, static_cast<int>(chips.size()));
        card->setSelectionChips(0, chips);
    } else if (auto* off = dynamic_cast<TubeCAD::App::OffsetFaceTool*>(activeTool)) {
        const auto chips = off->chipLabels();
        card->setPickSlotCount(0, static_cast<int>(chips.size()));
        card->setSelectionChips(0, chips);
    } else if (auto* xf = dynamic_cast<TubeCAD::App::TransformBodyTool*>(activeTool)) {
        const auto bChips = xf->bodyChipLabels();
        const auto fChips = xf->fromChipLabels();
        const auto tChips = xf->toChipLabels();
        card->setPickSlotCount(0, static_cast<int>(bChips.size()));
        card->setSelectionChips(0, bChips);
        card->setPickSlotCount(1, static_cast<int>(fChips.size()));
        card->setSelectionChips(1, fChips);
        card->setPickSlotCount(2, static_cast<int>(tChips.size()));
        card->setSelectionChips(2, tChips);
    }
#else
    Q_UNUSED(activeTool); Q_UNUSED(card);
#endif
}

bool handleStageB3ChipRemoved(TubeCAD::App::IInteractiveTool* activeTool,
                              TubeCAD::UI::FloatingCommandCard* card,
                              int slotIndex,
                              int chipIndex,
                              QString& outStatusMessage)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!activeTool) return false;
    auto finalize = [&](const auto* tool, const QString& msg) {
        syncStageB3CardChips(activeTool, card);
        if (card) {
            card->setValidationSummary(tool->validate());
            card->setLiveMetric(QStringLiteral("status"), tool->liveMetricText(), tool->liveMetricSeverity());
        }
        outStatusMessage = msg;
        return true;
    };
    if (auto* comb = dynamic_cast<TubeCAD::App::CombineBodiesTool*>(activeTool)) {
        if (comb->removeChipAt(slotIndex, chipIndex)) return finalize(comb, QStringLiteral("Combine Bodies: removed selection chip"));
    } else if (auto* mir = dynamic_cast<TubeCAD::App::Mirror3DTool*>(activeTool)) {
        if (mir->removeChipAt(slotIndex, chipIndex)) return finalize(mir, QStringLiteral("Mirror 3D: removed selection chip"));
    } else if (auto* pat = dynamic_cast<TubeCAD::App::Pattern3DTool*>(activeTool)) {
        if (pat->removeChipAt(slotIndex, chipIndex)) return finalize(pat, QStringLiteral("Pattern 3D: removed selection chip"));
    } else if (auto* fc = dynamic_cast<TubeCAD::App::FilletChamferTool*>(activeTool)) {
        if (fc->removeChipAt(slotIndex, chipIndex)) return finalize(fc, QStringLiteral("Fillet / Chamfer: removed selected edge/face"));
    } else if (auto* sh = dynamic_cast<TubeCAD::App::ShellTool*>(activeTool)) {
        if (sh->removeChipAt(slotIndex, chipIndex)) return finalize(sh, QStringLiteral("Shell: removed open face chip"));
    } else if (auto* off = dynamic_cast<TubeCAD::App::OffsetFaceTool*>(activeTool)) {
        if (off->removeChipAt(slotIndex, chipIndex)) return finalize(off, QStringLiteral("Offset Face: removed face chip"));
    } else if (auto* xf = dynamic_cast<TubeCAD::App::TransformBodyTool*>(activeTool)) {
        if (xf->removeChipAt(slotIndex, chipIndex)) return finalize(xf, QStringLiteral("Move / Copy Body: removed selection chip"));
    }
#else
    Q_UNUSED(activeTool); Q_UNUSED(card); Q_UNUSED(slotIndex); Q_UNUSED(chipIndex); Q_UNUSED(outStatusMessage);
#endif
    return false;
}

bool handleStageB3SelectionIntent(TubeCAD::App::IInteractiveTool* activeTool,
                                  int intentMode,
                                  QString& outStatusMessage)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (auto* fc = dynamic_cast<TubeCAD::App::FilletChamferTool*>(activeTool)) {
        fc->setSelectionIntentMode(intentMode);
        outStatusMessage = (intentMode == 2)
            ? QStringLiteral("Selection Intent: Face Loop — click any planar face to select all boundary edges")
            : ((intentMode == 1) ? QStringLiteral("Selection Intent: Tangent Chain")
                                 : QStringLiteral("Selection Intent: Single Edge"));
        return true;
    }
#else
    Q_UNUSED(activeTool); Q_UNUSED(intentMode); Q_UNUSED(outStatusMessage);
#endif
    return false;
}

void handleStageB3PickSlotSelected(TubeCAD::App::IInteractiveTool* activeTool,
                                   int slotIndex)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (auto* comb = dynamic_cast<TubeCAD::App::CombineBodiesTool*>(activeTool)) {
        comb->setActiveSlot(slotIndex);
    } else if (auto* mir = dynamic_cast<TubeCAD::App::Mirror3DTool*>(activeTool)) {
        mir->setActiveSlot(slotIndex);
    } else if (auto* pat = dynamic_cast<TubeCAD::App::Pattern3DTool*>(activeTool)) {
        pat->setActiveSlot(slotIndex);
    } else if (auto* xf = dynamic_cast<TubeCAD::App::TransformBodyTool*>(activeTool)) {
        xf->setActiveSlot(slotIndex);
    }
#else
    Q_UNUSED(activeTool); Q_UNUSED(slotIndex);
#endif
}

} // namespace TubeCAD::AppShell
