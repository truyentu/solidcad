// libs/TubeCAD.Workspace/src/WebSceneSurfaceTessellator.h
// Layer 2 headless TCMS v1 Surface/Sub-D entity styling & crease/heatmap/keep-out overlays (ZERO VTK/QtGui).
#pragma once

#include "WebSceneTessellatorInternal.h"

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>

#include <cstdint>
#include <vector>

namespace TubeCAD::Workspace::detail {

// Adjusts mesh deflection ONLY for dense multi-patch Surface/Sub-D entities so non-surface solids/tubes keep exact caller deflection.
void adjustSurfaceTessDeflection(const CadWorkspaceDocument* ws,
                                 const BodyWingedGraph& graph,
                                 double& ioLinDefl,
                                 double& ioAngDefl);

// Applies Surface/Sub-D/SurfaceShell entityFlags (bit5=32U isSurfaceSubD, bit6=64U isSurfaceShell)
// and per-role RGBA8 face colors (OuterSkin teal, OpenShell cyan, FlatPad emerald, Flange amber).
void applySurfaceEntityStyling(const CadWorkspaceDocument& ws,
                               std::vector<TcmsEntityRecord>& ioEntityRecs,
                               std::vector<TcmsFaceSlotRecord>& ioFaceSlots);

// Appends Surface/Sub-D 3D BEDG overlay segments for sharp creases (edgeFlags bit4 = 16U),
// Keep-Out violation / Wheel-Arch envelopes (bit5 = 32U), and deviation heatmap markers (bit6 = 64U).
void appendSurfaceTcmsOverlayEdges(const CadWorkspaceDocument& ws,
                                   StringPoolBuilder& strPool,
                                   const std::vector<TcmsEntityRecord>& entityRecs,
                                   std::vector<TcmsEdgeSlotRecord>& ioEdgeSlots,
                                   std::vector<float>& ioSegPositions,
                                   std::vector<std::uint32_t>& ioSegToEdgeSlot,
                                   SceneBoundsAccumulator* outBounds);

} // namespace TubeCAD::Workspace::detail
