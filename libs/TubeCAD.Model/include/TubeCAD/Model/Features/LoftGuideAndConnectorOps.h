// libs/TubeCAD.Model/include/TubeCAD/Model/Features/LoftGuideAndConnectorOps.h
// Layer 2 pure OCCT/Eigen helpers for Loft Auto-Untwist Connectors, Normal-to-Profile & Guide Curves (0% VTK/QtGui).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>

#include <vector>

namespace TubeCAD::Model {

class Sketch;

enum class LoftEndConstraint {
    None = 0,
    NormalToProfile = 1
};

class LoftGuideAndConnectorOps {
public:
    static TopoDS_Wire alignAndShiftClosedWire(
        const TopoDS_Wire& rawWire,
        const Geometry::Plane& sectionPlane,
        const Eigen::Vector3d& targetAnchorDir,
        const Eigen::Vector3d& targetLoftForwardDir,
        double phaseOffset01,
        Eigen::Vector3d* outConnectorPt3D = nullptr);

    static TopoDS_Shape buildEnhancedLoftSolid(
        const std::vector<Sketch*>& sections,
        const std::vector<double>& connectorPhaseOffsets,
        LoftEndConstraint startConstraint,
        LoftEndConstraint endConstraint,
        const std::vector<Sketch*>& guideSketches,
        bool ruled,
        std::vector<Eigen::Vector3d>* outConnectorPts3D = nullptr,
        QString* errorOut = nullptr);
};

} // namespace TubeCAD::Model
