// libs/TubeCAD.Model/src/Documents/PartDocument.cpp
#include <TubeCAD/Model/Documents/PartDocument.h>
#include "PartDocumentSurfaceOps.h"
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>
#include <TopoDS.hxx>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <climits>

namespace TubeCAD::Model {

PartDocument::PartDocument(QObject* parent)
    : IDocument(parent)
    , m_dependencyGraph(std::make_unique<Parametric::DependencyGraph>(this))
{
    initDefaultReferencePlanes();
}

void PartDocument::initDefaultReferencePlanes() {
    m_referencePlanes.clear();
    m_referencePlanes.push_back({-1, "Front", Geometry::Plane::XY(), true, true});
    m_referencePlanes.push_back({-2, "Top", Geometry::Plane::XZ(), true, true});
    m_referencePlanes.push_back({-3, "Right", Geometry::Plane::YZ(), true, true});
}

void PartDocument::clearForLoad() {
    m_features.clear();
    m_sketches.clear();
    m_dependencyGraph->clear();
    m_bodyRegistry.clear();
    m_combinedShape = TopoDS_Shape();
    initDefaultReferencePlanes();
    m_nextObjectId = 1;
    m_rollbackIndex = -1;
}

void PartDocument::syncDependencyOrderRanks() {
    if (!m_dependencyGraph) return;
    std::vector<int> orderedIds;
    orderedIds.reserve(m_sketches.size() + m_features.size());
    for (const auto& s : m_sketches) { if (s) orderedIds.push_back(s->id()); }
    for (const auto& f : m_features) { if (f) orderedIds.push_back(f->id()); }
    m_dependencyGraph->syncTimelineOrder(orderedIds);
}

void PartDocument::takeStateFrom(PartDocument& other) {
    if (this == &other) return;
    m_name = std::move(other.m_name);
    m_defaultOuterDiameter = other.m_defaultOuterDiameter;
    m_defaultWallThickness = other.m_defaultWallThickness;
    m_defaultBendRadius = other.m_defaultBendRadius;
    m_referencePlanes = std::move(other.m_referencePlanes);
    m_sketches = std::move(other.m_sketches);
    m_features = std::move(other.m_features);
    m_nextObjectId = other.m_nextObjectId;
    m_rollbackIndex = other.m_rollbackIndex;
    m_dependencyGraph->clear();
    for (const auto& s : m_sketches) {
        if (s) {
            s->setHostDocument(this);
            m_dependencyGraph->addObject(s.get());
        }
    }
    for (const auto& f : m_features) { if (f) m_dependencyGraph->addObject(f.get()); }
    for (const auto& s : m_sketches) { if (s) m_dependencyGraph->updateDependencies(s->id()); }
    for (const auto& f : m_features) { if (f) m_dependencyGraph->updateDependencies(f->id()); }
    syncDependencyOrderRanks();
    updateCombinedShape();
    other.clearForLoad();
}

void PartDocument::setNextObjectId(int nextId) {
    int floorId = std::max(1, nextId);
    auto bump = [&](int id) { if (id >= floorId && id < INT_MAX) floorId = id + 1; };
    for (const auto& rp : m_referencePlanes) bump(rp.id);
    for (const auto& s : m_sketches) if (s) bump(s->id());
    for (const auto& f : m_features) if (f) bump(f->id());
    m_nextObjectId = floorId;
}

PartDocument::~PartDocument() = default;

void PartDocument::setName(const QString& name) {
    if (m_name != name) {
        m_name = name;
        emit nameChanged(name);
        setModified(true);
    }
}

void PartDocument::setModified(bool modified) {
    if (m_isModified != modified) {
        m_isModified = modified;
        if (modified) {
            emit this->modified();
        }
    }
}

// === File Operations ===

bool PartDocument::save() {
    if (m_filePath.isEmpty()) {
        return false;
    }
    return saveAs(m_filePath);
}

bool PartDocument::saveAs(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }

    QJsonObject root;
    root["version"] = "2.0";
    root["type"] = "Part";
    root["name"] = m_name;

    QJsonObject defaults;
    defaults["outerDiameter"] = m_defaultOuterDiameter;
    defaults["wallThickness"] = m_defaultWallThickness;
    defaults["bendRadius"] = m_defaultBendRadius;
    root["defaults"] = defaults;

    QJsonArray featuresArray;
    for (const auto& feature : m_features) {
        QJsonObject featureObj;
        featureObj["id"] = feature->id();
        featureObj["name"] = feature->name();
        featureObj["type"] = feature->typeName();
        featureObj["suppressed"] = feature->isSuppressed();

        if (auto* tube = dynamic_cast<TubeFeature*>(feature.get())) {
            featureObj["outerDiameter"] = tube->outerDiameter();
            featureObj["wallThickness"] = tube->wallThickness();
            featureObj["bendRadius"] = tube->bendRadius();
            featureObj["state"] = static_cast<int>(tube->state());
        }

        featuresArray.append(featureObj);
    }
    root["features"] = featuresArray;

    QJsonArray sketchesArray;
    for (const auto& sketch : m_sketches) {
        QJsonObject sketchObj;
        sketchObj["id"] = sketch->id();
        sketchObj["name"] = sketch->name();
        sketchesArray.append(sketchObj);
    }
    root["sketches"] = sketchesArray;

    QJsonDocument doc(root);
    file.write(doc.toJson());
    file.close();

    m_filePath = path;
    setModified(false);
    emit saved();
    return true;
}

bool PartDocument::load(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    QJsonObject root = doc.object();

    const QString version = root["version"].toString();
    if (version != "2.0") {
        return false;
    }

    m_name = root["name"].toString();

    const QJsonObject defaults = root["defaults"].toObject();
    m_defaultOuterDiameter = defaults["outerDiameter"].toDouble(50.8);
    m_defaultWallThickness = defaults["wallThickness"].toDouble(3.0);
    m_defaultBendRadius = defaults["bendRadius"].toDouble(76.2);

    m_features.clear();
    m_sketches.clear();
    m_dependencyGraph->clear();
    m_bodyRegistry.clear();
    m_combinedShape = TopoDS_Shape();

    const QJsonArray featuresArray = root["features"].toArray();
    for (const QJsonValue& val : featuresArray) {
        const QJsonObject featureObj = val.toObject();
        const QString type = featureObj["type"].toString();

        if (type == "TubeFeature") {
            const int id = featureObj["id"].toInt();
            auto tube = std::make_unique<TubeFeature>(id);
            tube->setName(featureObj["name"].toString());
            tube->setSuppressed(featureObj["suppressed"].toBool());
            tube->setOuterDiameter(featureObj["outerDiameter"].toDouble());
            tube->setWallThickness(featureObj["wallThickness"].toDouble());
            tube->setBendRadius(featureObj["bendRadius"].toDouble());
            tube->setState(static_cast<TubeState>(featureObj["state"].toInt()));

            m_dependencyGraph->addObject(tube.get());
            m_features.push_back(std::move(tube));

            if (id >= m_nextObjectId && id < INT_MAX) m_nextObjectId = id + 1;
        }
    }

    m_filePath = path;
    setModified(false);
    emit loaded();
    return true;
}

bool PartDocument::exportSTEP(const QString& path) const {
    return StepPartExporter::exportDocument(*this, path).ok;
}

bool PartDocument::exportSTL(const QString& path) const {
    Q_UNUSED(path);
    return false;
}

// === Feature Management ===

void PartDocument::addFeature(std::unique_ptr<IFeature> feature) {
    if (!feature) return;
    bindDatumFeatureOwner(feature.get());
    const int id = feature->id();
    if (id >= m_nextObjectId && id < INT_MAX) m_nextObjectId = id + 1;
    m_dependencyGraph->addObject(feature.get());
    if (m_rollbackIndex >= 0 && m_rollbackIndex <= static_cast<int>(m_features.size())) {
        m_features.insert(m_features.begin() + m_rollbackIndex, std::move(feature));
        ++m_rollbackIndex;
    } else {
        m_features.push_back(std::move(feature));
    }
    syncDependencyOrderRanks();
    setModified(true);
    emit featureAdded(id);
}

void PartDocument::setRollbackIndex(int index) {
    const int clamped = (index < 0 || index >= static_cast<int>(m_features.size()))
        ? -1
        : index;
    if (m_rollbackIndex != clamped) {
        m_rollbackIndex = clamped;
        recompute();
    }
}

bool PartDocument::isFeatureRolledBack(int featureId) const {
    if (m_rollbackIndex < 0) return false;
    for (size_t i = 0; i < m_features.size(); ++i) {
        if (m_features[i] && m_features[i]->id() == featureId) {
            return static_cast<int>(i) >= m_rollbackIndex;
        }
    }
    return false;
}

IFeature* PartDocument::feature(int id) const {
    for (const auto& f : m_features) if (f->id() == id) return f.get();
    return nullptr;
}

std::vector<IFeature*> PartDocument::features() const {
    std::vector<IFeature*> result;
    result.reserve(m_features.size());
    for (const auto& f : m_features) result.push_back(f.get());
    return result;
}

// === Tube-Specific ===

TubeFeature* PartDocument::addTube(const QString& name) {
    auto tube = std::make_unique<TubeFeature>(m_nextObjectId++);
    if (!name.isEmpty()) {
        tube->setName(name);
    }
    tube->setOuterDiameter(m_defaultOuterDiameter);
    tube->setWallThickness(m_defaultWallThickness);
    tube->setBendRadius(m_defaultBendRadius);

    TubeFeature* ptr = tube.get();
    addFeature(std::move(tube));
    return ptr;
}

std::vector<TubeFeature*> PartDocument::tubeFeatures() const {
    std::vector<TubeFeature*> result;
    for (const auto& f : m_features) {
        if (auto* tube = dynamic_cast<TubeFeature*>(f.get())) {
            result.push_back(tube);
        }
    }
    return result;
}

bool PartDocument::buildAllTubes() {
    bool success = true;
    for (auto* tube : tubeFeatures()) {
        tube->setDirty(true);
        if (!tube->recompute()) {
            success = false;
        }
    }
    updateCombinedShape();
    return success;
}

// === Sketch Management ===

Sketch* PartDocument::addSketch(const Geometry::Plane& plane) {
    return addSketchWithId(m_nextObjectId++, plane);
}

Sketch* PartDocument::addSketchWithId(int id, const Geometry::Plane& plane) {
    if (id <= 0) id = m_nextObjectId++;
    if (id >= m_nextObjectId && id < INT_MAX) m_nextObjectId = id + 1;
    auto sketch = std::make_unique<Sketch>(id, plane);
    sketch->setHostDocument(this);
    Sketch* ptr = sketch.get();
    m_dependencyGraph->addObject(ptr);
    m_sketches.push_back(std::move(sketch));
    syncDependencyOrderRanks();
    setModified(true);
    return ptr;
}

bool PartDocument::attachSketchToReferencePlane(int sketchId, int referencePlaneId, bool flipNormal) {
    Sketch* sk = sketch(sketchId);
    const ReferencePlane* rp = referencePlane(referencePlaneId);
    if (!sk || !rp) return false;

    Geometry::Plane newPlane = sk->plane();
    const SketchHostSupport sup = SketchHostSupportOps::buildReferencePlaneSupport(
        referencePlaneId, rp->plane, sk->plane(), true, flipNormal, newPlane);
    sk->setHostDocument(this);
    sk->setHostSupport(sup);
    sk->setPlane(newPlane);
    if (m_dependencyGraph) {
        m_dependencyGraph->updateDependencies(sketchId);
        syncDependencyOrderRanks();
        m_dependencyGraph->markDirty(sketchId);
    }
    setModified(true);
    return true;
}

bool PartDocument::attachSketchToSolidFace(int sketchId, int hostFeatureId, const TopoRef& faceRef, bool flipNormal) {
    Sketch* sk = sketch(sketchId);
    IFeature* hostFeat = feature(hostFeatureId);
    if (!sk || !hostFeat || !faceRef.isValidRef() || !hostFeat->hasShape()) return false;

    const auto res = TopoRefResolver::resolveFace(
        faceRef, hostFeat->shape(), hostFeat->id(), hostFeat->shapeHistory());
    if (!res.isValid()) return false;

    SketchHostSupport newSupport;
    Geometry::Plane newPlane = sk->plane();
    if (!SketchHostSupportOps::buildSolidFaceSupport(
            hostFeatureId, faceRef, TopoDS::Face(res.shape),
            sk->plane(), true, flipNormal, newSupport, newPlane)) {
        return false;
    }

    const SketchHostSupport prevSupport = sk->hostSupport();
    const Geometry::Plane prevPlane = sk->plane();
    sk->setHostDocument(this);
    sk->setHostSupport(newSupport);
    if (m_dependencyGraph) {
        m_dependencyGraph->updateDependencies(sketchId);
        syncDependencyOrderRanks();
        if (m_dependencyGraph->hasCircularDependency()) {
            sk->setHostSupport(prevSupport);
            sk->setPlane(prevPlane);
            m_dependencyGraph->updateDependencies(sketchId);
            syncDependencyOrderRanks();
            return false;
        }
        sk->setPlane(newPlane);
        m_dependencyGraph->markDirty(sketchId);
    } else {
        sk->setPlane(newPlane);
    }
    setModified(true);
    return true;
}

void PartDocument::clearSketchHostSupport(int sketchId) {
    Sketch* sk = sketch(sketchId);
    if (!sk) return;
    sk->clearHostSupport();
    if (m_dependencyGraph) {
        m_dependencyGraph->updateDependencies(sketchId);
        syncDependencyOrderRanks();
    }
    setModified(true);
}

void PartDocument::syncSketchDependencies() {
    if (!m_dependencyGraph) return;
    for (const auto& s : m_sketches) {
        if (!s) continue;
        s->setHostDocument(this);
        m_dependencyGraph->updateDependencies(s->id());
    }
    for (const auto& f : m_features) {
        if (f) m_dependencyGraph->updateDependencies(f->id());
    }
    syncDependencyOrderRanks();
}

bool PartDocument::hasCircularDependency() const {
    return m_dependencyGraph && m_dependencyGraph->hasCircularDependency();
}

Sketch* PartDocument::sketch(int id) const {
    for (const auto& s : m_sketches) if (s && s->id() == id) return s.get();
    return nullptr;
}

std::vector<Sketch*> PartDocument::sketches() const {
    std::vector<Sketch*> result;
    result.reserve(m_sketches.size());
    for (const auto& s : m_sketches) result.push_back(s.get());
    return result;
}

// === Reference Planes ===

const ReferencePlane* PartDocument::referencePlane(int id) const {
    for (const auto& rp : m_referencePlanes) if (rp.id == id) return &rp;
    return nullptr;
}

const ReferencePlane* PartDocument::referencePlaneByName(const QString& name) const {
    for (const auto& rp : m_referencePlanes) if (rp.name == name) return &rp;
    return nullptr;
}

int PartDocument::addReferencePlane(const QString& name, const Geometry::Plane& plane) {
    return addReferencePlaneWithId(m_nextObjectId++, name, plane, true);
}

int PartDocument::addReferencePlaneWithId(int id, const QString& name, const Geometry::Plane& plane, bool visible) {
    for (auto& existing : m_referencePlanes) {
        if (existing.id == id) {
            existing.name = name;
            existing.plane = plane;
            existing.isVisible = visible;
            for (const auto& s : m_sketches) {
                if (s && s->hostSupport().kind == SketchHostKind::ReferencePlane &&
                    s->hostSupport().referencePlaneId == id) {
                    s->setDirty(true);
                    if (m_dependencyGraph) m_dependencyGraph->markDirty(s->id());
                }
            }
            setModified(true);
            return id;
        }
    }
    if (id == 0) id = m_nextObjectId++;
    if (id >= m_nextObjectId && id < INT_MAX) m_nextObjectId = id + 1;
    m_referencePlanes.push_back({id, name, plane, visible, false});
    for (const auto& s : m_sketches) {
        if (s && s->hostSupport().kind == SketchHostKind::ReferencePlane &&
            s->hostSupport().referencePlaneId == id) {
            s->setDirty(true);
            if (m_dependencyGraph) m_dependencyGraph->markDirty(s->id());
        }
    }
    setModified(true);
    return id;
}

bool PartDocument::removeReferencePlane(int id) {
    for (auto it = m_referencePlanes.begin(); it != m_referencePlanes.end(); ++it) {
        if (it->id == id) {
            if (it->isDefault) return false;
            m_referencePlanes.erase(it);
            for (const auto& s : m_sketches) {
                if (s && s->hostSupport().kind == SketchHostKind::ReferencePlane &&
                    s->hostSupport().referencePlaneId == id) {
                    s->setDirty(true);
                    if (m_dependencyGraph) m_dependencyGraph->markDirty(s->id());
                }
            }
            setModified(true);
            return true;
        }
    }
    return false;
}

void PartDocument::setReferencePlaneVisible(int id, bool visible) {
    for (auto& rp : m_referencePlanes) {
        if (rp.id == id) {
            if (rp.isVisible != visible) {
                rp.isVisible = visible;
                emit referencePlaneVisibilityChanged(id, visible);
            }
            return;
        }
    }
}

std::vector<int> PartDocument::missingTopoRefFeatures() const {
    return PartDocumentSurfaceOps::collectMissingTopoRefFeatures(*this);
}

bool PartDocument::reattachFeatureReference(int featureId, int newHostFeatureId, const TopoDS_Face& newHostFace) {
    return PartDocumentSurfaceOps::reattachFeatureReference(*this, featureId, newHostFeatureId, newHostFace);
}

} // namespace TubeCAD::Model
