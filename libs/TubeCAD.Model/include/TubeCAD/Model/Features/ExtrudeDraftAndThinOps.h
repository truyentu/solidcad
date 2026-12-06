// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeDraftAndThinOps.h
// Layer 2 pure OCCT/Eigen helpers for Extrude/Revolve Draft Angle & Thin Feature (0% VTK / QtGui).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>

#include <QString>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Ax1.hxx>
#include <gp_Vec.hxx>

#include <vector>

namespace TubeCAD::Model {

class Sketch;

enum class ThinDirectionMode {
    OneDirection = 0,
    MidPlane = 1,
    TwoDirection = 2
};

struct ThinFeatureSpec {
    bool enabled = false;
    ThinDirectionMode mode = ThinDirectionMode::MidPlane;
    double thickness1Mm = 2.0;
    double thickness2Mm = 2.0;
    bool reverseDirection = false;
    bool capEnds = false;
    double capThicknessMm = 2.0;

    bool operator==(const ThinFeatureSpec& o) const noexcept
    {
        return enabled == o.enabled && mode == o.mode &&
               thickness1Mm == o.thickness1Mm && thickness2Mm == o.thickness2Mm &&
               reverseDirection == o.reverseDirection && capEnds == o.capEnds &&
               capThicknessMm == o.capThicknessMm;
    }
    bool operator!=(const ThinFeatureSpec& o) const noexcept { return !(*this == o); }
};

class ExtrudeDraftAndThinOps {
public:
    static bool sketchHasOpenGeometry(const Sketch& sketch);

    static std::vector<TopoDS_Face> buildThinProfileFaces(
        const Sketch& sketch,
        const ThinFeatureSpec& spec,
        QString* errorOut = nullptr);

    static TopoDS_Shape applyDraftAngle(
        const TopoDS_Shape& prismShape,
        const Geometry::Plane& neutralPlane,
        const gp_Vec& pullUnitDir,
        double depthMm,
        double draftAngleDeg,
        bool draftOutward,
        QString* errorOut = nullptr);

    static bool checkThinFacesClearOfAxis(
        const std::vector<TopoDS_Face>& faces,
        const Geometry::Plane& sketchPlane,
        const gp_Ax1& revolAxis,
        QString* errorOut = nullptr);
};

} // namespace TubeCAD::Model
