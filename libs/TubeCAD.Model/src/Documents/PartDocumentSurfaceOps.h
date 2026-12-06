// libs/TubeCAD.Model/src/Documents/PartDocumentSurfaceOps.h
// Internal companion helpers for Native Path A Surface features in PartDocument (keeps PartDocumentBodies.cpp <= 550 lines).
#pragma once

#include <TubeCAD/Model/Documents/BodyRegistry.h>

#include <TopoDS_Face.hxx>

#include <memory>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::Parametric {
class DependencyGraph;
}

namespace TubeCAD::Model {

class IFeature;
class PartDocument;
class Sketch;

namespace PartDocumentSurfaceOps {

// Hook 1: Detach Surface feature parent pointers on removeFeature/detachFeatureForUndo (slots 17-18).
bool detachRemovedSurfaceFeatureRef(
    IFeature* other,
    IFeature* removedPtr,
    std::vector<std::pair<int, int>>* outDetachedSlots);

// Hook 2: Reattach Surface feature parent pointers on restoreDetachedFeature (slots 17-18).
bool reattachRestoredSurfaceFeatureRef(
    IFeature* other,
    IFeature* restoredPtr,
    int slot);

// Hook 3: Inactive/suppressed/rolled-back parent detection for Surface features.
bool hasInactiveSurfaceParent(
    const IFeature* f,
    const std::unordered_set<int>& inactiveFeatureIds);

// Hook 4: Sketch usage and safe detachment for SurfaceTrimFeature / SplitPanelsFeature.
bool isSketchUsedBySurfaceFeature(const IFeature* f, const Sketch* sketch);
void detachSketchFromSurfaceFeature(IFeature* f, const Sketch* sketch);

// Hook 5: BodyRegistry registration for SubDSurfaceFeature, SurfaceTrimFeature, SplitPanelsFeature.
// Returns true if feature was handled as a Surface feature (caller should `continue`).
bool registerSurfaceFeatureBodies(
    IFeature* f,
    BodyRegistry& registry);

// WARN_MISSING_TOPOREF isolation query & Re-attach API.
std::vector<int> collectMissingTopoRefFeatures(const PartDocument& doc);

bool reattachFeatureReference(
    PartDocument& doc,
    int featureId,
    int newHostFeatureId,
    const TopoDS_Face& newHostFace);

} // namespace PartDocumentSurfaceOps

} // namespace TubeCAD::Model
