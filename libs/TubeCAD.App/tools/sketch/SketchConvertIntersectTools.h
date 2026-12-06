// libs/TubeCAD.App/tools/sketch/SketchConvertIntersectTools.h
// INS-SW-02 F09 & F10: Convert Entities & Intersection Curve interactive 2D Sketch tools.
#pragma once

#include "SketchFabTools.h"

namespace TubeCAD::App {

class SketchConvertEntitiesTool : public SketchFabToolBase {
public:
    explicit SketchConvertEntitiesTool(std::shared_ptr<SketchToolState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onCancel() override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("conv_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

private:
    std::vector<TopoDS_Edge> collectCandidateEdges() const;

    int m_scopeMode = 0; // 0: Coplanar / Near Sketch Plane, 1: All Active Solid Edges
    double m_planeBandMm = 25.0;
    bool m_planeBandValid = true;
    bool m_asConstruction = false;
};

class SketchIntersectionCurveTool : public SketchFabToolBase {
public:
    explicit SketchIntersectionCurveTool(std::shared_ptr<SketchToolState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("isect_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

private:
    std::vector<TopoDS_Shape> collectIntersectableShapes() const;

    bool m_includeSolids = true;
    bool m_includeTubes = true;
    bool m_asConstruction = false;
    double m_chordTolMm = 0.25;
    bool m_tolValid = true;
};

} // namespace TubeCAD::App
