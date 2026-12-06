// libs/TubeCAD.TubeCore/src/TubeFrameModel.cpp
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeFeatureHistory.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <BRepBuilderAPI_Copy.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <unordered_set>

namespace TubeCAD::TubeCore {

QString tubeRoleDisplayName(TubeRole role)
{
    switch (role) {
    case TubeRole::MainHoop:    return QStringLiteral("Main Hoop");
    case TubeRole::APillarHalo: return QStringLiteral("A-Pillar / Halo");
    case TubeRole::DoorBar:     return QStringLiteral("Door Bar");
    case TubeRole::CrossBar:    return QStringLiteral("Cross Bar");
    case TubeRole::GussetBrace: return QStringLiteral("Gusset / Brace");
    case TubeRole::Custom:      return QStringLiteral("Custom");
    }
    return QStringLiteral("Custom");
}

int tubeRolePriorityRank(TubeRole role) noexcept
{
    switch (role) {
    case TubeRole::MainHoop:    return 0;
    case TubeRole::APillarHalo: return 1;
    case TubeRole::DoorBar:     return 2;
    case TubeRole::CrossBar:    return 2;
    case TubeRole::GussetBrace: return 3;
    case TubeRole::Custom:      return 4;
    }
    return 4;
}

QString TubeFrameMember::name() const
{
    return (kind == TubeMemberKind::BentTube) ? bentSpec.name : cutWeldSpec.name;
}

TubeRole TubeFrameMember::role() const noexcept
{
    return (kind == TubeMemberKind::BentTube) ? bentSpec.role : cutWeldSpec.role;
}

double TubeFrameMember::outerDiameterMm() const noexcept
{
    return (kind == TubeMemberKind::BentTube)
        ? bentSpec.outerDiameterMm
        : cutWeldSpec.outerDiameterMm;
}

double TubeFrameMember::wallThicknessMm() const noexcept
{
    return (kind == TubeMemberKind::BentTube)
        ? bentSpec.wallThicknessMm
        : cutWeldSpec.wallThicknessMm;
}

double TubeFrameMember::boundingRadiusMm() const noexcept
{
    if (!isBoxSection()) return outerRadiusMm();
    const double w = TubeSectionProfileBuilder::effectiveWidthMm(cutWeldSpec);
    const double h = TubeSectionProfileBuilder::effectiveHeightMm(cutWeldSpec);
    return 0.5 * std::hypot(w, h);
}

double TubeFrameMember::directionalHalfExtentMm(const Eigen::Vector3d& worldDir) const noexcept
{
    if (!isBoxSection()) return outerRadiusMm();
    const double n = worldDir.norm();
    if (!worldDir.allFinite() || n < 1e-9) return 0.5 * TubeSectionProfileBuilder::effectiveWidthMm(cutWeldSpec);
    const Eigen::Vector3d d = worldDir / n;
    Eigen::Vector3d axis, u, v, offset;
    if (!TubeSectionProfileBuilder::computeBoxSectionFrame(cutWeldSpec, axis, u, v, offset)) {
        return 0.5 * TubeSectionProfileBuilder::effectiveWidthMm(cutWeldSpec);
    }
    const double w = TubeSectionProfileBuilder::effectiveWidthMm(cutWeldSpec);
    const double h = TubeSectionProfileBuilder::effectiveHeightMm(cutWeldSpec);
    // Exact support function of oriented rectangle along worldDir
    return 0.5 * (std::abs(d.dot(u)) * w + std::abs(d.dot(v)) * h);
}

const TopoDS_Shape& TubeFrameMember::activeShape() const noexcept
{
    return (hasNotch && !notchedShape.IsNull()) ? notchedShape : rawShape;
}

const Model::FeatureShapeHistory& TubeFrameMember::activeShapeHistory() const noexcept
{
    return (hasNotch && !notchedShape.IsNull()) ? notchedShapeHistory : rawShapeHistory;
}

int TubeFrameAssembly::allocateId(int requestedId)
{
    if (requestedId > 0 && member(requestedId) == nullptr) {
        m_nextId = std::max(m_nextId, requestedId + 1);
        return requestedId;
    }
    while (member(m_nextId) != nullptr) {
        ++m_nextId;
    }
    return m_nextId++;
}

bool TubeFrameAssembly::buildMemberGeometry(TubeFrameMember& m, QString* outError)
{
    QString err;
    m.rawShape.Nullify();
    m.notchedShape.Nullify();
    m.rawShapeHistory.clear();
    m.notchedShapeHistory.clear();
    m.hasNotch = false;

    if (m.kind == TubeMemberKind::BentTube) {
        m.bentValidation = BentTubeValidator::validate(m.bentSpec);
        if (!m.bentValidation.valid) {
            if (outError) *outError = m.bentValidation.message;
            return false;
        }
        if (!TubeSolidBuilder::buildBentTubeHollowSolid(m.bentSpec, m.bentValidation, m.rawShape, err, &m.rawShapeHistory)) {
            if (outError) *outError = err;
            return false;
        }
        if (outError) *outError = m.bentValidation.hasClampViolation ? m.bentValidation.message : QString();
        return true;
    }

    m.bentValidation = BentTubeValidationReport{};
    if (!TubeSolidBuilder::buildCutWeldHollowSolid(m.cutWeldSpec, m.rawShape, err, &m.rawShapeHistory)) {
        if (outError) *outError = err;
        return false;
    }
    if (outError) outError->clear();
    return true;
}

int TubeFrameAssembly::addBentTube(const BentTubeSpec& spec, QString* outError)
{
    TubeFrameMember m;
    m.kind = TubeMemberKind::BentTube;
    m.id = allocateId(spec.id);
    m.bentSpec = spec;
    m.bentSpec.id = m.id;
    if (m.bentSpec.name.trimmed().isEmpty()) {
        m.bentSpec.name = QStringLiteral("BentTube_%1").arg(m.id);
    }
    if (!buildMemberGeometry(m, outError)) {
        return -1;
    }
    m_members.push_back(std::move(m));
    return m_members.back().id;
}

int TubeFrameAssembly::addCutWeldMember(const CutWeldMemberSpec& spec, QString* outError)
{
    TubeFrameMember m;
    m.kind = TubeMemberKind::CutWeldMember;
    m.id = allocateId(spec.id);
    m.cutWeldSpec = spec;
    m.cutWeldSpec.id = m.id;
    if (m.cutWeldSpec.name.trimmed().isEmpty()) {
        m.cutWeldSpec.name = QStringLiteral("CutWeld_%1").arg(m.id);
    }
    if (!buildMemberGeometry(m, outError)) {
        return -1;
    }
    m_members.push_back(std::move(m));
    return m_members.back().id;
}

bool TubeFrameAssembly::updateBentTube(int id, const BentTubeSpec& spec, QString* outError)
{
    TubeFrameMember* m = member(id);
    if (!m || m->kind != TubeMemberKind::BentTube) {
        if (outError) *outError = QStringLiteral("BentTube member %1 not found.").arg(id);
        return false;
    }
    TubeFrameMember staged = *m;
    staged.bentSpec = spec;
    staged.bentSpec.id = id;
    if (!buildMemberGeometry(staged, outError)) {
        return false;
    }
    *m = std::move(staged);
    recomputeNotchJoints();
    return true;
}

bool TubeFrameAssembly::updateCutWeldMember(int id, const CutWeldMemberSpec& spec, QString* outError)
{
    TubeFrameMember* m = member(id);
    if (!m || m->kind != TubeMemberKind::CutWeldMember) {
        if (outError) *outError = QStringLiteral("CutWeldMember %1 not found.").arg(id);
        return false;
    }
    TubeFrameMember staged = *m;
    staged.cutWeldSpec = spec;
    staged.cutWeldSpec.id = id;
    if (!buildMemberGeometry(staged, outError)) {
        return false;
    }
    *m = std::move(staged);
    recomputeNotchJoints();
    return true;
}

bool TubeFrameAssembly::removeMember(int id)
{
    const auto it = std::remove_if(m_members.begin(), m_members.end(),
        [id](const TubeFrameMember& m) { return m.id == id; });
    if (it == m_members.end()) return false;
    m_members.erase(it, m_members.end());

    // Prune joints/slots referencing the removed member and refresh partner members cleanly.
    std::unordered_set<int> partnerIds;
    m_notchJoints.erase(std::remove_if(m_notchJoints.begin(), m_notchJoints.end(),
        [id, &partnerIds](const NotchJointSpec& j) {
            if (j.branchMemberId == id || j.headerMemberId == id) {
                if (j.branchMemberId != id) partnerIds.insert(j.branchMemberId);
                if (j.headerMemberId != id) partnerIds.insert(j.headerMemberId);
                return true;
            }
            return false;
        }), m_notchJoints.end());
    m_slotCuts.erase(std::remove_if(m_slotCuts.begin(), m_slotCuts.end(),
        [id](const TubeSlotCutSpec& sc) { return sc.targetMemberId == id; }), m_slotCuts.end());
    for (int pid : partnerIds) clearNotch(pid);
    recomputeNotchJoints();
    return true;
}

void TubeFrameAssembly::clear()
{
    m_members.clear();
    m_notchJoints.clear();
    m_slotCuts.clear();
    m_nextId = 1;
    m_nextJointId = 1;
    m_nextSlotCutId = 1;
}

TubeFrameMember* TubeFrameAssembly::member(int id)
{
    for (TubeFrameMember& m : m_members) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

const TubeFrameMember* TubeFrameAssembly::member(int id) const
{
    for (const TubeFrameMember& m : m_members) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

bool TubeFrameAssembly::rebuildMember(int id, QString* outError)
{
    TubeFrameMember* m = member(id);
    if (!m) {
        if (outError) *outError = QStringLiteral("Member %1 not found.").arg(id);
        return false;
    }
    return buildMemberGeometry(*m, outError);
}

bool TubeFrameAssembly::rebuildAll(QString* outError)
{
    bool allOk = true;
    QString firstErr;
    for (TubeFrameMember& m : m_members) {
        QString err;
        if (!buildMemberGeometry(m, &err)) {
            allOk = false;
            if (firstErr.isEmpty()) firstErr = err;
        }
    }
    if (outError) *outError = firstErr;
    return allOk;
}

bool TubeFrameAssembly::setNotchedShape(int id, const TopoDS_Shape& shape, const Model::FeatureShapeHistory* history)
{
    TubeFrameMember* m = member(id);
    if (!m || shape.IsNull()) return false;
    try {
        BRepBuilderAPI_Copy copier(shape, Standard_True);
        if (!copier.IsDone() || copier.Shape().IsNull()) return false;
        m->notchedShape = copier.Shape();
        if (history != nullptr) {
            m->notchedShapeHistory.propagateAcrossCopy(shape, history, m->notchedShape);
        } else {
            TubeFeatureHistory::classifyDeserializedNotchedTube(*m, m->notchedShape, m->notchedShapeHistory, this);
        }
        m->hasNotch = true;
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool TubeFrameAssembly::clearNotch(int id)
{
    TubeFrameMember* m = member(id);
    if (!m) return false;
    m->notchedShape.Nullify();
    m->notchedShapeHistory.clear();
    m->hasNotch = false;
    return true;
}

void TubeFrameAssembly::clearAllNotches()
{
    m_notchJoints.clear();
    for (TubeFrameMember& m : m_members) {
        m.notchedShape.Nullify();
        m.notchedShapeHistory.clear();
        m.hasNotch = false;
    }
}

int TubeFrameAssembly::addOrUpdateNotchJoint(const NotchJointSpec& spec)
{
    for (auto& existing : m_notchJoints) {
        const bool sameId = (spec.jointId > 0 && existing.jointId == spec.jointId);
        const bool samePair = (existing.branchMemberId == spec.branchMemberId &&
                               existing.headerMemberId == spec.headerMemberId) &&
                              ((existing.junctionPointWorld - spec.junctionPointWorld).norm() < 35.0 ||
                               existing.junctionPointWorld.norm() < 1e-6 ||
                               spec.junctionPointWorld.norm() < 1e-6);
        if (sameId || samePair) {
            const int keptId = existing.jointId;
            existing = spec;
            existing.jointId = keptId;
            return keptId;
        }
    }
    NotchJointSpec rec = spec;
    if (rec.jointId > 0 && notchJoint(rec.jointId) == nullptr) {
        m_nextJointId = std::max(m_nextJointId, rec.jointId + 1);
    } else {
        while (notchJoint(m_nextJointId) != nullptr) ++m_nextJointId;
        rec.jointId = m_nextJointId++;
    }
    m_notchJoints.push_back(std::move(rec));
    return m_notchJoints.back().jointId;
}

bool TubeFrameAssembly::updateNotchJoint(int jointId, const NotchJointSpec& updated)
{
    for (auto& j : m_notchJoints) {
        if (j.jointId == jointId) {
            const int oldB = j.branchMemberId;
            const int oldH = j.headerMemberId;
            j = updated;
            j.jointId = jointId;
            clearNotch(oldB);
            clearNotch(oldH);
            clearNotch(j.branchMemberId);
            clearNotch(j.headerMemberId);
            recomputeNotchJoints();
            return true;
        }
    }
    return false;
}

bool TubeFrameAssembly::removeNotchJoint(int jointId)
{
    for (auto it = m_notchJoints.begin(); it != m_notchJoints.end(); ++it) {
        if (it->jointId == jointId) {
            const int oldB = it->branchMemberId;
            const int oldH = it->headerMemberId;
            m_notchJoints.erase(it);
            clearNotch(oldB);
            clearNotch(oldH);
            recomputeNotchJoints();
            return true;
        }
    }
    return false;
}

const NotchJointSpec* TubeFrameAssembly::notchJoint(int jointId) const
{
    for (const auto& j : m_notchJoints) {
        if (j.jointId == jointId) return &j;
    }
    return nullptr;
}

std::vector<NotchJointSpec> TubeFrameAssembly::notchJointsForMember(int memberId) const
{
    std::vector<NotchJointSpec> out;
    for (const auto& j : m_notchJoints) {
        if (j.branchMemberId == memberId || j.headerMemberId == memberId) {
            out.push_back(j);
        }
    }
    return out;
}

void TubeFrameAssembly::setNotchJoints(std::vector<NotchJointSpec> joints)
{
    m_notchJoints = std::move(joints);
    for (const auto& j : m_notchJoints) {
        m_nextJointId = std::max(m_nextJointId, j.jointId + 1);
    }
}

int TubeFrameAssembly::addSlotCut(const TubeSlotCutSpec& spec)
{
    TubeSlotCutSpec rec = spec;
    if (rec.slotCutId > 0) {
        m_nextSlotCutId = std::max(m_nextSlotCutId, rec.slotCutId + 1);
    } else {
        rec.slotCutId = m_nextSlotCutId++;
    }
    if (!rec.slotToolShape.IsNull()) {
        try {
            BRepBuilderAPI_Copy cp(rec.slotToolShape, Standard_True);
            if (cp.IsDone() && !cp.Shape().IsNull()) rec.slotToolShape = cp.Shape();
        } catch (const Standard_Failure&) {}
    }
    m_slotCuts.push_back(std::move(rec));
    return m_slotCuts.back().slotCutId;
}

bool TubeFrameAssembly::removeSlotCut(int slotCutId)
{
    for (auto it = m_slotCuts.begin(); it != m_slotCuts.end(); ++it) {
        if (it->slotCutId == slotCutId) {
            const int tid = it->targetMemberId;
            m_slotCuts.erase(it);
            clearNotch(tid);
            recomputeNotchJoints();
            return true;
        }
    }
    return false;
}

void TubeFrameAssembly::setSlotCuts(std::vector<TubeSlotCutSpec> cuts)
{
    m_slotCuts = std::move(cuts);
    for (const auto& sc : m_slotCuts) {
        m_nextSlotCutId = std::max(m_nextSlotCutId, sc.slotCutId + 1);
    }
}

std::vector<YbcBendRecord> TubeFrameAssembly::ybcTableForMember(int id) const
{
    const TubeFrameMember* m = member(id);
    if (!m || m->kind != TubeMemberKind::BentTube) {
        return {};
    }
    return m->bentValidation.ybcTable;
}

} // namespace TubeCAD::TubeCore
