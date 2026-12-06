// libs/TubeCAD.Model/include/TubeCAD/Model/Features/SplitBodyFeature.h
#pragma once

#include "IFeature.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

/**
 * @brief Multi-body solid split feature with optional clamping slit gap (M3-04).
 *
 * Divides targetBody across splitPlane into >= 2 independent valid B-Rep solids
 * (with optional clampGapMm removed symmetrically about splitPlane). Each piece
 * is exposed via resultBodies() for independent Active registration in BodyRegistry,
 * while shape() stores their compound for backward compatibility.
 */
class SplitBodyFeature : public IFeature {
public:
    explicit SplitBodyFeature(int id);
    ~SplitBodyFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("SplitBodyFeature"); }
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

    void setSplitPlane(const Geometry::Plane& plane);
    const Geometry::Plane& splitPlane() const { return m_splitPlane; }

    void setClampGapMm(double gapMm);
    double clampGapMm() const { return m_clampGapMm; }

    // === Multi-Body Outputs ===
    const std::vector<TopoDS_Shape>& resultBodies() const { return m_resultBodies; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_targetBody = nullptr;
    Geometry::Plane m_splitPlane = Geometry::Plane::YZ();
    double m_clampGapMm = 0.0;

    std::vector<TopoDS_Shape> m_resultBodies;
    TopoDS_Shape m_shape;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
