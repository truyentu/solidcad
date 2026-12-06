// libs/TubeCAD.App/tools/solid/Mirror3DTool.h
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>

#include <QPointer>
#include <QString>
#include <QStringList>

#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::App {

/**
 * @brief Dedicated 3D Mirror tool (part.mirror_3d — separated from Linear/Circular Pattern, NO Count field).
 */
class Mirror3DTool final : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit Mirror3DTool(Model::PartDocument* document);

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

    void setMirrorPlane(const Geometry::Plane& plane, const QString& label, const Model::TopoRef& faceRef = {});
    Geometry::Plane resolvedMirrorPlane() const;
    QString resolvedPlaneLabel() const;

    void setScope(Model::PatternScope scope) { m_scope = scope; }
    Model::PatternScope scope() const noexcept { return m_scope; }
    bool toggleSeedFeatureId(int featureId);
    bool removeChipAt(int slotIndex, int chipIndex);
    QStringList planeChipLabels() const;
    QStringList targetChipLabels() const;
    int activeSlot() const noexcept { return m_activeSlot; }
    void setActiveSlot(int slot) { m_activeSlot = (slot == 0) ? 0 : 1; }

private:
    bool configureFeature(Model::Pattern3DFeature& feat) const;

    QPointer<Model::PartDocument> m_document;
    ToolContext m_ctx;
    Model::PatternScope m_scope = Model::PatternScope::Bodies;
    int m_planePresetIndex = 0; // 0=YZ, 1=XZ, 2=XY, >=3=RefPlane
    bool m_hasPickedPlane = false;
    Geometry::Plane m_pickedPlane = Geometry::Plane::YZ();
    QString m_pickedPlaneLabel;
    Model::TopoRef m_mirrorFaceRef{};
    double m_planeOffsetMm = 0.0;
    bool m_planeOffsetValid = true;
    int m_targetFeatureId = -1;
    std::vector<int> m_seedFeatureIds;
    bool m_mergeSolids = false;
    int m_activeSlot = 0;
    QString m_customName;
};

} // namespace TubeCAD::App
