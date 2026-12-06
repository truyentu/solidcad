// libs/TubeCAD.App/tools/solid/SweepLoftTools.h
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Features/LoftGuideAndConnectorOps.h>
#include <TubeCAD/Model/Features/SweepFeature.h>

#include <QPointer>
#include <QString>

#include <memory>
#include <vector>

namespace TubeCAD::Model {
class LoftFeature;
class PartDocument;
class Sketch;
}

namespace TubeCAD::App {

namespace detail {
std::unique_ptr<QUndoCommand> finalizeBossOrCutSolidFeature(
    Model::PartDocument* doc, std::unique_ptr<Model::IFeature> feat,
    bool isCut, int targetBodyId, const QString& bossLabel,
    const QString& cutPrefix, const QString& errCode, const ToolContext& ctx);
bool sketchHasNonConstGeom(const Model::Sketch* sk);
bool planesCoplanarCheck(const Geometry::Plane& a, const Geometry::Plane& b);
int indexOfSketchId(const std::vector<int>& ids, int id);
QStringList labelsForSketchIds(Model::PartDocument* doc, const std::vector<int>& ids);
void applyCommonSweepLoftProps(const QString& key, const PropertyValue& value,
                               bool& isCut, int& targetBodyFeatureId, QString& customName);
void assignChoiceByIndex(const PropertyValue& value, const std::vector<int>& choices, int& dstId);
} // namespace detail

/**
 * @brief Interactive tool for 3D Sweep (Sketch Profile or 1-Click Circular Pipe Profile + 3D Edge Path + Merge).
 */
class SweepTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit SweepTool(Model::PartDocument* document);
    ~SweepTool() override = default;

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;

    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;

    int profileSketchId() const noexcept { return m_profileSketchId; }
    int pathSketchId() const noexcept { return m_pathSketchId; }
    int availableProfileCount() const { return static_cast<int>(m_profileChoiceIds.size()); }
    Model::SweepProfileMode profileMode() const noexcept { return m_profileMode; }
    void setPicked3DEdgePath(const std::vector<Model::TopoRef>& refs, int sourceBodyId);

private:
    void populateDefaults();
    Model::Sketch* resolveProfileSketch() const;
    Model::Sketch* resolvePathSketch() const;
    void configureSweep(Model::SweepFeature& sw) const;

    QPointer<Model::PartDocument> m_document;
    std::vector<int> m_profileChoiceIds;
    std::vector<int> m_pathChoiceIds;
    int m_profileSketchId = -1;
    int m_pathSketchId = -1;
    Model::SweepProfileMode m_profileMode = Model::SweepProfileMode::SketchProfile;
    double m_circularDiaMm = 20.0;
    double m_pipeWallMm = 0.0;
    bool m_diaValid = true;
    bool m_wallValid = true;
    std::vector<Model::TopoRef> m_pathEdgeRefs;
    int m_pathSourceBodyId = -1;
    bool m_mergeResult = false;
    bool m_isCut = false;
    int m_targetBodyFeatureId = -1;
    QString m_customName;
    ToolContext m_ctx;
};

/**
 * @brief Interactive tool for 3D Loft (2+ Sections, Auto-Untwist Connectors, Normal-to-Profile, Guides & Merge).
 */
class LoftTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit LoftTool(Model::PartDocument* document);
    ~LoftTool() override = default;

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;

    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;

    int availableSectionCount() const { return static_cast<int>(m_sectionChoiceIds.size()); }
    void clearPickedSections();
    const std::vector<int>& pickedSectionIds() const { return m_pickedSectionIds; }

private:
    void populateDefaults();
    std::vector<Model::Sketch*> resolveOrderedSections() const;
    Model::Sketch* resolveStartSketch() const;
    Model::Sketch* resolveEndSketch() const;
    void configureLoft(Model::LoftFeature& lf, const std::vector<Model::Sketch*>& secs) const;

    QPointer<Model::PartDocument> m_document;
    std::vector<int> m_sectionChoiceIds;
    std::vector<int> m_guideChoiceIds;
    std::vector<int> m_pickedSectionIds;
    int m_startSketchId = -1;
    int m_endSketchId = -1;
    int m_guideSketchId = -1;
    Model::LoftEndConstraint m_startConstraint = Model::LoftEndConstraint::None;
    Model::LoftEndConstraint m_endConstraint = Model::LoftEndConstraint::None;
    double m_connectorTwistDeg = 0.0;
    bool m_ruled = false;
    bool m_mergeResult = false;
    bool m_isCut = false;
    int m_targetBodyFeatureId = -1;
    QString m_customName;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
