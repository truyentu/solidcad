// libs/TubeCAD.Model/include/TubeCAD/Model/Features/TransformBodyFeature.h
#pragma once

#include "IFeature.h"
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

/**
 * @brief Rigid 3D Move, Rotate (XYZ intrinsic Euler), and Plane-to-Plane Align feature (M3-05).
 *
 * Applies a rigid gp_Trsf via non-destructive BRepBuilderAPI_Transform(..., Standard_True)
 * and verifies B-Rep validity and volume invariance (|dV/V| < 1e-6).
 */
class TransformBodyFeature : public IFeature {
public:
    explicit TransformBodyFeature(int id);
    ~TransformBodyFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("TransformBodyFeature"); }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_shape; }
    bool hasShape() const override { return !m_shape.IsNull(); }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }
    const FeatureShapeHistory* shapeHistory() const override { return &m_shapeHistory; }

    // === Parameters ===
    void setTargetBody(IFeature* targetBody);
    IFeature* targetBody() const { return m_targetBody; }

    void setTranslationMm(const Geometry::Vector3& translation);
    Geometry::Vector3 translationMm() const { return m_translationMm; }

    void setRotationEulerDeg(const Geometry::Vector3& eulerDeg);
    Geometry::Vector3 rotationEulerDeg() const { return m_rotationEulerDeg; }

    void setUseCustomPivot(bool useCustom);
    bool useCustomPivot() const { return m_useCustomPivot; }

    void setPivotPoint(const Geometry::Point3& pivot);
    Geometry::Point3 pivotPoint() const { return m_pivotPoint; }

    void setAlignEnabled(bool enabled);
    bool isAlignEnabled() const { return m_alignEnabled; }

    void setAlignPlanes(const Geometry::Plane& fromPlane, const Geometry::Plane& toPlane);
    const Geometry::Plane& fromPlane() const { return m_fromPlane; }
    const Geometry::Plane& toPlane() const { return m_toPlane; }

    void setAlignFlipNormal(bool flip);
    bool alignFlipNormal() const noexcept { return m_alignFlipNormal; }

    void setPointToPointEnabled(bool enabled);
    bool isPointToPointEnabled() const noexcept { return m_pointToPointEnabled; }
    void setPointToPoint(const Geometry::Point3& fromPt, const Geometry::Point3& toPt);
    Geometry::Point3 fromPoint() const { return m_fromPoint; }
    Geometry::Point3 toPoint() const { return m_toPoint; }

    void setCreateCopy(bool copy);
    bool createCopy() const noexcept { return m_createCopy; }
    void setCopyCount(int count);
    int copyCount() const noexcept { return m_copyCount; }
    const std::vector<TopoDS_Shape>& resultBodies() const noexcept { return m_resultBodies; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_targetBody = nullptr;
    Geometry::Vector3 m_translationMm = Geometry::Vector3::zero();
    Geometry::Vector3 m_rotationEulerDeg = Geometry::Vector3::zero();
    bool m_useCustomPivot = false;
    Geometry::Point3 m_pivotPoint = Geometry::Point3::origin();
    bool m_alignEnabled = false;
    bool m_alignFlipNormal = false;
    Geometry::Plane m_fromPlane = Geometry::Plane::XY();
    Geometry::Plane m_toPlane = Geometry::Plane::XY();
    bool m_pointToPointEnabled = false;
    Geometry::Point3 m_fromPoint = Geometry::Point3::origin();
    Geometry::Point3 m_toPoint = Geometry::Point3::origin();
    bool m_createCopy = false;
    int m_copyCount = 1;

    TopoDS_Shape m_shape;
    std::vector<TopoDS_Shape> m_resultBodies;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
