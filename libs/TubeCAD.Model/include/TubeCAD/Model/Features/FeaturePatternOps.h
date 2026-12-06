// libs/TubeCAD.Model/include/TubeCAD/Model/Features/FeaturePatternOps.h
// Layer 2 pure OCCT 7.9.0 Pattern3D transform builder & Feature-Scope replay ops (0% VTK / QtGui).
#pragma once

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>
#include <gp_Trsf.hxx>

#include <vector>

namespace TubeCAD::Model {

struct PatternInstanceTransform {
    int flatIndex = 0;
    gp_Trsf trsf;
    bool isMirror = false;
};

struct PatternInstanceMarker {
    int flatIndex = 0;
    Eigen::Vector3d centerWorld = Eigen::Vector3d::Zero();
    bool skipped = false;
};

class FeaturePatternOps {
public:
    static double signedVolume(const TopoDS_Shape& shape);
    static bool ensureValidPositiveSolid(TopoDS_Shape& shape);

    static bool safeTransformShape(const TopoDS_Shape& src,
                                   const gp_Trsf& trsf,
                                   bool isMirror,
                                   TopoDS_Shape& outShape);

    static bool buildInstanceTransforms(const Pattern3DFeature& feat,
                                        std::vector<PatternInstanceTransform>& outTransforms,
                                        QString& errOut);

    static std::vector<PatternInstanceMarker> computeInstanceMarkers(
        const Pattern3DFeature& feat,
        const TopoDS_Shape& referenceShape);

    static bool applyFeaturePatternOnBody(const Pattern3DFeature& feat,
                                          const TopoDS_Shape& baseCopy,
                                          const FeatureShapeHistory& baseHist,
                                          const std::vector<PatternInstanceTransform>& transforms,
                                          TopoDS_Shape& outShape,
                                          FeatureShapeHistory& outHist,
                                          QString& errOut);
};

} // namespace TubeCAD::Model
