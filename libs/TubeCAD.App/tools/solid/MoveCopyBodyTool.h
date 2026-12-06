// libs/TubeCAD.App/tools/solid/MoveCopyBodyTool.h
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>

#include <Eigen/Core>
#include <QPointer>
#include <QString>
#include <QStringList>

namespace TubeCAD::Model {
class PartDocument;
class TransformBodyFeature;
}

namespace TubeCAD::App {

/**
 * @brief Interactive rigid Move / Copy / Point-to-Point / Face Mate Align tool (part.transform_body).
 * Pairs 2-way with MoveBodyTriadGizmo for live viewport drag/rotate.
 */
class TransformBodyTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit TransformBodyTool(Model::PartDocument* document);
    ~TransformBodyTool() override = default;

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

    // 2-way Triad & Direct Pick API (Stage B-3 B3-04e)
    int mode() const noexcept { return m_mode; } // 0=XYZ/Triad, 1=PointToPoint, 2=FaceMate
    int activeSlot() const noexcept { return m_activeSlot; }
    void setActiveSlot(int slot) noexcept { m_activeSlot = slot; }
    bool createCopy() const noexcept { return m_createCopy; }
    int copyCount() const noexcept { return m_copyCount; }
    bool alignFlipNormal() const noexcept { return m_alignFlipNormal; }
    int targetFeatureId() const noexcept { return m_targetFeatureId; }

    double dxMm() const noexcept { return m_dxMm; }
    double dyMm() const noexcept { return m_dyMm; }
    double dzMm() const noexcept { return m_dzMm; }
    double rxDeg() const noexcept { return m_rxDeg; }
    double ryDeg() const noexcept { return m_ryDeg; }
    double rzDeg() const noexcept { return m_rzDeg; }

    void setTriadDelta(double dx, double dy, double dz, double rx, double ry, double rz);
    void setFromPoint(const Geometry::Point3& pt, const QString& label);
    void setToPoint(const Geometry::Point3& pt, const QString& label);
    void setFromFacePlane(const Geometry::Plane& pl, const QString& label);
    void setToFacePlane(const Geometry::Plane& pl, const QString& label);
    bool bodyCenterWorld(Eigen::Vector3d& outCenter) const;

    QStringList bodyChipLabels() const;
    QStringList fromChipLabels() const;
    QStringList toChipLabels() const;
    bool removeChipAt(int slotIndex, int chipIndex);

private:
    void populateFeatureParams(Model::TransformBodyFeature& feat, Model::IFeature* target) const;

    QPointer<Model::PartDocument> m_document;
    int m_mode = 0; // 0=Free Drag / XYZ, 1=Point-to-Point, 2=Face Mate Align
    int m_activeSlot = 0;
    double m_dxMm = 0.0;
    double m_dyMm = 0.0;
    double m_dzMm = 0.0;
    double m_rxDeg = 0.0;
    double m_ryDeg = 0.0;
    double m_rzDeg = 0.0;
    bool m_validFlags[6] = {true, true, true, true, true, true};
    bool m_createCopy = false;
    int m_copyCount = 1;
    bool m_copyCountValid = true;
    bool m_hasFromPoint = false;
    bool m_hasToPoint = false;
    Geometry::Point3 m_fromPoint = Geometry::Point3::origin();
    Geometry::Point3 m_toPoint = Geometry::Point3::origin();
    QString m_fromLabel;
    QString m_toLabel;
    bool m_hasFromPlane = false;
    bool m_hasToPlane = false;
    Geometry::Plane m_fromPlane = Geometry::Plane::XY();
    Geometry::Plane m_toPlane = Geometry::Plane::XY();
    bool m_alignFlipNormal = true;
    int m_targetFeatureId = -1;
    QString m_customName;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
