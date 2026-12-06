// libs/TubeCAD.App/tools/solid/SolidModifyTools.h
#pragma once

#include "OffsetFaceTool.h"
#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <Eigen/Core>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <TopoDS_Shape.hxx>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::App {

/**
 * @brief Interactive parametric Shell (hollow solid) tool (part.shell).
 * 0 picked faces = Closed Hollow Cavity; picked faces are highlighted pink (#EC4899)
 * and listed as removable Selection Chips.
 */
class ShellTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit ShellTool(Model::PartDocument* document);
    ~ShellTool() override = default;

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
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;

    bool toggleFaceByNormal(int featureId, const Eigen::Vector3d& outwardNormal);
    bool toggleFaceAtPoint(int featureId, const Eigen::Vector3d& worldPt, const Eigen::Vector3d& outwardNormal);
    bool removeChipAt(int slotIndex, int chipIndex);
    QStringList chipLabels() const;
    TopoDS_Shape buildRemovedFacesCompound() const;

    const std::vector<int>& selectedFaceIndices() const { return m_openFaceIndices; }
    const std::vector<Model::TopoRef>& selectedFaceRefs() const noexcept { return m_openFaceRefs; }
    bool isHollowCavityMode() const noexcept { return m_hollowCavity; }
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;
    bool replacesTargetBodyInPreview(int* outTargetFeatureId = nullptr) const override;

private:
    void rebuildOpenFaceRefsFromIndices();

    QPointer<Model::PartDocument> m_document;
    int m_targetFeatureId = -1;
    double m_wallThicknessMm = 3.0;
    bool m_wallValid = true;
    int m_openFaceIndex = -1;
    std::vector<int> m_openFaceIndices;
    std::vector<Model::TopoRef> m_openFaceRefs;
    bool m_hollowCavity = true; // Decision D4: 0 picked faces = Closed Hollow Cavity by default!
    bool m_openFaceValid = true;
    bool m_outward = false;
    QString m_customName;
    ToolContext m_ctx;
};

/**
 * @brief Interactive multi-body Split Body tool with optional clamp gap (part.split_body).
 */
class SplitBodyTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit SplitBodyTool(Model::PartDocument* document);
    ~SplitBodyTool() override = default;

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
    bool replacesTargetBodyInPreview(int* outTargetFeatureId = nullptr) const override;
    bool currentSplitPlane(Geometry::Plane& outPlane) const { return resolveSplitPlane(outPlane); }
    void setCustomSplitPlane(const Geometry::Plane& plane, const QString& label);

private:
    struct PlaneOption {
        int id = 0;
        QString label;
        QString rawName;
        Geometry::Plane plane;
    };

    void populatePlaneOptions();
    bool resolveSplitPlane(Geometry::Plane& outPlane) const;
    QStringList planeChoiceLabels() const;

    QPointer<Model::PartDocument> m_document;
    std::vector<PlaneOption> m_planeOptions;
    int m_planeIndex = 0;
    double m_planeOffsetMm = 0.0;
    bool m_planeOffsetValid = true;
    double m_clampGapMm = 2.0;
    bool m_clampGapValid = true;
    int m_targetFeatureId = -1;
    QString m_customName;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
