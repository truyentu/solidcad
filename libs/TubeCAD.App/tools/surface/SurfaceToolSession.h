// libs/TubeCAD.App/tools/surface/SurfaceToolSession.h
// Layer 4 headless Sub-D modeling session, Local Cage Undo stack & tool metrics (ZERO QtWidgets/VTK).
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/IQuadRemeshAdapter.h>
#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/ScanSmartRoiOps.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>
#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>
#include <TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h>
#include <TubeCAD/SurfaceBRep/OcctSubD3DCurveExtractor.h>
#include <scan/ScanToolState.h>

#include <Eigen/Core>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QUndoCommand>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::App {

class ISurfaceToolMetrics {
public:
    virtual ~ISurfaceToolMetrics() = default;
    virtual QString liveMetricText() const = 0;
    virtual DiagnosticSeverity liveMetricSeverity() const = 0;
};

struct SurfaceToolSession {
    QPointer<Model::PartDocument> partDocument;
    std::shared_ptr<ScanSessionState> scanState;

    bool inSubDEditMode = false;
    int editingFeatureId = -1; // -1 = new SubDSurfaceFeature on Finish; >0 = editing existing feature
    QString activeSubDName = QStringLiteral("SubD1");

    SubDCore::SubDCage activeCage;
    SubDCore::SubDCage sessionStartCage;
    struct LocalUndoWave2State {
        Model::SubDWave2ExtState wave2Ext;
        bool thickenEnabled = false;
        SubDCore::ThickenOptions thickenOptions;
        bool keepOpenShell = false;
    };
    std::vector<SubDCore::SubDCage> localUndoStack;
    std::vector<SubDCore::SubDCage> localRedoStack;
    std::vector<LocalUndoWave2State> localUndoWave2Stack;
    std::vector<LocalUndoWave2State> localRedoWave2Stack;
    static constexpr size_t kMaxLocalUndo = 100ULL;

    // Selection & modeling parameters
    int filterModeIndex = 0; // 0=Any, 1=Vertex, 2=Edge, 3=Face
    int triadFrameIndex = 0; // 0=Normal, 1=World, 2=Slide
    double softSelectionRadiusMm = 0.0;
    bool snapMagnetEnabled = false;
    bool additiveModifierHeld = false;

    std::vector<int> selectedVertices;
    std::vector<SubDCore::EdgePair> selectedEdges;
    std::vector<int> selectedFaces;

    // Recipes & state persisted to SubDSurfaceFeature on Finish
    std::optional<SubDCore::SmartRoiOptions> roiOptions;
    SubDCore::SmartRoiResult lastRoiResult;
    std::optional<SubDCore::QuadRemeshOptions> quadRemeshOptions;
    std::optional<SubDCore::SymmetryPlaneSpec> symmetrySpec;
    bool liveSymmetryActive = false;
    SurfaceBRep::BRepConversionOptions convertOptions;
    bool keepOpenShell = false;

    SubDCore::SelfIntersectionCheckResult lastSelfIntersect;
    QSet<QString> keepOutEntityIds;
    std::vector<Model::SurfaceKeepOutRef> keepOutRefs;
    bool wheelArchEnabled = false;
    SubDCore::WheelArchParams wheelArchParams;
    std::vector<SubDCore::WheelArchEnvelope> wheelArchEnvelopes;
    SubDCore::KeepOutClearanceEngine keepOutEngine;
    SubDCore::KeepOutQueryOptions keepOutOptions;
    SubDCore::KeepOutQueryResult lastKeepOutResult;
    bool keepOutGlowActive = false;

    SubDCore::ShrinkWrapOptions shrinkWrapOptions;
    SubDCore::ShrinkWrapResult lastShrinkWrapResult;
    std::optional<SubDCore::SubDCage> preShrinkWrapL0Cage;

    bool thickenEnabled = false;
    SubDCore::ThickenOptions thickenOptions;
    SubDCore::ThickenResult lastThickenResult;

    // Wave 2 extended state & diagnostics (SF-24 LOD, SF-28 G2/3D Curve, SF-31 Power Shell/Dimensions)
    Model::SubDWave2ExtState wave2Ext;
    SubDCore::MultiResLodResult lastLodResult;
    SubDCore::PowerShellResult lastPowerShellResult;
    SubDCore::SubDDimensionSolveResult lastDimensionResult;
    SurfaceBRep::CadG2MatchResult lastG2MatchResult;
    SurfaceBRep::SubD3DCurveExtractResult lastCurve3DResult;

    QString lastStatusSummary;

    std::function<void()> onCageTopologyChanged;
    std::function<void()> onCagePositionsChanged;
    std::function<void()> onSelectionChanged;
    std::function<void()> onSessionModeChanged;

    bool beginNewSession(const QString& name = QStringLiteral("SubD1"));
    bool beginEditExistingFeature(int featureId);
    void cancelSessionDiscardLocal();
    void pushLocalUndoSnapshot();
    bool localUndo();
    bool localRedo();
    bool canLocalUndo() const noexcept { return !localUndoStack.empty(); }
    bool canLocalRedo() const noexcept { return !localRedoStack.empty(); }
    int localUndoCount() const noexcept { return static_cast<int>(localUndoStack.size()); }

    bool checkCageSelfIntersection(const std::vector<Eigen::Vector3d>* prevVerts = nullptr);
    bool hasBlockingSelfIntersection() const noexcept { return !lastSelfIntersect.ok; }
    void clearTopologyBoundWave2State(bool clearStandardThicken = false);
    void clearSelection();
    void notifyTopologyChanged();
    void notifyPositionsChanged();

    std::unique_ptr<QUndoCommand> makeLocalCageUndoCommand(const QString& label,
                                                           const SubDCore::SubDCage& beforeCage,
                                                           const SubDCore::SubDCage& afterCage);

    static double parseNumeric(const PropertyValue& value, const QString& unit, bool& ok);
    static int parseChoiceIndex(const PropertyValue& value, const QStringList& options);
    static bool parseBool(const PropertyValue& value, bool fallback) noexcept;
};

} // namespace TubeCAD::App
