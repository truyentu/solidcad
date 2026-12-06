// libs/TubeCAD.Model/include/TubeCAD/Model/Features/Pattern3DFeature.h
#pragma once

#include "IFeature.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

enum class Pattern3DMode {
    Mirror,
    Linear,
    Circular
};

enum class PatternScope {
    Bodies = 0,
    Features = 1
};

/**
 * @brief 3D solid Mirror, Linear (1D/2D + Skip), and Circular Pattern feature (B3-03 upgraded).
 *
 * Supports both Body-scope (separate or fused bodies) and Feature-scope (pattern/mirror
 * HoleWizard, CutExtrude, Extrude, Revolve, Rib, Fillet, Chamfer onto targetBody).
 */
class Pattern3DFeature : public IFeature {
public:
    explicit Pattern3DFeature(int id);
    ~Pattern3DFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("Pattern3DFeature"); }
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

    // === Core Parameters ===
    void setTargetBody(IFeature* targetBody);
    IFeature* targetBody() const { return m_targetBody; }

    void setMode(Pattern3DMode mode);
    Pattern3DMode mode() const { return m_mode; }

    void setScope(PatternScope scope);
    PatternScope scope() const noexcept { return m_scope; }

    void setSeedFeatures(const std::vector<IFeature*>& seeds);
    void addSeedFeature(IFeature* seed);
    bool removeSeedFeature(IFeature* seed);
    const std::vector<IFeature*>& seedFeatures() const noexcept { return m_seedFeatures; }

    void setMirrorPlane(const Geometry::Plane& plane);
    const Geometry::Plane& mirrorPlane() const { return m_mirrorPlane; }

    void setLinearDirection(const Geometry::Vector3& direction);
    Geometry::Vector3 linearDirection() const { return m_linearDirection; }

    void setLinearSpacingMm(double spacingMm);
    double linearSpacingMm() const { return m_linearSpacingMm; }

    void setCount(int count);
    int count() const { return m_count; }

    // Direction 2 (Linear M x N grid)
    void setDirection2Enabled(bool enabled);
    bool isDirection2Enabled() const noexcept { return m_dir2Enabled; }
    void setLinearDirection2(const Geometry::Vector3& direction);
    Geometry::Vector3 linearDirection2() const { return m_linearDirection2; }
    void setLinearSpacing2Mm(double spacingMm);
    double linearSpacing2Mm() const noexcept { return m_linearSpacing2Mm; }
    void setCount2(int count2);
    int count2() const noexcept { return m_count2; }

    // Instances to Skip (0-based flat index: j * count + i; seed 0 is never skipped)
    void setSkippedIndices(const std::vector<int>& indices);
    const std::vector<int>& skippedIndices() const noexcept { return m_skippedIndices; }
    bool isIndexSkipped(int flatIndex) const;

    // Circular Axis
    void setAxisOrigin(const Geometry::Point3& origin);
    Geometry::Point3 axisOrigin() const { return m_axisOrigin; }

    void setAxisDirection(const Geometry::Vector3& direction);
    Geometry::Vector3 axisDirection() const { return m_axisDirection; }

    void setTotalAngleDeg(double angleDeg);
    double totalAngleDeg() const { return m_totalAngleDeg; }

    void setEqualSpacing(bool equalSpacing);
    bool isEqualSpacing() const { return m_equalSpacing; }

    void setFuseWithParent(bool fuse);
    bool fuseWithParent() const { return m_fuseWithParent; }
    bool keepAsSeparateBodies() const { return !m_fuseWithParent && m_scope == PatternScope::Bodies; }

    void setAxisTopoRef(const TopoRef& ref);
    const TopoRef& axisTopoRef() const noexcept { return m_axisTopoRef; }
    void setMirrorFaceRef(const TopoRef& ref);
    const TopoRef& mirrorFaceRef() const noexcept { return m_mirrorFaceRef; }

    // === Outputs ===
    const std::vector<TopoDS_Shape>& resultBodies() const { return m_resultBodies; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_targetBody = nullptr;
    Pattern3DMode m_mode = Pattern3DMode::Linear;
    PatternScope m_scope = PatternScope::Bodies;
    std::vector<IFeature*> m_seedFeatures;

    Geometry::Plane m_mirrorPlane = Geometry::Plane::YZ();
    Geometry::Vector3 m_linearDirection = Geometry::Vector3::unitX();
    double m_linearSpacingMm = 25.0;
    int m_count = 2;

    bool m_dir2Enabled = false;
    Geometry::Vector3 m_linearDirection2 = Geometry::Vector3::unitY();
    double m_linearSpacing2Mm = 25.0;
    int m_count2 = 2;

    std::vector<int> m_skippedIndices;

    Geometry::Point3 m_axisOrigin = Geometry::Point3::origin();
    Geometry::Vector3 m_axisDirection = Geometry::Vector3::unitZ();
    double m_totalAngleDeg = 360.0;
    bool m_equalSpacing = true;
    bool m_fuseWithParent = false;

    TopoRef m_axisTopoRef{};
    TopoRef m_mirrorFaceRef{};

    std::vector<TopoDS_Shape> m_resultBodies;
    TopoDS_Shape m_shape;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
