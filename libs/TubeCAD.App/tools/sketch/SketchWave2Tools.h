// libs/TubeCAD.App/tools/sketch/SketchWave2Tools.h
// Layer-4 headless interactive Wave-2 Sketch tools: Fillet 2D, Chamfer 2D, Mirror 2D, Linear/Circular Pattern 2D (INS-SW-06).
#pragma once

#include "SketchFabTools.h"

#include <QString>
#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class SketchFilletChamfer2DTool : public SketchFabToolBase {
public:
    SketchFilletChamfer2DTool(std::shared_ptr<SketchToolState> state, bool isChamfer);

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("corner2d_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

    void setPickedCorners(std::vector<std::pair<int, int>> corners) { m_pickedCorners = std::move(corners); }
    const std::vector<std::pair<int, int>>& pickedCorners() const { return m_pickedCorners; }
    bool isChamfer() const noexcept { return m_isChamfer; }
    int chamferMode() const noexcept { return m_chamferMode; }
    double val1Mm() const noexcept { return m_val1Mm; }
    double val2OrAngle() const noexcept { return m_val2OrAngle; }
    bool keepVirtualSharp() const noexcept { return m_keepVirtualSharp; }

private:
    std::vector<std::pair<int, int>> detectTargetCorners(const Model::Sketch& sketch) const;

    bool m_isChamfer = false;
    int m_chamferMode = 0; // 0 = Equal Distance, 1 = Asymmetric Dist-Dist, 2 = Angle-Distance
    double m_val1Mm = 8.0; // Radius or Dist 1
    double m_val2OrAngle = 8.0; // Dist 2 or Angle (deg)
    bool m_keepVirtualSharp = true;
    bool m_equalSeries = true;
    bool m_applyAllCorners = false;
    bool m_val1Valid = true;
    bool m_val2Valid = true;
    std::vector<std::pair<int, int>> m_pickedCorners;
};

class SketchMirror2DTool : public SketchFabToolBase {
public:
    explicit SketchMirror2DTool(std::shared_ptr<SketchToolState> state);

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("mirror2d_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

    int explicitAxisLineId() const noexcept { return m_explicitAxisLineId; }
    bool copyEntities() const noexcept { return m_copyEntities; }
    int currentAxisLineId(const Model::Sketch& sk) const { return resolveMirrorAxisLineId(sk); }
    std::vector<int> currentSourceIds(const Model::Sketch& sk) const {
        const int ax = resolveMirrorAxisLineId(sk);
        return ax > 0 ? resolveSourceEntityIds(sk, ax) : std::vector<int>{};
    }

private:
    int resolveMirrorAxisLineId(const Model::Sketch& sketch) const;
    std::vector<int> resolveSourceEntityIds(const Model::Sketch& sketch, int axisLineId) const;

    bool m_copyEntities = true;
    int m_explicitAxisLineId = -1;
    bool m_axisValid = true;
};

class SketchPattern2DTool : public SketchFabToolBase {
public:
    explicit SketchPattern2DTool(std::shared_ptr<SketchToolState> state);

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("pattern2d_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

    int mode() const noexcept { return m_mode; }
    double dir1SpacingMm() const noexcept { return m_dir1SpacingMm; }
    double dir1AngleDeg() const noexcept { return m_dir1AngleDeg; }
    int count1() const noexcept { return m_count1; }
    double dir2SpacingMm() const noexcept { return m_dir2SpacingMm; }
    double dir2AngleDeg() const noexcept { return m_dir2AngleDeg; }
    int count2() const noexcept { return m_count2; }
    double centerX() const noexcept { return m_centerX; }
    double centerY() const noexcept { return m_centerY; }
    double totalAngleDeg() const noexcept { return m_totalAngleDeg; }
    bool equalSpacing() const noexcept { return m_equalSpacing; }
    std::vector<int> currentSeedIds(const Model::Sketch& sk) const { return resolveSeedEntityIds(sk); }
    std::vector<int> currentSkippedIndices() const { return parseSkippedIndices(); }

private:
    std::vector<int> resolveSeedEntityIds(const Model::Sketch& sketch) const;
    std::vector<int> parseSkippedIndices() const;

    int m_mode = 0; // 0 = Linear 2D, 1 = Circular 2D
    double m_dir1SpacingMm = 25.0;
    double m_dir1AngleDeg = 0.0;
    int m_count1 = 3;
    double m_dir2SpacingMm = 20.0;
    double m_dir2AngleDeg = 90.0;
    int m_count2 = 1;
    double m_centerX = 0.0;
    double m_centerY = 0.0;
    double m_totalAngleDeg = 360.0;
    bool m_equalSpacing = true;
    int m_skipIndex = 0; // 0 = none, >=1 = instance index to skip
    QString m_skipExpr;
    bool m_numericValid = true;
};

} // namespace TubeCAD::App
