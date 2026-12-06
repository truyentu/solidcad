// libs/TubeCAD.Workspace/src/VerifierLoopDfmHardening.h
// Internal Layer 2 P0-3 DFM hardening helpers: Universal DIN 3124 Bolt-Hole, Adaptive 2-Pass STL Clearance & Class-A TIG 360.
#pragma once

#include <TubeCAD/Model/Documents/BodyRegistry.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/TubeCore/TubeDfmClearance.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

#include <utility>
#include <vector>

namespace TubeCAD::Workspace::detail {

struct CheckedBoltHoleEntry {
    Eigen::Vector3d entryPointWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d outwardAxisWorld = Eigen::Vector3d::UnitZ();
    double coveredDepthMm = 0.0;
    bool throughAll = false;
    double headRecessDepthMm = 0.0;
};

int effectiveMaxTigBlockedPoints(const TubeCore::TubeFrameMember& branch,
                                 const TubeCore::TubeFrameMember& header,
                                 const VerifyOptions& opts,
                                 bool* outIsClassA = nullptr);

double evaluateAdaptiveStlClearance(const std::vector<TopoDS_Shape>& allCandidateShapes,
                                    const TubeCore::StlClearanceContext& stlCtx,
                                    const VerifyOptions& opts,
                                    SandboxVerifyReport& rep);

double evaluateUniversalCylindricalBoltHoles(
    const std::vector<Model::SolidBodyRecord>& activeBodies,
    const std::vector<CheckedBoltHoleEntry>& alreadyChecked,
    const Model::StlExtrudeTarget* stlWrenchTarget,
    const std::vector<TopoDS_Shape>& wrenchObstacles,
    SandboxVerifyReport& rep,
    const QString& sourcePrefix = QStringLiteral("B"));

} // namespace TubeCAD::Workspace::detail
