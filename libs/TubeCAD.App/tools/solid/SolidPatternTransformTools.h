// libs/TubeCAD.App/tools/solid/SolidPatternTransformTools.h
#pragma once

#include "MoveCopyBodyTool.h"
#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Features/FeaturePatternOps.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>

#include <Eigen/Core>
#include <QPointer>
#include <QString>
#include <QStringList>

#include <utility>
#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::App {

/**
 * @brief Interactive 3D Linear (1D/2D) & Circular Pattern tool (part.pattern_3d, B3-03 upgraded).
 *        Dedicated Mirror 3D lives in Mirror3DTool (part.mirror_3d); legacy "Mirror" string mode
 *        remains supported programmatically for backward compatibility.
 */
class Pattern3DTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit Pattern3DTool(Model::PartDocument* document);
    ~Pattern3DTool() override = default;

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
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;
    bool replacesTargetBodyInPreview(int* outTargetFeatureId = nullptr) const override;

    // Direct 3D viewport pick hooks (B3-03)
    void setCustomMirrorPlane(const Geometry::Plane& plane, const QString& label);
    void setPickedAxis3D(const Geometry::Point3& origin, const Geometry::Vector3& dir,
                         const QString& label, const Model::TopoRef& axisRef = {});
    void setPickedDirection2(const Geometry::Vector3& dir, const QString& label);
    bool toggleSeedFeatureId(int featureId);
    bool toggleSkippedInstance(int flatIndex);
    bool removeChipAt(int slotIndex, int chipIndex);

    std::vector<Model::PatternInstanceMarker> previewInstanceMarkers() const;
    QStringList axisChipLabels() const;
    QStringList targetChipLabels() const;
    QStringList skipChipLabels() const;

    Model::Pattern3DMode mode() const noexcept { return m_mode; }
    Model::PatternScope scope() const noexcept { return m_scope; }
    int activeSlot() const noexcept { return m_activeSlot; }
    void setActiveSlot(int slot) { m_activeSlot = std::max(0, slot); }

private:
    bool configureFeature(Model::Pattern3DFeature& feat) const;
    Geometry::Plane resolvedMirrorPlane() const;
    Geometry::Vector3 resolvedDirectionAxis() const;
    Geometry::Point3 resolvedAxisOrigin() const;
    QString resolvedPlaneLabel() const;

    QPointer<Model::PartDocument> m_document;
    Model::Pattern3DMode m_mode = Model::Pattern3DMode::Linear;
    Model::PatternScope m_scope = Model::PatternScope::Bodies;
    int m_planeOrAxisIndex = 0; // 0 = YZ (X), 1 = XZ (Y), 2 = XY (Z)

    bool m_hasPickedPlane = false;
    Geometry::Plane m_pickedPlane = Geometry::Plane::YZ();
    QString m_pickedPlaneLabel;

    bool m_hasPickedAxis = false;
    Geometry::Point3 m_pickedAxisOrigin = Geometry::Point3::origin();
    Geometry::Vector3 m_pickedAxisDir = Geometry::Vector3::unitZ();
    QString m_pickedAxisLabel;
    Model::TopoRef m_axisTopoRef{};

    double m_spacingOrAngle = 40.0;
    bool m_spacingEdited = false;
    bool m_spacingValid = true;
    int m_count = 3;
    bool m_countValid = true;
    bool m_equalSpacing = true;
    bool m_flipDir1 = false;

    bool m_dir2Enabled = false;
    Geometry::Vector3 m_dir2Vec = Geometry::Vector3::unitY();
    QString m_dir2Label = QStringLiteral("Y Axis");
    double m_spacing2Mm = 30.0;
    bool m_spacing2Valid = true;
    int m_count2 = 2;
    bool m_count2Valid = true;

    std::vector<int> m_skippedIndices;
    std::vector<int> m_seedFeatureIds;

    bool m_fuseWithParent = false;
    double m_planeOffsetMm = 0.0;
    bool m_planeOffsetValid = true;
    int m_targetFeatureId = -1;
    int m_activeSlot = 0;
    QString m_customName;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
