// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ShellFeature.h
#pragma once

#include "IFeature.h"
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

/**
 * @brief Parametric hollow/shell solid feature (M3-04).
 *
 * Hollows targetBody with uniform wallThicknessMm removing one or more open faces
 * using OCCT BRepOffsetAPI_MakeThickSolid::MakeThickSolidByJoin on a non-destructive copy.
 */
class ShellFeature : public IFeature {
public:
    explicit ShellFeature(int id);
    ~ShellFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("ShellFeature"); }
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

    void setWallThicknessMm(double thicknessMm);
    double wallThicknessMm() const { return m_wallThicknessMm; }

    void setOpenFaceIndices(const std::vector<int>& indices);
    const std::vector<int>& openFaceIndices() const { return m_openFaceIndices; }

    void setOpenFaceRefs(const std::vector<TopoRef>& refs);
    const std::vector<TopoRef>& openFaceRefs() const noexcept { return m_openFaceRefs; }
    int unresolvedFaceRefCount() const noexcept { return m_unresolvedFaceRefCount; }
    TopoRefState lastResolveState() const noexcept { return m_lastResolveState; }

    void setOutward(bool outward);
    bool isOutward() const { return m_outward; }

    void setHollowCavity(bool hollow);
    bool isHollowCavity() const { return m_hollowCavity; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_targetBody = nullptr;
    double m_wallThicknessMm = 3.0;
    std::vector<int> m_openFaceIndices;
    std::vector<TopoRef> m_openFaceRefs;
    int m_unresolvedFaceRefCount = 0;
    TopoRefState m_lastResolveState = TopoRefState::Valid;
    bool m_outward = false;
    bool m_hollowCavity = false;

    TopoDS_Shape m_shape;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
