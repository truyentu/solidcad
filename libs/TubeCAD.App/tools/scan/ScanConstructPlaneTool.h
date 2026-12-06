// libs/TubeCAD.App/tools/scan/ScanConstructPlaneTool.h
// SolidWorks-inspired multi-reference Datum Plane construction tool (ZERO VTK / ZERO QtWidgets).
// Stage B-2 (B2-03): 3 Reference Chips, Tangent to Cylinder, Parametric ReferencePlaneFeature commit.
#pragma once

#include "ScanDatumTools.h"
#include <TubeCAD/Model/Features/ReferenceDatumSolver.h>

#include <Eigen/Core>
#include <QStringList>

#include <array>
#include <memory>
#include <vector>

namespace TubeCAD::App {

inline constexpr uint32_t kConstructRefPlaneMask = 1u << 14;

std::unique_ptr<QUndoCommand> makeAddParametricRefPlaneCommand(
    std::weak_ptr<ScanSessionState> state,
    QString name,
    Model::RefPlaneMode mode,
    std::vector<Model::DatumRefInput> refs,
    double offsetMm,
    double angleDeg,
    bool flipNormal,
    bool tangentPerpendicular,
    const Geometry::Plane& initialPlane);

class ConstructPlaneTool : public ScanDatumToolBase {
public:
    enum Mode {
        AutoOrOffset = 0,
        AtAngle = 1,
        Midplane = 2,
        Through3Points = 3,
        NormalToLineAtPt = 4,
        ThroughLineAndPt = 5,
        ParallelAtPoint = 6,
        TangentToCylinder = 7
    };

    struct PointRef {
        Eigen::Vector3d pos = Eigen::Vector3d::Zero();
        QString label;
    };
    struct LineRef {
        Eigen::Vector3d p1 = Eigen::Vector3d::Zero();
        Eigen::Vector3d p2 = Eigen::Vector3d::UnitX();
        QString label;
    };
    struct PlaneRef {
        Geometry::Plane plane = Geometry::Plane::XY();
        QString label;
    };

    explicit ConstructPlaneTool(std::shared_ptr<ScanSessionState> state);

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    QString liveMetricKey() const override { return QStringLiteral("construct_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    int livePickCount() const override;

    int modeIndex() const noexcept { return m_modeIndex; }
    void addPointReference(const Eigen::Vector3d& pt, const QString& label = QString());
    void addLineReference(const Eigen::Vector3d& p1, const Eigen::Vector3d& p2, const QString& label = QString());
    void addPlaneReference(const Geometry::Plane& plane, const QString& label = QString());
    void addTypedReference(const Model::DatumRefInput& ref, int targetSlot = -1);
    void removeReferenceSlot(int slotIdx);
    QStringList chipLabelsForSlot(int slotIdx) const;
    void clearReferences();

private:
    bool fallbackBasePlane(Geometry::Plane& outBase, QString& errCode, QString& errMsg) const;
    bool computePlane(Geometry::Plane& outPlane, QString& outKindPrefix,
                      QString& outRuleSummary, QString& errCode, QString& errMsg) const;
    void rebuildLegacyVectorsFromSlots();
    void syncDraftPreview() const;
    void refreshState();

    int m_modeIndex = AutoOrOffset;
    int m_baseIndex = 0;    // 0=XY, 1=XZ, 2=YZ, 3=Last Fit
    int m_lineRelIndex = 0; // 0=Normal (Perp), 1=Through (Coinc)
    double m_offsetMm = 25.0;
    double m_angleDeg = 0.0;
    bool m_offsetValid = true;
    bool m_angleValid = true;
    bool m_flip = false;
    bool m_tangentPerp = false;

    std::array<Model::DatumRefInput, 3> m_refSlots{};
    std::vector<PointRef> m_points;
    std::vector<LineRef> m_lines;
    std::vector<PlaneRef> m_planes;
};

} // namespace TubeCAD::App
