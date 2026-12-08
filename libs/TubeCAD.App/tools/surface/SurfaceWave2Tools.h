// libs/TubeCAD.App/tools/surface/SurfaceWave2Tools.h
// Layer 4 headless interactive tools for Surface / Sub-D Wave 2 (ZERO QtWidgets/VTK, ZERO dead stubs):
//  - SurfaceTorusConeDrawTool    (SF-02: Torus, Cone/Frustum pureQuadCap, Draw on 3D Plane)
//  - SurfaceAlignGeomTool        (SF-10: Collinear, Parallel, Perpendicular, Equal Length)
//  - SurfaceDeformQuadizeTool    (SF-22: Bend, Twist, Taper, Hinge, Curve Deform RMF, Quadize)
//  - SurfaceMultiResLodTool      (SF-24: Multi-Res Local-Frame Darboux LOD L0/L1/L2)
//  - SurfacePowerShellAndDimTool (SF-31: Power Shell 5.0 Variable-t/Piercing & Dimension-Driven Sub-D)
#pragma once

#include <TubeCAD/SubDCore/SubDAlignGeomOps.h>
#include <TubeCAD/SubDCore/SubDCageDeformers.h>
#include <TubeCAD/SubDCore/SubDDimensionSolver.h>
#include <TubeCAD/SubDCore/SubDMultiResLod.h>
#include <TubeCAD/SubDCore/SubDPowerShellOps.h>
#include <TubeCAD/SubDCore/SubDQuadizeOps.h>
#include <TubeCAD/SubDCore/SubDWave2Primitives.h>
#include <surface/SurfaceToolSession.h>

#include <Eigen/Core>
#include <QString>

#include <memory>
#include <unordered_map>
#include <vector>

namespace TubeCAD::App {

class SurfaceTorusConeDrawTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceTorusConeDrawTool(std::shared_ptr<SurfaceToolSession> session, int modeIdx = 0);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    void setPlaneFrame(const Eigen::Vector3d& origin, const Eigen::Vector3d& uAxis, const Eigen::Vector3d& vAxis);
    void setPolygon2D(const std::vector<Eigen::Vector2d>& polygon2D);
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
    QString lastDiagnosticCode() const { return m_lastDiagCode; }

private:
    SubDCore::DrawOnPlaneOptions buildDrawOnPlaneOptions() const;
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_modeIdx = 0; // 0=Torus, 1=Cone, 2=DrawOnPlane
    SubDCore::TorusPrimitiveOptions m_torusOpts;
    SubDCore::ConePrimitiveOptions m_coneOpts;
    SubDCore::DrawOnPlaneOptions m_drawOpts;
    bool m_hasExplicitPlane = false;
    double m_planeTiltDeg = 0.0;
    QString m_metricText;
    QString m_lastDiagCode;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceAlignGeomTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceAlignGeomTool(std::shared_ptr<SurfaceToolSession> session, int modeIdx = 0);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
    QString lastDiagnosticCode() const { return m_lastDiagCode; }

private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_modeIdx = 0; // 0=Collinear, 1=Parallel, 2=Perpendicular, 3=EqualLength
    bool m_useEndpointsLine = false;
    bool m_uniformSpacing = false;
    int m_equalModeIdx = 0; // 0=Mean, 1=ReferenceFirst, 2=TargetMm
    double m_targetLengthMm = 20.0;
    bool m_respectPinned = true;
    bool m_respectSymmetry = true;
    QString m_metricText;
    QString m_lastDiagCode;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceDeformQuadizeTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceDeformQuadizeTool(std::shared_ptr<SurfaceToolSession> session, int modeIdx = 0);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    void setCurvePoints(const std::vector<Eigen::Vector3d>& pts) { m_curvePoints = pts; }
    void setHingeFaces(const std::vector<int>& faces) { m_hingeFaces = faces; }
    bool buildPreviewCage(SubDCore::SubDCage& outCage, QString* outDiagCode = nullptr, QString* outMessage = nullptr) const;
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
    QString lastDiagnosticCode() const { return m_lastDiagCode; }

private:
    bool evaluateDeform(const SubDCore::SubDCage& input, SubDCore::SubDCage& outCage,
                        QString& outDiagCode, QString& outSummary) const;
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_modeIdx = 0; // 0=Bend, 1=Twist, 2=Taper, 3=Hinge, 4=CurveDeform, 5=Quadize
    int m_axisIdx = 0; // 0=X, 1=Y, 2=Z
    double m_angleDeg = 45.0;
    double m_startScale = 1.0;
    double m_endScale = 0.6;
    int m_hingeSteps = 3;
    bool m_rotateOnly = false;
    double m_curveAmplitudeMm = 25.0;
    bool m_respectPinned = true;
    bool m_allowBreakHardCreases = false;
    std::vector<Eigen::Vector3d> m_curvePoints;
    std::vector<int> m_hingeFaces;
    QString m_metricText;
    QString m_lastDiagCode;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceMultiResLodTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceMultiResLodTool(std::shared_ptr<SurfaceToolSession> session);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
    QString lastDiagnosticCode() const { return m_lastDiagCode; }

private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_actionIdx = 0; // 0=BakeShrinkWrap, 1=SwitchLevel, 2=ClearLod
    int m_targetLevel = 2;
    int m_maxQuadBudget = SubDCore::MultiResLodOptions::kDefaultMaxQuadBudget;
    double m_smoothFitRatio = 0.50;
    double m_maxSearchDistMm = 15.0;
    bool m_respectPinFreePull = true;
    bool m_respectSymmetry = true;
    QString m_metricText;
    QString m_lastDiagCode;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfacePowerShellAndDimTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfacePowerShellAndDimTool(std::shared_ptr<SurfaceToolSession> session, int toolModeIdx = 0);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    void setRegionThicknessMap(const std::unordered_map<int, double>& regMap) { m_regionThicknessMm = regMap; }
    void setOpenFaceIndices(const std::vector<int>& faces) { m_openFaceIndices = faces; }
    void setDimensionConstraints(const std::vector<SubDCore::SubDDimensionConstraint>& constraints);
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
    QString lastDiagnosticCode() const { return m_lastDiagCode; }

private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_toolModeIdx = 0; // 0=PowerShell5, 1=DimensionDrivenSubD
    double m_thicknessMm = 2.50;
    bool m_inward = true;
    int m_rimProfileIdx = 0;
    double m_moldOffsetMm = 0.0;
    bool m_useVariableThickness = false;
    int m_secondaryRegionId = 1;
    double m_secondaryThicknessMm = 4.0;
    bool m_pierceSelectedFaces = false;
    bool m_enableLocalPinchRelief = true;
    double m_maxTransitionSlopeMm = 0.50;
    bool m_removePowerShell = false;
    bool m_respectPinned = true;
    bool m_respectSymmetry = true;
    int m_dimMaxIterations = 30;
    std::unordered_map<int, double> m_regionThicknessMm;
    std::vector<int> m_openFaceIndices;
    std::vector<SubDCore::SubDDimensionConstraint> m_explicitConstraints;
    bool m_hasExplicitConstraints = false;
    QString m_metricText;
    QString m_lastDiagCode;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

} // namespace TubeCAD::App
