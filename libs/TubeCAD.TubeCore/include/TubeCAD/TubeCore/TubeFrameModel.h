// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeFrameModel.h
#pragma once

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/TubeCore/TubeNotchHistory.h>

#include <QString>
#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::TubeCore {

enum class TubeMemberKind {
    BentTube,
    CutWeldMember
};

// Ordered by Spec 10 §4.3 Priority 1 (lower value = higher header precedence).
enum class TubeRole {
    MainHoop = 0,
    APillarHalo = 1,
    DoorBar = 2,
    CrossBar = 3,
    GussetBrace = 4,
    Custom = 5
};

QString tubeRoleDisplayName(TubeRole role);
int tubeRolePriorityRank(TubeRole role) noexcept;

struct BentTubeSpec {
    int id = 0;
    QString name;
    TubeRole role = TubeRole::MainHoop;
    std::vector<Eigen::Vector3d> piPoints;
    QString dieId;
    double outerDiameterMm = 48.3;
    double wallThicknessMm = 3.0;
    double clrMm = 145.0;
    double minClampLengthMm = 75.0;
    double maxBendAngleDeg = 180.0;
};

// Strict DEC-SC-004 invariant: CutWeldMember carries ZERO CLR, bend, or YBC fields.
struct CutWeldMemberSpec {
    int id = 0;
    QString name;
    TubeRole role = TubeRole::CrossBar;
    Eigen::Vector3d startPoint = Eigen::Vector3d::Zero();
    Eigen::Vector3d endPoint = Eigen::Vector3d(500.0, 0.0, 0.0);
    double outerDiameterMm = 38.0;
    double wallThicknessMm = 2.5;

    // Stage B-4 (B4-02) structural cross-section extensions (defaults preserve 100% RoundChs compatibility).
    TubeSectionProfile sectionProfile = TubeSectionProfile::RoundChs;
    double sectionWidthMm = 40.0;
    double sectionHeightMm = 40.0;
    double cornerRadiusMm = 0.0; // 0 = auto min(2*wall, 0.35*min(W,H))
    ProfileAlignment alignment = ProfileAlignment::Center;
    double rotationDeg = 0.0;
    Eigen::Vector3d refUpHint = Eigen::Vector3d::UnitZ();
};

struct BendSegmentGeometry {
    int segmentIndex = 0;
    int afterStraightIndex = -1;
    bool isArc = false;

    // Straight segment data
    Eigen::Vector3d pStart = Eigen::Vector3d::Zero();
    Eigen::Vector3d pEnd = Eigen::Vector3d::Zero();
    Eigen::Vector3d dir = Eigen::Vector3d::UnitX();
    double lengthMm = 0.0;
    bool isClampViolation = false;

    // Bend arc data
    Eigen::Vector3d pTangentIn = Eigen::Vector3d::Zero();
    Eigen::Vector3d pTangentOut = Eigen::Vector3d::Zero();
    Eigen::Vector3d pArcMid = Eigen::Vector3d::Zero();
    Eigen::Vector3d arcCenter = Eigen::Vector3d::Zero();
    Eigen::Vector3d arcNormal = Eigen::Vector3d::UnitZ();
    double radiusMm = 0.0;
    double angleDeg = 0.0;
    double setbackMm = 0.0;
    double rotationDeg = 0.0;
};

struct YbcBendRecord {
    int bendIndex = 0;
    double feedY_mm = 0.0;
    double rotateB_deg = 0.0;
    double bendC_deg = 0.0;
    double clr_mm = 0.0;
};

struct BentTubeValidationReport {
    bool valid = false;
    bool hasClampViolation = false;
    QString errorCode;
    QString message;
    std::vector<int> violatingSegmentIndices;
    std::vector<BendSegmentGeometry> straightSegments;
    std::vector<BendSegmentGeometry> bendArcs;
    std::vector<YbcBendRecord> ybcTable;
    double totalDevelopedLengthMm = 0.0;
};

class BentTubeValidator {
public:
    static BentTubeValidationReport validate(const BentTubeSpec& spec);
};

struct TubeFrameMember {
    int id = 0;
    TubeMemberKind kind = TubeMemberKind::CutWeldMember;
    BentTubeSpec bentSpec;
    CutWeldMemberSpec cutWeldSpec;
    BentTubeValidationReport bentValidation;
    TopoDS_Shape rawShape;
    TopoDS_Shape notchedShape;
    Model::FeatureShapeHistory rawShapeHistory;
    Model::FeatureShapeHistory notchedShapeHistory;
    bool hasNotch = false;

    QString name() const;
    TubeRole role() const noexcept;
    double outerDiameterMm() const noexcept;
    double wallThicknessMm() const noexcept;
    double outerRadiusMm() const noexcept { return 0.5 * outerDiameterMm(); }
    double innerRadiusMm() const noexcept { return 0.5 * outerDiameterMm() - wallThicknessMm(); }
    bool isBoxSection() const noexcept {
        return kind == TubeMemberKind::CutWeldMember &&
               cutWeldSpec.sectionProfile != TubeSectionProfile::RoundChs;
    }
    double boundingRadiusMm() const noexcept;
    double directionalHalfExtentMm(const Eigen::Vector3d& worldDir) const noexcept;
    const TopoDS_Shape& activeShape() const noexcept;
    const Model::FeatureShapeHistory& activeShapeHistory() const noexcept;
};

class TubeFrameAssembly {
public:
    TubeFrameAssembly() = default;

    int addBentTube(const BentTubeSpec& spec, QString* outError = nullptr);
    int addCutWeldMember(const CutWeldMemberSpec& spec, QString* outError = nullptr);
    bool updateBentTube(int id, const BentTubeSpec& spec, QString* outError = nullptr);
    bool updateCutWeldMember(int id, const CutWeldMemberSpec& spec, QString* outError = nullptr);
    bool removeMember(int id);
    void clear();

    TubeFrameMember* member(int id);
    const TubeFrameMember* member(int id) const;
    const std::vector<TubeFrameMember>& members() const noexcept { return m_members; }

    bool rebuildMember(int id, QString* outError = nullptr);
    bool rebuildAll(QString* outError = nullptr);

    bool setNotchedShape(int id, const TopoDS_Shape& shape, const Model::FeatureShapeHistory* history = nullptr);
    bool clearNotch(int id);
    void clearAllNotches();

    // Stage B-4 (B4-05 / D4): Persistent parametric notch & tab-slot cut history replayed on tube edits.
    int addOrUpdateNotchJoint(const NotchJointSpec& spec);
    bool updateNotchJoint(int jointId, const NotchJointSpec& updated);
    bool removeNotchJoint(int jointId);
    const NotchJointSpec* notchJoint(int jointId) const;
    const std::vector<NotchJointSpec>& notchJoints() const noexcept { return m_notchJoints; }
    std::vector<NotchJointSpec> notchJointsForMember(int memberId) const;
    void setNotchJoints(std::vector<NotchJointSpec> joints);

    int addSlotCut(const TubeSlotCutSpec& spec);
    bool removeSlotCut(int slotCutId);
    const std::vector<TubeSlotCutSpec>& slotCuts() const noexcept { return m_slotCuts; }
    void setSlotCuts(std::vector<TubeSlotCutSpec> cuts);

    void recomputeNotchJoints();

    // Guaranteed empty for CutWeldMember (DEC-SC-004).
    std::vector<YbcBendRecord> ybcTableForMember(int id) const;

private:
    int allocateId(int requestedId);
    bool buildMemberGeometry(TubeFrameMember& member, QString* outError);

    std::vector<TubeFrameMember> m_members;
    std::vector<NotchJointSpec> m_notchJoints;
    std::vector<TubeSlotCutSpec> m_slotCuts;
    int m_nextId = 1;
    int m_nextJointId = 1;
    int m_nextSlotCutId = 1;
};

} // namespace TubeCAD::TubeCore
