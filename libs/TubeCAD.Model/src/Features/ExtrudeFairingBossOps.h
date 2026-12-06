// libs/TubeCAD.Model/src/Features/ExtrudeFairingBossOps.h
// Internal Layer 2 companion for UpToBody Fairing Boss with draft, +embed & OuterSkinUntouched hard guard (GB-SF-07 / NEG-02).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>

#include <QString>
#include <TopoDS_Shape.hxx>
#include <gp_Vec.hxx>

#include <vector>

namespace TubeCAD::Model {

class IFeature;

namespace ExtrudeFairingBossOps {

struct UpToBodyExecInput {
    int featureId = 0;
    const Geometry::Plane* sketchPlane = nullptr;
    const TopoDS_Shape* profileShape = nullptr;
    const std::vector<BuiltProfileFace>* builtProfiles = nullptr;
    gp_Vec unitDir = gp_Vec(0, 0, 1);
    double fromOffsetMm = 0.0;
    double draftAngleDeg = 0.0;
    bool draftOutward = false;
    double weldOffsetGapMm = 0.0;
    double upToBodyEmbedMm = 0.0;
    bool enforceOuterSkinUntouched = false;
    bool mergeResult = false;
    IFeature* mergeTargetFeature = nullptr;
    const TopoDS_Shape* fallbackUpToBodyShape = nullptr;
};

struct UpToBodyExecOutput {
    bool ok = false;
    TopoDS_Shape shape;
    FeatureShapeHistory shapeHistory;
    QString errorMessage;
    QString diagnosticCode;
};

UpToBodyExecOutput executeUpToBody(const UpToBodyExecInput& in);

} // namespace ExtrudeFairingBossOps

} // namespace TubeCAD::Model
