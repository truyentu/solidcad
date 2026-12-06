// src/app/StageB3SolidToolsRegistration.h
#pragma once

#include <QString>

namespace TubeCAD::App {
class CommandRegistry;
class IInteractiveTool;
}

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::UI {
class FloatingCommandCard;
}

class SolidToolController;

namespace TubeCAD::AppShell {

void registerStageB3SolidTools(TubeCAD::App::CommandRegistry& registry,
                               TubeCAD::Model::PartDocument* doc);

void syncStageB3CardChips(TubeCAD::App::IInteractiveTool* activeTool,
                          TubeCAD::UI::FloatingCommandCard* card);

bool handleStageB3ChipRemoved(TubeCAD::App::IInteractiveTool* activeTool,
                              TubeCAD::UI::FloatingCommandCard* card,
                              int slotIndex,
                              int chipIndex,
                              QString& outStatusMessage);

bool handleStageB3SelectionIntent(TubeCAD::App::IInteractiveTool* activeTool,
                                  int intentMode,
                                  QString& outStatusMessage);

void handleStageB3PickSlotSelected(TubeCAD::App::IInteractiveTool* activeTool,
                                   int slotIndex);

} // namespace TubeCAD::AppShell
