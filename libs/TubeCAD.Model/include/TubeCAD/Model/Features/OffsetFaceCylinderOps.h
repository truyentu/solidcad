// libs/TubeCAD.Model/include/TubeCAD/Model/Features/OffsetFaceCylinderOps.h
// Layer 2 pure OCCT 7.9.0 analytical cylindrical radial offset (internal holes & external bosses, 0% VTK/QtGui).
#pragma once

#include <BRepTools_History.hxx>
#include <Eigen/Core>
#include <QString>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

struct CylinderFaceInfo {
    bool isCylinder = false;
    bool isInternalHole = false;
    Eigen::Vector3d axisOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisDir = Eigen::Vector3d::UnitZ();
    double radiusMm = 0.0;
    double zMinMm = 0.0;
    double zMaxMm = 0.0;
};

class OffsetFaceCylinderOps {
public:
    static bool inspectCylindricalFace(const TopoDS_Face& face, CylinderFaceInfo& outInfo);

    static bool computeFaceAnchorAndNormal(const TopoDS_Face& face,
                                           Eigen::Vector3d& outAnchor,
                                           Eigen::Vector3d& outOutwardNormal);

    static bool applyCylindricalRadialOffset(const TopoDS_Shape& baseShape,
                                             const TopoDS_Face& cylFace,
                                             double offsetMm,
                                             TopoDS_Shape& outShape,
                                             Handle(BRepTools_History)& outHist,
                                             QString& errOut);
};

} // namespace TubeCAD::Model
