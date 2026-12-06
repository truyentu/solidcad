// libs/TubeCAD.App/tools/sketch/SketchFabTools.h
// Layer-4 interactive 2D Sketch fabrication, Smart Fit STL & Project 3D tools (headless Layer-4).
#pragma once

#include "SketchToolState.h"

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class SketchFabToolBase : public IInteractiveTool, public ISketchToolMetrics {
public:
    explicit SketchFabToolBase(std::shared_ptr<SketchToolState> state)
        : m_state(std::move(state)) {}
    ~SketchFabToolBase() override = default;

    void onEntityPicked(const PickHit&) override {}
    void onCancel() override {}
    bool isReadyToPreview() const override
    {
        const auto s = validate();
        return s.valid && !s.hasErrors();
    }

protected:
    Model::Sketch* activeSketch() const
    {
        return m_state ? m_state->activeSketch() : nullptr;
    }

    std::shared_ptr<SketchToolState> m_state;
    ToolContext m_ctx;
};

class SketchSlotTool : public SketchFabToolBase {
public:
    explicit SketchSlotTool(std::shared_ptr<SketchToolState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("slot_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

private:
    double m_cx = 0.0;
    double m_cy = 0.0;
    double m_length = 40.0;
    double m_width = 12.0;
    double m_angleDeg = 0.0;
    bool m_cxValid = true;
    bool m_cyValid = true;
    bool m_lengthValid = true;
    bool m_widthValid = true;
    bool m_angleValid = true;
};

class SketchPolygonTool : public SketchFabToolBase {
public:
    explicit SketchPolygonTool(std::shared_ptr<SketchToolState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("poly_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

private:
    double m_cx = 0.0;
    double m_cy = 0.0;
    double m_radius = 8.5; // Half of Circle Ø / Across-Flats (default 17.0 mm M10 wrench flats)
    double m_sides = 6.0;
    double m_rotDeg = 0.0;
    bool m_inscribedAcrossFlats = true;
    bool m_cxValid = true;
    bool m_cyValid = true;
    bool m_radiusValid = true;
    bool m_sidesValid = true;
    bool m_rotValid = true;
};

// SketchOffsetTool upgraded & modularized in SketchOffset2DTool.h (Stage B-1 Slice B1-S3)

class SketchCornerReliefTool : public SketchFabToolBase {
public:
    explicit SketchCornerReliefTool(std::shared_ptr<SketchToolState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("relief_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

private:
    std::vector<std::pair<int, int>> detectSharedCorners(const Model::Sketch& sketch) const;
    bool resolveTargetCorner(const Model::Sketch& sketch, int& line1Id, int& line2Id) const;

    double m_radiusMm = 3.0;
    double m_bisectorOffsetMm = 0.5;
    bool m_applyAllFallback = true;
    bool m_radiusValid = true;
    bool m_offsetValid = true;
};

class SketchSmartFitStlTool : public SketchFabToolBase {
public:
    explicit SketchSmartFitStlTool(std::shared_ptr<SketchToolState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("fit_stl_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

private:
    int countEligiblePolylines() const;

    double m_rdpEpsMm = 0.08;
    double m_cornerDeg = 20.0;
    double m_minPts = 6.0;
    bool m_asConstruction = false;
    bool m_epsValid = true;
    bool m_cornerValid = true;
    bool m_minPtsValid = true;
};

class SketchProject3DTool : public SketchFabToolBase {
public:
    explicit SketchProject3DTool(std::shared_ptr<SketchToolState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("proj_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

private:
    int activeBodyCount() const;
    int availableDatumCount() const;

    bool m_includeBodies = true;
    bool m_includeDatums = true;
    bool m_asConstruction = true;
};

} // namespace TubeCAD::App

#include "SketchOffset2DTool.h"
