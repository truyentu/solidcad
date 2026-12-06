// libs/TubeCAD.Model/include/TubeCAD/Model/Features/SweepFeature.h
#pragma once

#include "IFeature.h"
#include <TubeCAD/Model/Core/TopoRef.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

class Sketch;

enum class SweepProfileMode {
    SketchProfile = 0,
    CircularProfile = 1
};

/**
 * @brief Sweeps a closed 2D profile sketch OR 1-Click Circular Profile (solid/hollow pipe)
 *        along a 2D path sketch OR 3D B-Rep edge chain (B2-05a).
 */
class SweepFeature : public IFeature {
public:
    explicit SweepFeature(int id);
    ~SweepFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("SweepFeature"); }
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

    // === Sweep Inputs ===
    void setProfileSketch(Sketch* profile);
    Sketch* profileSketch() const { return m_profileSketch; }

    void setPathSketch(Sketch* path);
    Sketch* pathSketch() const { return m_pathSketch; }

    // === B2-05a: 1-Click Circular Profile, Hollow Pipe, 3D B-Rep Edge Path & Merge Result ===
    void setProfileMode(SweepProfileMode mode) { if (m_profileMode != mode) { m_profileMode = mode; m_isDirty = true; } }
    SweepProfileMode profileMode() const { return m_profileMode; }

    void setCircularDiameterMm(double d) { if (m_circularDiameterMm != d) { m_circularDiameterMm = d; m_isDirty = true; } }
    double circularDiameterMm() const { return m_circularDiameterMm; }

    void setThinWallThicknessMm(double wt) { if (m_thinWallThicknessMm != wt) { m_thinWallThicknessMm = wt; m_isDirty = true; } }
    double thinWallThicknessMm() const { return m_thinWallThicknessMm; }

    void setPathEdgeRefs(const std::vector<TopoRef>& refs, IFeature* sourceBody)
    {
        m_pathEdgeRefs = refs;
        m_pathSourceBody = sourceBody;
        m_isDirty = true;
    }
    const std::vector<TopoRef>& pathEdgeRefs() const { return m_pathEdgeRefs; }
    IFeature* pathSourceBody() const { return m_pathSourceBody; }

    void setMergeResult(bool merge) { if (m_mergeResult != merge) { m_mergeResult = merge; m_isDirty = true; } }
    bool mergeResult() const { return m_mergeResult; }

    void setMergeTargetFeature(IFeature* target) { if (m_mergeTargetFeature != target) { m_mergeTargetFeature = target; m_isDirty = true; } }
    IFeature* mergeTargetFeature() const { return m_mergeTargetFeature; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    Sketch* m_profileSketch = nullptr;
    Sketch* m_pathSketch = nullptr;
    SweepProfileMode m_profileMode = SweepProfileMode::SketchProfile;
    double m_circularDiameterMm = 20.0;
    double m_thinWallThicknessMm = 0.0;
    std::vector<TopoRef> m_pathEdgeRefs;
    IFeature* m_pathSourceBody = nullptr;
    bool m_mergeResult = false;
    IFeature* m_mergeTargetFeature = nullptr;
    TopoDS_Shape m_shape;
};

} // namespace TubeCAD::Model
