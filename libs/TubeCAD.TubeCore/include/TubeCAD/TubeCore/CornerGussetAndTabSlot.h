// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/CornerGussetAndTabSlot.h
// Layer 2 pure headless corner gusset, tab-and-slot, and mirror tube kernel (ZERO VTK/QtWidgets/QtGui).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QString>
#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::TubeCore {

struct CornerGussetRequest {
    double legLengthMm = 80.0;
    double thicknessMm = 4.0;
    double weldGapMm = 1.0;
    double lighteningHoleDiaMm = 0.0;
    bool flipLegA = false;
    bool flipLegB = false;
    double chamferNoseMm = 0.0; // Stage B-4 (appended at end for aggregate-init compatibility F7)
    int tabTargetMode = 0;      // 0=Tube A, 1=Tube B, 2=Both A & B
};

struct CornerGussetResult {
    bool success = false;
    QString errorCode;
    QString message;
    TopoDS_Shape gussetShape;
    Eigen::Vector3d junctionPoint = Eigen::Vector3d::Zero();
    Eigen::Vector3d planeNormal = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d dirA = Eigen::Vector3d::UnitX();
    Eigen::Vector3d dirB = Eigen::Vector3d::UnitY();
    double cornerAngleDeg = 0.0;
};

/**
 * @brief Builds a flat 2D laser-cuttable triangular corner gusset plate between two intersecting tubes.
 *
 * Every side wall is strictly perpendicular to the gusset plane normal so the resulting solid
 * is directly compatible with FlatPlateDxfExporter 1:1 laser cutting.
 */
class CornerGussetBuilder {
public:
    static CornerGussetResult buildCornerGusset(
        const TubeFrameMember& tubeA,
        const TubeFrameMember& tubeB,
        const CornerGussetRequest& req = CornerGussetRequest{});
};

struct TabAndSlotRequest {
    Eigen::Vector3d contactPoint = Eigen::Vector3d::Zero();
    Eigen::Vector3d tabProtrudeDir = Eigen::Vector3d::UnitX();
    Eigen::Vector3d tabWidthDir = Eigen::Vector3d::UnitY();
    double tabWidthMm = 20.0;
    double tabDepthMm = 3.0;
    double plateThicknessMm = 4.0;
    double fitClearanceMm = 0.10;
};

struct TabAndSlotResult {
    bool success = false;
    QString errorCode;
    QString message;
    TopoDS_Shape tabbedPlateShape;
    TopoDS_Shape slottedReceiverShape;
    double measuredClearanceWidthMm = 0.0;
    double measuredClearanceThicknessMm = 0.0;
    TopoDS_Shape tabToolShape;  // Stage B-4: raw tab solid for BooleanFeature(Union, externalToolShapes)
    TopoDS_Shape slotToolShape; // Stage B-4: raw slot cutter for BooleanFeature(Cut) / TubeSlotCutSpec
};

/**
 * @brief Fuses an interlocking tab onto a plate/gusset and cuts the matching clearance slot
 *        into a receiving tube or plate solid, verifying zero interference via BRepExtrema.
 */
class TabAndSlotBuilder {
public:
    static TabAndSlotResult applyTabAndSlot(
        const TopoDS_Shape& plateShape,
        const TopoDS_Shape& receiverShape,
        const TabAndSlotRequest& req);
};

struct MirrorTubeResult {
    bool success = false;
    QString errorCode;
    QString message;
    TubeFrameMember mirroredMember;
};

/**
 * @brief Mirrors a BentTube or CutWeldMember across a 3D symmetry plane while preserving
 *        B-Rep validity, volume, and strict DEC-SC-004 BentTube vs CutWeld separation.
 */
class MirrorTubeOp {
public:
    static MirrorTubeResult mirrorMember(
        const TubeFrameMember& src,
        const Geometry::Plane& mirrorPlane,
        int newId,
        const QString& newName = QString());
};

} // namespace TubeCAD::TubeCore
