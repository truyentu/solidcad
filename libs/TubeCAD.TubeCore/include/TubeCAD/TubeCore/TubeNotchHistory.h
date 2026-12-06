// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeNotchHistory.h
// Layer-2 structural section profiles (SHS/RHS) and parametric notch/slot history records (Stage B-4).
#pragma once

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::TubeCore {

// Structural cross-section profile for straight CutWeldMember (DEC-SC-004: 0 CLR/YBC).
enum class TubeSectionProfile {
    RoundChs = 0,
    SquareShs = 1,
    RectangularRhs = 2
};

// Cross-section alignment relative to the centerline.
enum class ProfileAlignment {
    Center = 0,
    TopFlush = 1,
    BottomFlush = 2,
    LeftFlush = 3,
    RightFlush = 4
};

// Corner treatment for Sketch-Chain multi-member structural groups.
enum class StructuralCornerMode {
    Miter = 0,
    ButtFirst = 1,
    ButtSecond = 2
};

// Parametric notch replay mode (mirrors NotchMode values without circular header include).
enum class NotchJointMode {
    CopeLaserId = 0,
    CopeLaserOd = 1,
    Miter = 2
};

// Persistent parametric record replayed whenever branch or header tube geometry changes (B4-05).
struct NotchJointSpec {
    int jointId = 0;
    int branchMemberId = -1;
    int headerMemberId = -1;
    NotchJointMode mode = NotchJointMode::CopeLaserId;
    double weldGapMm = 0.0;
    bool flipSide = false;
    bool valid = true;
    QString diagnostic;
    Eigen::Vector3d junctionPointWorld = Eigen::Vector3d::Zero();
};

// Persistent Tab & Slot cut record on a tube member replayed during recomputeNotchJoints (F9).
struct TubeSlotCutSpec {
    int slotCutId = 0;
    int targetMemberId = -1;
    QString label;
    TopoDS_Shape slotToolShape;
    bool valid = true;
};

} // namespace TubeCAD::TubeCore
