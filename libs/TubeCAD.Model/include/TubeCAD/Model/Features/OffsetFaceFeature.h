// libs/TubeCAD.Model/include/TubeCAD/Model/Features/OffsetFaceFeature.h
#pragma once

#include "IFeature.h"
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

/**
 * @brief Direct Push-Pull face offset feature (M3-04).
 *
 * Offsets a selected face on targetBody by offsetMm along its outward normal
 * (positive = push outward, negative = pull inward). Uses an exact non-destructive
 * planar prism Fuse/Cut + same-domain unification for planar faces and falls back
 * to BRepOffset_MakeOffset for curved faces.
 */
class OffsetFaceFeature : public IFeature {
public:
    explicit OffsetFaceFeature(int id);
    ~OffsetFaceFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("OffsetFaceFeature"); }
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

    void setFaceIndex(int faceIndex);
    int faceIndex() const { return m_faceIndex; }

    void setFaceRef(const TopoRef& ref);
    const TopoRef& faceRef() const noexcept { return m_faceRef; }
    bool hasFaceRef() const noexcept { return m_faceRef.isValidRef(); }

    void setExtraFaceRefs(const std::vector<TopoRef>& refs);
    const std::vector<TopoRef>& extraFaceRefs() const noexcept { return m_extraFaceRefs; }

    int unresolvedFaceRefCount() const noexcept { return m_unresolvedFaceRefCount; }
    TopoRefState lastResolveState() const noexcept { return m_lastResolveState; }

    void setOffsetMm(double offsetMm);
    double offsetMm() const { return m_offsetMm; }

    /**
     * @brief Find the 0-based TopAbs_FACE index whose outward normal best matches (nx, ny, nz).
     * Returns -1 if no face meets minDot.
     */
    static int findFaceIndexByNormal(const TopoDS_Shape& shape,
                                     double nx, double ny, double nz,
                                     double minDot = 0.99);

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_targetBody = nullptr;
    int m_faceIndex = 0;
    TopoRef m_faceRef;
    std::vector<TopoRef> m_extraFaceRefs;
    int m_unresolvedFaceRefCount = 0;
    TopoRefState m_lastResolveState = TopoRefState::Valid;
    double m_offsetMm = 5.0;

    TopoDS_Shape m_shape;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
