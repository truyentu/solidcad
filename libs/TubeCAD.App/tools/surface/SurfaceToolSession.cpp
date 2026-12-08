// libs/TubeCAD.App/tools/surface/SurfaceToolSession.cpp
#include "surface/SurfaceToolSession.h"

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

bool SurfaceToolSession::beginNewSession(const QString& name)
{
    inSubDEditMode = true;
    editingFeatureId = -1;
    activeSubDName = name.trimmed().isEmpty() ? QStringLiteral("SubD1") : name.trimmed();
    if (activeCage.empty()) {
        activeCage = SubDCore::SubDCage::makePlaneGrid(200.0, 120.0, 6, 4);
    }
    sessionStartCage = activeCage;
    liveSymmetryActive = false;
    symmetrySpec.reset();
    keepOpenShell = false;
    thickenEnabled = false;
    lastThickenResult = SubDCore::ThickenResult{};
    preShrinkWrapL0Cage.reset();
    lastShrinkWrapResult = SubDCore::ShrinkWrapResult{};
    keepOutGlowActive = false;
    wave2Ext = Model::SubDWave2ExtState{};
    lastLodResult = SubDCore::MultiResLodResult{};
    lastPowerShellResult = SubDCore::PowerShellResult{};
    lastDimensionResult = SubDCore::SubDDimensionSolveResult{};
    lastG2MatchResult = SurfaceBRep::CadG2MatchResult{};
    lastCurve3DResult = SurfaceBRep::SubD3DCurveExtractResult{};
    localUndoStack.clear();
    localRedoStack.clear();
    localUndoWave2Stack.clear();
    localRedoWave2Stack.clear();
    lastSelfIntersect = SubDCore::SelfIntersectionCheckResult{};
    if (onSessionModeChanged) onSessionModeChanged();
    notifyTopologyChanged();
    return true;
}

bool SurfaceToolSession::beginEditExistingFeature(int featureId)
{
    if (!partDocument) return false;
    auto* feat = dynamic_cast<Model::SubDSurfaceFeature*>(partDocument->feature(featureId));
    if (!feat) return false;
    inSubDEditMode = true;
    editingFeatureId = featureId;
    activeSubDName = feat->name();
    activeCage = feat->cage();
    sessionStartCage = activeCage;
    roiOptions = feat->roiOptions();
    quadRemeshOptions = feat->quadRemeshOptions();
    symmetrySpec = feat->symmetryPlane();
    liveSymmetryActive = symmetrySpec.has_value();
    convertOptions = feat->convertOptions();
    keepOpenShell = feat->keepOpenShell();
    thickenEnabled = feat->thickenEnabled();
    thickenOptions = feat->thickenOptions();
    keepOutRefs = feat->keepOutRefs();
    keepOutEntityIds.clear();
    for (const auto& kr : keepOutRefs) {
        if (!kr.label.isEmpty()) keepOutEntityIds.insert(kr.label);
    }
    if (feat->wheelArchParams().has_value()) {
        wheelArchEnabled = true;
        wheelArchParams = *feat->wheelArchParams();
    } else {
        wheelArchEnabled = false;
        wheelArchEnvelopes.clear();
    }
    if (feat->shrinkWrapOptions().has_value()) {
        shrinkWrapOptions = *feat->shrinkWrapOptions();
    }
    preShrinkWrapL0Cage.reset();
    lastShrinkWrapResult = SubDCore::ShrinkWrapResult{};
    lastThickenResult = SubDCore::ThickenResult{};
    keepOutGlowActive = false;
    wave2Ext = feat->wave2Ext();
    lastLodResult = SubDCore::MultiResLodResult{};
    lastPowerShellResult = SubDCore::PowerShellResult{};
    lastDimensionResult = SubDCore::SubDDimensionSolveResult{};
    lastG2MatchResult = SurfaceBRep::CadG2MatchResult{};
    lastCurve3DResult = SurfaceBRep::SubD3DCurveExtractResult{};
    localUndoStack.clear();
    localRedoStack.clear();
    localUndoWave2Stack.clear();
    localRedoWave2Stack.clear();
    clearSelection();
    checkCageSelfIntersection();
    if (onSessionModeChanged) onSessionModeChanged();
    notifyTopologyChanged();
    return true;
}

void SurfaceToolSession::cancelSessionDiscardLocal()
{
    if (editingFeatureId > 0) {
        activeCage = sessionStartCage;
    }
    inSubDEditMode = false;
    editingFeatureId = -1;
    localUndoStack.clear();
    localRedoStack.clear();
    localUndoWave2Stack.clear();
    localRedoWave2Stack.clear();
    clearSelection();
    wave2Ext = Model::SubDWave2ExtState{};
    lastLodResult = SubDCore::MultiResLodResult{};
    lastPowerShellResult = SubDCore::PowerShellResult{};
    lastDimensionResult = SubDCore::SubDDimensionSolveResult{};
    lastSelfIntersect = SubDCore::SelfIntersectionCheckResult{};
    if (onSessionModeChanged) onSessionModeChanged();
}

void SurfaceToolSession::pushLocalUndoSnapshot()
{
    if (activeCage.empty()) return;
    if (localUndoStack.size() >= kMaxLocalUndo) {
        localUndoStack.erase(localUndoStack.begin());
        if (!localUndoWave2Stack.empty()) localUndoWave2Stack.erase(localUndoWave2Stack.begin());
    }
    localUndoStack.push_back(activeCage);
    localUndoWave2Stack.push_back({wave2Ext, thickenEnabled, thickenOptions, keepOpenShell});
    localRedoStack.clear();
    localRedoWave2Stack.clear();
}

bool SurfaceToolSession::localUndo()
{
    if (localUndoStack.empty()) return false;
    localRedoStack.push_back(activeCage);
    localRedoWave2Stack.push_back({wave2Ext, thickenEnabled, thickenOptions, keepOpenShell});
    activeCage = std::move(localUndoStack.back());
    localUndoStack.pop_back();
    if (!localUndoWave2Stack.empty()) {
        auto w2 = std::move(localUndoWave2Stack.back());
        localUndoWave2Stack.pop_back();
        wave2Ext = std::move(w2.wave2Ext);
        thickenEnabled = w2.thickenEnabled;
        thickenOptions = std::move(w2.thickenOptions);
        keepOpenShell = w2.keepOpenShell;
        if (!thickenEnabled) {
            lastThickenResult = SubDCore::ThickenResult{};
            lastPowerShellResult = SubDCore::PowerShellResult{};
        }
    }
    checkCageSelfIntersection();
    notifyTopologyChanged();
    return true;
}

bool SurfaceToolSession::localRedo()
{
    if (localRedoStack.empty()) return false;
    localUndoStack.push_back(activeCage);
    localUndoWave2Stack.push_back({wave2Ext, thickenEnabled, thickenOptions, keepOpenShell});
    activeCage = std::move(localRedoStack.back());
    localRedoStack.pop_back();
    if (!localRedoWave2Stack.empty()) {
        auto w2 = std::move(localRedoWave2Stack.back());
        localRedoWave2Stack.pop_back();
        wave2Ext = std::move(w2.wave2Ext);
        thickenEnabled = w2.thickenEnabled;
        thickenOptions = std::move(w2.thickenOptions);
        keepOpenShell = w2.keepOpenShell;
        if (!thickenEnabled) {
            lastThickenResult = SubDCore::ThickenResult{};
            lastPowerShellResult = SubDCore::PowerShellResult{};
        }
    }
    checkCageSelfIntersection();
    notifyTopologyChanged();
    return true;
}

bool SurfaceToolSession::checkCageSelfIntersection(const std::vector<Eigen::Vector3d>* prevVerts)
{
    if (activeCage.empty()) {
        lastSelfIntersect = SubDCore::SelfIntersectionCheckResult{};
        return true;
    }
    lastSelfIntersect = SubDCore::SubDTopologyOps::checkSelfIntersection(activeCage, prevVerts);
    return lastSelfIntersect.ok;
}

void SurfaceToolSession::clearTopologyBoundWave2State(bool clearStandardThicken)
{
    wave2Ext.multiResLod.reset();
    wave2Ext.dimensionConstraints.clear();
    wave2Ext.dimensionsEnabled = false;
    wave2Ext.powerShellEnabled = false;
    wave2Ext.powerShellOptions.reset();
    preShrinkWrapL0Cage.reset();
    lastLodResult = SubDCore::MultiResLodResult{};
    lastPowerShellResult = SubDCore::PowerShellResult{};
    lastDimensionResult = SubDCore::SubDDimensionSolveResult{};
    if (clearStandardThicken) {
        thickenEnabled = false;
        lastThickenResult = SubDCore::ThickenResult{};
    }
}

void SurfaceToolSession::clearSelection()
{
    selectedVertices.clear();
    selectedEdges.clear();
    selectedFaces.clear();
    if (onSelectionChanged) onSelectionChanged();
}

void SurfaceToolSession::notifyTopologyChanged()
{
    if (onCageTopologyChanged) onCageTopologyChanged();
}

void SurfaceToolSession::notifyPositionsChanged()
{
    if (onCagePositionsChanged) onCagePositionsChanged();
}

std::unique_ptr<QUndoCommand> SurfaceToolSession::makeLocalCageUndoCommand(
    const QString& label,
    const SubDCore::SubDCage& beforeCage,
    const SubDCore::SubDCage& afterCage)
{
    // Local Undo stack owns intra-session snapshots; return lightweight QUndoCommand for callers using QUndoStack.
    class DetachedCageCmd : public QUndoCommand {
    public:
        DetachedCageCmd(SurfaceToolSession* sess, const QString& lbl,
                        SubDCore::SubDCage b, SubDCore::SubDCage a)
            : QUndoCommand(lbl), m_s(sess), m_b(std::move(b)), m_a(std::move(a)) {}
        void undo() override { if (m_s) { m_s->activeCage = m_b; m_s->checkCageSelfIntersection(); m_s->notifyTopologyChanged(); } }
        void redo() override {
            if (m_first) { m_first = false; return; }
            if (m_s) { m_s->activeCage = m_a; m_s->checkCageSelfIntersection(); m_s->notifyTopologyChanged(); }
        }
    private:
        SurfaceToolSession* m_s = nullptr;
        SubDCore::SubDCage m_b;
        SubDCore::SubDCage m_a;
        bool m_first = true;
    };
    return std::make_unique<DetachedCageCmd>(this, label, beforeCage, afterCage);
}

double SurfaceToolSession::parseNumeric(const PropertyValue& value, const QString& unit, bool& ok)
{
    ok = false;
    if (std::holds_alternative<double>(value)) {
        const double v = std::get<double>(value);
        ok = std::isfinite(v);
        return v;
    }
    if (std::holds_alternative<int>(value)) {
        ok = true;
        return static_cast<double>(std::get<int>(value));
    }
    if (std::holds_alternative<QString>(value)) {
        const auto parsed = NumericExprParser::evaluateInUnit(std::get<QString>(value), unit);
        if (parsed.has_value() && std::isfinite(*parsed)) {
            ok = true;
            return *parsed;
        }
    }
    return 0.0;
}

int SurfaceToolSession::parseChoiceIndex(const PropertyValue& value, const QStringList& options)
{
    if (std::holds_alternative<int>(value)) {
        return std::clamp(std::get<int>(value), 0, std::max(0, static_cast<int>(options.size()) - 1));
    }
    if (std::holds_alternative<QString>(value)) {
        const int idx = options.indexOf(std::get<QString>(value));
        if (idx >= 0) return idx;
    }
    return 0;
}

bool SurfaceToolSession::parseBool(const PropertyValue& value, bool fallback) noexcept
{
    if (std::holds_alternative<bool>(value)) return std::get<bool>(value);
    if (std::holds_alternative<int>(value)) return std::get<int>(value) != 0;
    return fallback;
}

} // namespace TubeCAD::App
