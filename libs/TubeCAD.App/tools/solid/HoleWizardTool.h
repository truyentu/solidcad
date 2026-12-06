// libs/TubeCAD.App/tools/solid/HoleWizardTool.h
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <scan/ScanToolState.h>

#include <Eigen/Core>
#include <QPointer>
#include <QString>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>

#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::App {

/**
 * @brief Live geometry and clearance status for Layer-3 DIN 3124 virtual socket preview.
 */
struct WrenchPreviewState {
    bool valid = false;
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d axis = Eigen::Vector3d::UnitZ(); // outward unit normal
    double socketRadiusMm = 13.0;
    double socketLengthMm = 60.0;
    bool collision = false;
    bool stlCollision = false;
    bool bodyCollision = false;
    bool hasStlOrBody = false;
    double minClearanceMm = 1e9;
    QString summaryText;
};

/**
 * @brief Interactive Hole Wizard tool (B2-02: Face-Hosted TopoRef v2, 2-Edge Offset,
 *        2D Position Sketch, ISO 273 Close/Normal/Loose, 2-Tab Card + DIN 3124 Wrench Clearance).
 */
class HoleWizardTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit HoleWizardTool(
        Model::PartDocument* document,
        std::shared_ptr<ScanSessionState> scanState = nullptr);
    ~HoleWizardTool() override = default;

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

    WrenchPreviewState previewState() const { return m_preview; }
    void refreshWrenchClearance();
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;
    int holePointCount() const;

    // B2-02 Face-Hosted / 2-Edge Offset / 2D Position Sketch binding API (called by SolidToolController)
    bool bindPickedPlanarFace(int targetFeatureId, int bodyId, const TopoDS_Face& face,
                              const Eigen::Vector3d& hitPointWorld, const QString& label);
    bool bindPickedReferenceEdge(int edgeSlot01, int targetFeatureId, int bodyId,
                                 const TopoDS_Edge& edge, const QString& label);
    void setPositionSketchId(int sketchId);
    int uiPositionModeIndex() const { return m_uiPositionModeIdx; }
    int targetFeatureId() const { return m_selectedTargetFeatureId; }
    const Model::HoleHostSupport& hostSupport() const { return m_hostSupport; }
    QString hostFaceLabel() const { return m_hostFaceLabel; }
    QString edge1Label() const { return m_edge1Label; }
    QString edge2Label() const { return m_edge2Label; }

private:
    void seedDefaultCenter();
    int boltSizeIndex() const;
    void recomputeResolvedPreviewCenters();

    QPointer<Model::PartDocument> m_document;
    std::shared_ptr<ScanSessionState> m_scanState;
    QString m_boltSize = QStringLiteral("M10");
    Model::HoleType m_holeType = Model::HoleType::Counterbore;
    Model::HoleClearanceFit m_clearanceFit = Model::HoleClearanceFit::Normal;
    Model::HolePositionMode m_positionMode = Model::HolePositionMode::LegacyWorldPoints;
    int m_uiPositionModeIdx = 0; // 0: Face (UV), 1: 2-Edge Offset, 2: 2D Sketch

    Model::HoleHostSupport m_hostSupport{};
    Geometry::Plane m_hostPlane = Geometry::Plane::XY();
    std::vector<Eigen::Vector2d> m_localUVs;
    std::optional<Model::HoleEdgeOffsetConstraint> m_edgeOffset;
    TopoDS_Edge m_pickedEdge1;
    TopoDS_Edge m_pickedEdge2;
    double m_edgeDist1Mm = 15.0;
    double m_edgeDist2Mm = 15.0;
    bool m_flipEdge1 = false;
    bool m_flipEdge2 = false;
    bool m_edgeDist1Valid = true;
    bool m_edgeDist2Valid = true;
    int m_positionSketchId = -1;
    QString m_hostFaceLabel;
    QString m_edge1Label;
    QString m_edge2Label;
    QString m_positionError;

    Eigen::Vector3d m_center = Eigen::Vector3d::Zero();
    std::vector<Eigen::Vector3d> m_extraCenters;
    bool m_multiPointMode = true;
    bool m_hasFirstUserPick = false;
    Eigen::Vector3d m_normal = Eigen::Vector3d::UnitZ();
    double m_depthMm = 25.0;
    bool m_throughAll = true;
    double m_socketLengthMm = 60.0;
    bool m_centerValid[3] = {true, true, true};
    bool m_normalValid[3] = {true, true, true};
    bool m_depthValid = true;
    bool m_socketLengthValid = true;
    int m_selectedTargetFeatureId = -1;
    WrenchPreviewState m_preview;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
