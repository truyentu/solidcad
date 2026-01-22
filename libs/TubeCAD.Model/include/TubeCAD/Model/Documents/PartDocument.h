// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h
#pragma once

#include "IDocument.h"
#include <TubeCAD/Parametric/DependencyGraph.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <vector>
#include <memory>

#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

class IFeature;
class Sketch;
class TubeFeature;

/**
 * @brief Part document - contains features that build a single part
 *
 * Manages:
 * - Feature tree (ordered list of features)
 * - Dependency graph
 * - Recompute engine
 * - Combined output shape
 */
class PartDocument : public IDocument {
    Q_OBJECT

public:
    explicit PartDocument(QObject* parent = nullptr);
    ~PartDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Part; }
    QString typeName() const override { return "Part"; }

    QString name() const override { return m_name; }
    void setName(const QString& name) override;

    QString filePath() const override { return m_filePath; }
    void setFilePath(const QString& path) override { m_filePath = path; }

    bool isModified() const override { return m_isModified; }
    void setModified(bool modified) override;

    bool save() override;
    bool saveAs(const QString& path) override;
    bool load(const QString& path) override;

    bool exportSTEP(const QString& path) const override;
    bool exportSTL(const QString& path) const override;

    // === Feature Management ===

    /**
     * @brief Add a feature to the document
     */
    void addFeature(std::unique_ptr<IFeature> feature);

    /**
     * @brief Remove a feature by ID
     */
    bool removeFeature(int featureId);

    /**
     * @brief Get feature by ID
     */
    IFeature* feature(int id) const;

    /**
     * @brief Get all features (ordered)
     */
    std::vector<IFeature*> features() const;

    /**
     * @brief Get feature count
     */
    int featureCount() const { return static_cast<int>(m_features.size()); }

    // === Tube-Specific (for RollCageProject compatibility) ===

    /**
     * @brief Add a new tube feature
     */
    TubeFeature* addTube(const QString& name = QString());

    /**
     * @brief Get all tube features
     */
    std::vector<TubeFeature*> tubeFeatures() const;

    /**
     * @brief Build all tube solids
     */
    bool buildAllTubes();

    // === Sketch Management ===

    /**
     * @brief Add a sketch on a plane
     */
    Sketch* addSketch(const Geometry::Plane& plane);

    /**
     * @brief Get all sketches
     */
    std::vector<Sketch*> sketches() const;

    /**
     * @brief Remove a sketch from document
     * @return true if removed
     */
    bool removeSketch(Sketch* sketch);

    /**
     * @brief Check if sketch is used by any feature
     */
    bool isSketchUsedByFeature(Sketch* sketch) const;

    // === Recompute ===

    /**
     * @brief Recompute all dirty features
     */
    void recompute();

    /**
     * @brief Force recompute all features
     */
    void rebuild();

    // === Combined Shape ===

    /**
     * @brief Get combined shape of all features
     */
    const TopoDS_Shape& shape() const { return m_combinedShape; }

    // === Default Parameters ===
    double defaultOuterDiameter() const { return m_defaultOuterDiameter; }
    void setDefaultOuterDiameter(double od) { m_defaultOuterDiameter = od; }

    double defaultWallThickness() const { return m_defaultWallThickness; }
    void setDefaultWallThickness(double wt) { m_defaultWallThickness = wt; }

    double defaultBendRadius() const { return m_defaultBendRadius; }
    void setDefaultBendRadius(double br) { m_defaultBendRadius = br; }

signals:
    void featureAdded(int featureId);
    void featureRemoved(int featureId);
    void featureModified(int featureId);
    void sketchRemoved(Sketch* sketch);
    void recomputeStarted();
    void recomputeFinished();

private:
    void updateCombinedShape();

    QString m_name = "Untitled";
    QString m_filePath;
    bool m_isModified = false;

    std::vector<std::unique_ptr<IFeature>> m_features;
    std::vector<std::unique_ptr<Sketch>> m_sketches;

    std::unique_ptr<Parametric::DependencyGraph> m_dependencyGraph;

    TopoDS_Shape m_combinedShape;

    // Default parameters for new tubes
    double m_defaultOuterDiameter = 50.8;  // 2"
    double m_defaultWallThickness = 3.0;
    double m_defaultBendRadius = 76.2;     // 3"

    int m_nextFeatureId = 1;
    int m_nextSketchId = 1;
};

} // namespace TubeCAD::Model
