/**
 * @file Instant3DManipulatorInternal.h
 * @brief Shared internal helpers between Instant3DManipulatorOps.cpp and Instant3DManipulatorCommit.cpp
 */

#pragma once

#include "Instant3DManipulatorOps.h"

namespace TubeCAD::Model {
class Sketch;
}

namespace TubeCAD::AppShell::Detail {

Eigen::Vector3d sketchProfileAnchor3D(const TubeCAD::Model::Sketch& sk);

void resolveDepth1AndFlip(const Instant3DHandleSpec& startSpec,
                          double snappedVal,
                          double& outDepth,
                          bool& outFlip);

bool applyParamToExistingFeature(TubeCAD::Model::PartDocument* doc,
                                 const Instant3DHandleSpec& spec,
                                 double val,
                                 bool flipOverride,
                                 bool useFlipOverride);

} // namespace TubeCAD::AppShell::Detail
