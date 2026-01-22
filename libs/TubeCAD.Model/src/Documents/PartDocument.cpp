// libs/TubeCAD.Model/src/Documents/PartDocument.cpp
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>
#include <TubeCAD/Model/Features/SketchBasedFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

namespace TubeCAD::Model {

PartDocument::PartDocument(QObject* parent)
    : IDocument(parent)
    , m_dependencyGraph(std::make_unique<Parametric::DependencyGraph>(this))
{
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

    // Save default parameters
    QJsonObject defaults;
    defaults["outerDiameter"] = m_defaultOuterDiameter;
    defaults["wallThickness"] = m_defaultWallThickness;
    defaults["bendRadius"] = m_defaultBendRadius;
    root["defaults"] = defaults;

    // Save features
    QJsonArray featuresArray;
    for (const auto& feature : m_features) {
        QJsonObject featureObj;
        featureObj["id"] = feature->id();
        featureObj["name"] = feature->name();
        featureObj["type"] = feature->typeName();
        featureObj["suppressed"] = feature->isSuppressed();

        // Type-specific serialization
        if (auto* tube = dynamic_cast<TubeFeature*>(feature.get())) {
            featureObj["outerDiameter"] = tube->outerDiameter();
            featureObj["wallThickness"] = tube->wallThickness();
            featureObj["bendRadius"] = tube->bendRadius();
            featureObj["state"] = static_cast<int>(tube->state());
        }

        featuresArray.append(featureObj);
    }
    root["features"] = featuresArray;

    // Save sketches
    QJsonArray sketchesArray;
    for (const auto& sketch : m_sketches) {
        QJsonObject sketchObj;
        sketchObj["id"] = sketch->id();
        sketchObj["name"] = sketch->name();
        // TODO: Save sketch geometry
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

    // Check version
    QString version = root["version"].toString();
    if (version != "2.0") {
        // TODO: Handle migration from v1.0
        return false;
    }

    m_name = root["name"].toString();

    // Load defaults
    QJsonObject defaults = root["defaults"].toObject();
    m_defaultOuterDiameter = defaults["outerDiameter"].toDouble(50.8);
    m_defaultWallThickness = defaults["wallThickness"].toDouble(3.0);
    m_defaultBendRadius = defaults["bendRadius"].toDouble(76.2);

    // Clear existing
    m_features.clear();
    m_sketches.clear();
    m_dependencyGraph->clear();

    // Load features
    QJsonArray featuresArray = root["features"].toArray();
    for (const QJsonValue& val : featuresArray) {
        QJsonObject featureObj = val.toObject();
        QString type = featureObj["type"].toString();

        if (type == "TubeFeature") {
            int id = featureObj["id"].toInt();
            auto tube = std::make_unique<TubeFeature>(id);
            tube->setName(featureObj["name"].toString());
            tube->setSuppressed(featureObj["suppressed"].toBool());
            tube->setOuterDiameter(featureObj["outerDiameter"].toDouble());
            tube->setWallThickness(featureObj["wallThickness"].toDouble());
            tube->setBendRadius(featureObj["bendRadius"].toDouble());
            tube->setState(static_cast<TubeState>(featureObj["state"].toInt()));

            m_dependencyGraph->addObject(tube.get());
            m_features.push_back(std::move(tube));

            if (id >= m_nextFeatureId) m_nextFeatureId = id + 1;
        }
    }

    m_filePath = path;
    setModified(false);
    emit loaded();
    return true;
}

bool PartDocument::exportSTEP(const QString& path) const {
    // TODO: Implement STEP export using OCCT
    Q_UNUSED(path);
    return false;
}

bool PartDocument::exportSTL(const QString& path) const {
    // TODO: Implement STL export using OCCT
    Q_UNUSED(path);
    return false;
}

// === Feature Management ===

void PartDocument::addFeature(std::unique_ptr<IFeature> feature) {
    int id = feature->id();
    m_dependencyGraph->addObject(feature.get());
    m_features.push_back(std::move(feature));
    setModified(true);
    emit featureAdded(id);
}

bool PartDocument::removeFeature(int featureId) {
    for (auto it = m_features.begin(); it != m_features.end(); ++it) {
        if ((*it)->id() == featureId) {
            m_dependencyGraph->removeObject(featureId);
            m_features.erase(it);
            setModified(true);
            emit featureRemoved(featureId);
            return true;
        }
    }
    return false;
}

IFeature* PartDocument::feature(int id) const {
    for (const auto& f : m_features) {
        if (f->id() == id) return f.get();
    }
    return nullptr;
}

std::vector<IFeature*> PartDocument::features() const {
    std::vector<IFeature*> result;
    result.reserve(m_features.size());
    for (const auto& f : m_features) {
        result.push_back(f.get());
    }
    return result;
}

// === Tube-Specific ===

TubeFeature* PartDocument::addTube(const QString& name) {
    auto tube = std::make_unique<TubeFeature>(m_nextFeatureId++);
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
    auto sketch = std::make_unique<Sketch>(m_nextSketchId++, plane);
    Sketch* ptr = sketch.get();
    m_sketches.push_back(std::move(sketch));
    setModified(true);
    return ptr;
}

std::vector<Sketch*> PartDocument::sketches() const {
    std::vector<Sketch*> result;
    result.reserve(m_sketches.size());
    for (const auto& s : m_sketches) {
        result.push_back(s.get());
    }
    return result;
}

bool PartDocument::removeSketch(Sketch* sketch) {
    if (!sketch) return false;

    auto it = std::find_if(m_sketches.begin(), m_sketches.end(),
        [sketch](const std::unique_ptr<Sketch>& s) {
            return s.get() == sketch;
        });

    if (it == m_sketches.end()) {
        return false;
    }

    emit sketchRemoved(sketch);
    m_sketches.erase(it);
    setModified(true);

    return true;
}

bool PartDocument::isSketchUsedByFeature(Sketch* sketch) const {
    for (const auto& feature : m_features) {
        if (auto* sbf = dynamic_cast<SketchBasedFeature*>(feature.get())) {
            if (sbf->sketch() == sketch) {
                return true;
            }
        }
    }
    return false;
}

// === Recompute ===

void PartDocument::recompute() {
    emit recomputeStarted();

    // Get topologically sorted order
    auto order = m_dependencyGraph->recomputeOrder();

    for (int id : order) {
        auto* obj = m_dependencyGraph->object(id);
        if (obj && obj->isDirty()) {
            obj->recompute();
            emit featureModified(id);
        }
    }

    updateCombinedShape();
    emit recomputeFinished();
}

void PartDocument::rebuild() {
    // Mark all features dirty
    for (const auto& f : m_features) {
        f->setDirty(true);
    }
    recompute();
}

void PartDocument::updateCombinedShape() {
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);

    for (const auto& f : m_features) {
        if (!f->isSuppressed() && f->hasShape()) {
            builder.Add(compound, f->shape());
        }
    }

    m_combinedShape = compound;
}

} // namespace TubeCAD::Model
