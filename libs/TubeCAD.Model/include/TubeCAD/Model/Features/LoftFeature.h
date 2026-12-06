// libs/TubeCAD.Model/include/TubeCAD/Model/Features/LoftFeature.h
#pragma once

#include "IFeature.h"
#include "LoftGuideAndConnectorOps.h"

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Lofts a smooth or ruled solid through two or more closed section sketches
 *        with Auto-Untwist Loft Connectors, Start/End Normal-to-Profile, Guide Curves & Merge (B2-05b).
 */
class LoftFeature : public IFeature {
public:
    explicit LoftFeature(int id);
    ~LoftFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("LoftFeature"); }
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

    // === Loft Inputs ===
    void setSectionSketches(const std::vector<Sketch*>& sketches);
    void addSectionSketch(Sketch* sketch);
    void clearSectionSketches();
    const std::vector<Sketch*>& sectionSketches() const { return m_sectionSketches; }

    void setRuled(bool ruled);
    bool isRuled() const { return m_ruled; }

    // === B2-05b: Connectors, End Normal-to-Profile, Guide Curves & Merge Result ===
    void setConnectorPhaseOffsets(const std::vector<double>& offsets) { m_connectorPhaseOffsets = offsets; m_isDirty = true; }
    const std::vector<double>& connectorPhaseOffsets() const { return m_connectorPhaseOffsets; }
    const std::vector<Eigen::Vector3d>& computedConnectorPoints3D() const { return m_computedConnectorPts; }

    void setStartConstraint(LoftEndConstraint c) { if (m_startConstraint != c) { m_startConstraint = c; m_isDirty = true; } }
    LoftEndConstraint startConstraint() const { return m_startConstraint; }

    void setEndConstraint(LoftEndConstraint c) { if (m_endConstraint != c) { m_endConstraint = c; m_isDirty = true; } }
    LoftEndConstraint endConstraint() const { return m_endConstraint; }

    void setGuideSketches(const std::vector<Sketch*>& guides) { m_guideSketches = guides; m_isDirty = true; }
    const std::vector<Sketch*>& guideSketches() const { return m_guideSketches; }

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

    std::vector<Sketch*> m_sectionSketches;
    std::vector<double> m_connectorPhaseOffsets;
    std::vector<Eigen::Vector3d> m_computedConnectorPts;
    LoftEndConstraint m_startConstraint = LoftEndConstraint::None;
    LoftEndConstraint m_endConstraint = LoftEndConstraint::None;
    std::vector<Sketch*> m_guideSketches;
    bool m_ruled = false;
    bool m_mergeResult = false;
    IFeature* m_mergeTargetFeature = nullptr;
    TopoDS_Shape m_shape;
};

} // namespace TubeCAD::Model
