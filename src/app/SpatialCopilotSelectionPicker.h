// src/app/SpatialCopilotSelectionPicker.h
// Pure headless closest-hit viewport raycast (min-W front face, E14 lastFeatureId, SHS/RHS tube tag)
// and Ctrl+Click multi-pick merger for AI Co-Pilot v2 Live Context.
#pragma once

#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <Eigen/Core>

#include <cstddef>
#include <optional>
#include <vector>

namespace TubeCAD::AppShell {

std::optional<Workspace::ActiveSelectionHint> pickCopilotViewportEntity(
    const Workspace::CadWorkspaceDocument& ws,
    const Eigen::Vector3d& rayO,
    const Eigen::Vector3d& rayD,
    double edgeTolMm = 3.0);

std::vector<Workspace::ActiveSelectionHint> mergeCopilotSelectionHints(
    const std::vector<Workspace::ActiveSelectionHint>& current,
    const Workspace::ActiveSelectionHint& picked,
    bool ctrlHeld,
    std::size_t maxItems = 8);

} // namespace TubeCAD::AppShell
