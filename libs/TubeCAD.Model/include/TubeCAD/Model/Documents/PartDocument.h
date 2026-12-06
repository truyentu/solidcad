// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h
#pragma once

#include "BodyRegistry.h"
#include "IDocument.h"
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Parametric/DependencyGraph.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <vector>
#include <memory>
#include <utility>

#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

class IFeature;
class Sketch;
class TubeFeature;
struct StlExtrudeTarget;

struct DetachedFeatureRecord {
    std::unique_ptr<IFeature> feature;
    int originalIndex = 0;
    bool wasRolledBack = false;
    std::vector<std::pair<int, int>> detachedChildSlots;
};

/**
 * @brief Reference plane for sketching (Front, Top, Right, or user-defined)
 */
struct ReferencePlane {
    int id = 0;
    QString name;
    Geometry::Plane plane;
    bool isVisible = true;
    bool isDefault = true;  // true for Front/Top/Right, false for user-created
};

/**
 * @brief Part document - manages features, sketches, dependency graph, and active solid bodies.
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
    void addFeature(std::unique_ptr<IFeature> feature);
    bool removeFeature(int featureId);
    DetachedFeatureRecord detachFeatureForUndo(int featureId);
    bool restoreDetachedFeature(DetachedFeatureRecord record);
    IFeature* feature(int id) const;
    std::vector<IFeature*> features() const;
    int featureCount() const { return static_cast<int>(m_features.size()); }
    int rollbackIndex() const { return m_rollbackIndex; }
    void setRollbackIndex(int index);
    bool isFeatureRolledBack(int featureId) const;
    int nextObjectId() { return m_nextObjectId++; }
    void setNextObjectId(int nextId);
    int nextObjectIdValue() const { return m_nextObjectId; }
    void clearForLoad();
    void takeStateFrom(PartDocument& other);

    // === Tube-Specific (for RollCageProject compatibility) ===
    TubeFeature* addTube(const QString& name = QString());
    std::vector<TubeFeature*> tubeFeatures() const;
    bool buildAllTubes();

    // === Sketch Management ===
    Sketch* addSketch(const Geometry::Plane& plane);
    Sketch* addSketchWithId(int id, const Geometry::Plane& plane);
    Sketch* sketch(int id) const;
    std::vector<Sketch*> sketches() const;
    bool removeSketch(Sketch* sketch);
    std::unique_ptr<Sketch> detachSketchForUndo(int sketchId);
    bool restoreDetachedSketch(std::unique_ptr<Sketch> sketch);
    bool isSketchUsedByFeature(Sketch* sketch) const;
    bool attachSketchToReferencePlane(int sketchId, int referencePlaneId, bool flipNormal = false);
    bool attachSketchToSolidFace(int sketchId, int hostFeatureId, const TopoRef& faceRef, bool flipNormal = false);
    void clearSketchHostSupport(int sketchId);
    void syncSketchDependencies();
    bool hasCircularDependency() const;

    // === Recompute ===
    void recompute();
    void rebuild();
    void markDirty(int objectId);
    int rebindUpToStlTargets(const StlExtrudeTarget& target);
    std::vector<int> missingTopoRefFeatures() const;
    bool reattachFeatureReference(int featureId, int newHostFeatureId, const TopoDS_Face& newHostFace);

    // === Combined Shape & Body Ownership ===
    const TopoDS_Shape& shape() const { return m_combinedShape; }
    const BodyRegistry& bodyRegistry() const { return m_bodyRegistry; }

    // === Default Parameters ===
    double defaultOuterDiameter() const { return m_defaultOuterDiameter; }
    void setDefaultOuterDiameter(double od) { m_defaultOuterDiameter = od; }

    double defaultWallThickness() const { return m_defaultWallThickness; }
    void setDefaultWallThickness(double wt) { m_defaultWallThickness = wt; }

    double defaultBendRadius() const { return m_defaultBendRadius; }
    void setDefaultBendRadius(double br) { m_defaultBendRadius = br; }

    // === Reference Planes ===
    const std::vector<ReferencePlane>& referencePlanes() const { return m_referencePlanes; }
    const ReferencePlane* referencePlane(int id) const;
    const ReferencePlane* referencePlaneByName(const QString& name) const;
    int addReferencePlane(const QString& name, const Geometry::Plane& plane);
    int addReferencePlaneWithId(int id, const QString& name, const Geometry::Plane& plane, bool visible);
    bool removeReferencePlane(int id);
    void setReferencePlaneVisible(int id, bool visible);
    int findReferencePlaneFeatureId(int planeId) const;
    bool updateReferencePlaneGeometry(int planeId, const Geometry::Plane& newPlane);

signals:
    void featureAdded(int featureId);
    void featureRemoved(int featureId);
    void featureModified(int featureId);
    void sketchRemoved(Sketch* sketch);
    void referencePlaneVisibilityChanged(int planeId, bool visible);
    void recomputeStarted();
    void recomputeFinished();

private:
    void initDefaultReferencePlanes();
    void bindDatumFeatureOwner(IFeature* feat);
    void syncDependencyOrderRanks();
    void updateCombinedShape();

    QString m_name = "Untitled";
    QString m_filePath;
    bool m_isModified = false;

    std::vector<std::unique_ptr<IFeature>> m_features;
    std::vector<std::unique_ptr<Sketch>> m_sketches;

    std::unique_ptr<Parametric::DependencyGraph> m_dependencyGraph;

    BodyRegistry m_bodyRegistry;
    TopoDS_Shape m_combinedShape;

    // Default parameters for new tubes
    double m_defaultOuterDiameter = 50.8;  // 2"
    double m_defaultWallThickness = 3.0;
    double m_defaultBendRadius = 76.2;     // 3"

    // Reference planes (Front, Top, Right + user-defined)
    std::vector<ReferencePlane> m_referencePlanes;

    // Use single counter for all objects to avoid ID conflicts
    int m_nextObjectId = 1;
    int m_rollbackIndex = -1; // -1 = rolled to end; 0..N = active rollback position
};

} // namespace TubeCAD::Model
