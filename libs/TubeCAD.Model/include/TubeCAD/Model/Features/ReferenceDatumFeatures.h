// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ReferenceDatumFeatures.h
// Layer 2 parametric ReferencePlaneFeature / ReferenceAxisFeature / ReferencePointFeature (IFeature, isDatumFeature() == true).
#pragma once

#include "IFeature.h"
#include "ReferenceDatumSolver.h"

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

class PartDocument;

class ReferencePlaneFeature : public IFeature {
public:
    explicit ReferencePlaneFeature(int id);
    ~ReferencePlaneFeature() override = default;

    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("ReferencePlaneFeature"); }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override { return m_valid && m_errorMessage.isEmpty(); }
    QString errorMessage() const override { return m_errorMessage; }

    const TopoDS_Shape& shape() const override { return m_nullShape; }
    bool hasShape() const override { return false; }
    bool isDatumFeature() const override { return true; }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    void setOwnerDocument(PartDocument* doc) { m_document = doc; }
    void setLinkedPlaneId(int planeId) { m_linkedPlaneId = planeId; }
    int linkedPlaneId() const { return m_linkedPlaneId; }

    void setMode(RefPlaneMode mode) { m_mode = mode; m_isDirty = true; }
    RefPlaneMode mode() const { return m_mode; }
    void setReferences(const std::vector<DatumRefInput>& refs) { m_refs = refs; m_isDirty = true; }
    const std::vector<DatumRefInput>& references() const { return m_refs; }
    void setOffsetMm(double v) { m_offsetMm = v; m_isDirty = true; }
    double offsetMm() const { return m_offsetMm; }
    void setAngleDeg(double v) { m_angleDeg = v; m_isDirty = true; }
    double angleDeg() const { return m_angleDeg; }
    void setFlipNormal(bool v) { m_flipNormal = v; m_isDirty = true; }
    bool flipNormal() const { return m_flipNormal; }
    void setTangentPerpendicular(bool v) { m_tangentPerpendicular = v; m_isDirty = true; }
    bool tangentPerpendicular() const { return m_tangentPerpendicular; }

    const Geometry::Plane& resolvedPlane() const { return m_resolvedPlane; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;
    bool m_valid = false;
    PartDocument* m_document = nullptr;
    int m_linkedPlaneId = 0;
    RefPlaneMode m_mode = RefPlaneMode::Offset;
    std::vector<DatumRefInput> m_refs;
    double m_offsetMm = 0.0;
    double m_angleDeg = 0.0;
    bool m_flipNormal = false;
    bool m_tangentPerpendicular = false;
    Geometry::Plane m_resolvedPlane = Geometry::Plane::XY();
    TopoDS_Shape m_nullShape;
};

class ReferenceAxisFeature : public IFeature {
public:
    explicit ReferenceAxisFeature(int id);
    ~ReferenceAxisFeature() override = default;

    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("ReferenceAxisFeature"); }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override { return m_valid && m_errorMessage.isEmpty(); }
    QString errorMessage() const override { return m_errorMessage; }

    const TopoDS_Shape& shape() const override { return m_nullShape; }
    bool hasShape() const override { return false; }
    bool isDatumFeature() const override { return true; }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    void setOwnerDocument(PartDocument* doc) { m_document = doc; }
    void setMode(RefAxisMode mode) { m_mode = mode; m_isDirty = true; }
    RefAxisMode mode() const { return m_mode; }
    void setReferences(const std::vector<DatumRefInput>& refs) { m_refs = refs; m_isDirty = true; }
    const std::vector<DatumRefInput>& references() const { return m_refs; }

    Eigen::Vector3d resolvedOrigin() const { return m_origin; }
    Eigen::Vector3d resolvedDirection() const { return m_unitDir; }
    double resolvedSpanLengthMm() const { return m_spanLengthMm; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;
    bool m_valid = false;
    PartDocument* m_document = nullptr;
    RefAxisMode m_mode = RefAxisMode::TwoPoints;
    std::vector<DatumRefInput> m_refs;
    Eigen::Vector3d m_origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_unitDir = Eigen::Vector3d::UnitZ();
    double m_spanLengthMm = 100.0;
    TopoDS_Shape m_nullShape;
};

class ReferencePointFeature : public IFeature {
public:
    explicit ReferencePointFeature(int id);
    ~ReferencePointFeature() override = default;

    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("ReferencePointFeature"); }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override { return m_valid && m_errorMessage.isEmpty(); }
    QString errorMessage() const override { return m_errorMessage; }

    const TopoDS_Shape& shape() const override { return m_nullShape; }
    bool hasShape() const override { return false; }
    bool isDatumFeature() const override { return true; }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    void setOwnerDocument(PartDocument* doc) { m_document = doc; }
    void setMode(RefPointMode mode) { m_mode = mode; m_isDirty = true; }
    RefPointMode mode() const { return m_mode; }
    void setReferences(const std::vector<DatumRefInput>& refs) { m_refs = refs; m_isDirty = true; }
    const std::vector<DatumRefInput>& references() const { return m_refs; }
    void setManualXYZ(const Eigen::Vector3d& p) { m_manualXYZ = p; m_isDirty = true; }
    Eigen::Vector3d manualXYZ() const { return m_manualXYZ; }
    void setAlongPercent(double pct01) { m_alongPercent = pct01; m_isDirty = true; }
    double alongPercent() const { return m_alongPercent; }

    Eigen::Vector3d resolvedPoint() const { return m_resolvedPoint; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;
    bool m_valid = false;
    PartDocument* m_document = nullptr;
    RefPointMode m_mode = RefPointMode::CoordinatesXYZ;
    std::vector<DatumRefInput> m_refs;
    Eigen::Vector3d m_manualXYZ = Eigen::Vector3d::Zero();
    double m_alongPercent = 0.5;
    Eigen::Vector3d m_resolvedPoint = Eigen::Vector3d::Zero();
    TopoDS_Shape m_nullShape;
};

} // namespace TubeCAD::Model
