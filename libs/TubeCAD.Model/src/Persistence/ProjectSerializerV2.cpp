// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2.cpp
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include "ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

#include <unordered_set>

namespace TubeCAD::Model {

namespace {

void setErr(QString* out, const QString& msg) { if (out) *out = msg; }

bool validateRootObject(const QJsonObject& root, QString* errorOut)
{
    if (root.isEmpty()) {
        setErr(errorOut, QStringLiteral("Project JSON root is empty."));
        return false;
    }
    int schemaVersion = -1;
    if (!detail::readStrictInt(root, QStringLiteral("schemaVersion"), schemaVersion, true, -1, errorOut) ||
        schemaVersion != ProjectSerializerV2::kSchemaVersion) {
        setErr(errorOut, QStringLiteral("Unsupported or missing project schemaVersion (expected %1).")
            .arg(ProjectSerializerV2::kSchemaVersion));
        return false;
    }
    if (root.contains(QStringLiteral("format")) &&
        root.value(QStringLiteral("format")).toString() != QLatin1String("TubeCAD.Project.v2")) {
        setErr(errorOut, QStringLiteral("Unexpected project format identifier."));
        return false;
    }
    if (!root.value(QStringLiteral("document")).isObject()) {
        setErr(errorOut, QStringLiteral("Missing required 'document' object."));
        return false;
    }
    for (const char* objKey : {"scanRef", "scanState", "tubeFrame", "legacyTubeData", "rollCageData"}) {
        const QString key = QString::fromLatin1(objKey);
        if (root.contains(key) && !root.value(key).isObject()) {
            setErr(errorOut, QStringLiteral("Field '%1' must be a JSON object.").arg(key));
            return false;
        }
    }
    for (const char* arrKey : {"referencePlanes", "sketches", "features", "topoRefs"}) {
        const QString key = QString::fromLatin1(arrKey);
        if (root.contains(key) && !root.value(key).isArray()) {
            setErr(errorOut, QStringLiteral("Field '%1' must be a JSON array.").arg(key));
            return false;
        }
    }

    std::unordered_set<int> refPlaneIds;
    for (const QJsonValue& v : root.value(QStringLiteral("referencePlanes")).toArray()) {
        if (!v.isObject()) {
            setErr(errorOut, QStringLiteral("Invalid referencePlane entry in project JSON."));
            return false;
        }
        const QJsonObject po = v.toObject();
        int rpid = -1;
        Geometry::Plane dummy;
        if (!detail::readStrictInt(po, QStringLiteral("id"), rpid, true, -1, errorOut) ||
            !detail::isValidPositiveId(rpid) || !refPlaneIds.insert(rpid).second ||
            !po.value(QStringLiteral("plane")).isObject() ||
            !detail::jsonToPlane(po.value(QStringLiteral("plane")).toObject(), dummy)) {
            setErr(errorOut, QStringLiteral("Invalid or duplicate referencePlane entry in project JSON."));
            return false;
        }
    }

    std::unordered_set<int> sketchIds;
    for (const QJsonValue& v : root.value(QStringLiteral("sketches")).toArray()) {
        if (!v.isObject()) {
            setErr(errorOut, QStringLiteral("Invalid sketch entry in project JSON."));
            return false;
        }
        const QJsonObject so = v.toObject();
        int sid = -1;
        Geometry::Plane dummy;
        if (!detail::readStrictInt(so, QStringLiteral("id"), sid, true, -1, errorOut) ||
            !detail::isValidPositiveId(sid) || !sketchIds.insert(sid).second ||
            !so.value(QStringLiteral("plane")).isObject() ||
            !detail::jsonToPlane(so.value(QStringLiteral("plane")).toObject(), dummy)) {
            setErr(errorOut, QStringLiteral("Invalid or duplicate sketch entry in project JSON."));
            return false;
        }
    }

    std::unordered_set<int> featureIds;
    for (const QJsonValue& v : root.value(QStringLiteral("features")).toArray()) {
        if (!v.isObject()) {
            setErr(errorOut, QStringLiteral("Invalid feature entry in project JSON."));
            return false;
        }
        const QJsonObject fo = v.toObject();
        int fid = -1;
        if (!detail::readStrictInt(fo, QStringLiteral("id"), fid, true, -1, errorOut) ||
            !detail::isValidPositiveId(fid) || !featureIds.insert(fid).second) {
            setErr(errorOut, QStringLiteral("Invalid or duplicate feature ID in project JSON."));
            return false;
        }
        if (sketchIds.count(fid) != 0) {
            setErr(errorOut, QStringLiteral("ID collision between sketch and feature ID %1.").arg(fid));
            return false;
        }
        if (!detail::isKnownFeatureType(fo.value(QStringLiteral("type")).toString())) {
            setErr(errorOut, QStringLiteral("Unknown feature type '%1' in project JSON.")
                .arg(fo.value(QStringLiteral("type")).toString()));
            return false;
        }
    }
    return true;
}

} // namespace

QJsonObject ProjectSerializerV2::serializeToJson(
    const PartDocument& doc,
    const ProjectMetadataV2& meta,
    const QString& projectFilePath)
{
    QJsonObject root;
    root[QStringLiteral("schemaVersion")] = kSchemaVersion;
    root[QStringLiteral("format")] = QStringLiteral("TubeCAD.Project.v2");
    root[QStringLiteral("units")] = QStringLiteral("mm");

    ProjectScanRef scan = meta.scanRef;
    if (!scan.filePath.isEmpty() && scan.relativePath.isEmpty() && !projectFilePath.isEmpty()) {
        const QDir projDir(QFileInfo(projectFilePath).absolutePath());
        scan.relativePath = projDir.relativeFilePath(QFileInfo(scan.filePath).absoluteFilePath());
    }
    root[QStringLiteral("scanRef")] = QJsonObject{
        {QStringLiteral("filePath"), scan.filePath},
        {QStringLiteral("relativePath"), scan.relativePath},
        {QStringLiteral("originalTriangles"), static_cast<qint64>(scan.originalTriangles)},
        {QStringLiteral("displayTriangles"), static_cast<qint64>(scan.displayTriangles)}
    };

    auto defPlVis = [&doc](int id) {
        const auto* rp = doc.referencePlane(id);
        return !rp || rp->isVisible;
    };
    root[QStringLiteral("document")] = QJsonObject{
        {QStringLiteral("name"), doc.name()},
        {QStringLiteral("nextObjectId"), doc.nextObjectIdValue()},
        {QStringLiteral("rollbackIndex"), doc.rollbackIndex()},
        {QStringLiteral("defaultPlaneVisibility"), QJsonObject{
            {QStringLiteral("xy"), defPlVis(-1)},
            {QStringLiteral("xz"), defPlVis(-2)},
            {QStringLiteral("yz"), defPlVis(-3)}
        }},
        {QStringLiteral("defaults"), QJsonObject{
            {QStringLiteral("outerDiameter"), doc.defaultOuterDiameter()},
            {QStringLiteral("wallThickness"), doc.defaultWallThickness()},
            {QStringLiteral("bendRadius"), doc.defaultBendRadius()}
        }}
    };

    QJsonArray refPlanes;
    for (const auto& rp : doc.referencePlanes()) {
        if (rp.isDefault) continue;
        refPlanes.append(QJsonObject{
            {QStringLiteral("id"), rp.id},
            {QStringLiteral("name"), rp.name},
            {QStringLiteral("visible"), rp.isVisible},
            {QStringLiteral("plane"), detail::planeToJson(rp.plane)}
        });
    }
    root[QStringLiteral("referencePlanes")] = refPlanes;

    QJsonArray sketches;
    for (const auto* sk : doc.sketches()) {
        if (sk) sketches.append(detail::serializeSketch(*sk));
    }
    root[QStringLiteral("sketches")] = sketches;

    QJsonArray features;
    for (const auto* feat : doc.features()) {
        if (feat) {
            features.append(detail::serializeFeature(*feat, meta.embedCachedBrepZ));
        }
    }
    root[QStringLiteral("features")] = features;

    QJsonArray bodies;
    for (const auto& b : doc.bodyRegistry().allBodies()) {
        bodies.append(QJsonObject{
            {QStringLiteral("bodyId"), b.bodyId},
            {QStringLiteral("name"), b.name},
            {QStringLiteral("status"), detail::bodyStatusToString(b.status)},
            {QStringLiteral("sourceFeatureId"), b.sourceFeatureId},
            {QStringLiteral("lastFeatureId"), b.lastFeatureId}
        });
    }
    root[QStringLiteral("bodyRegistry")] = bodies;

    QJsonArray topoRefs;
    for (const auto& tr : meta.topoRefs) {
        topoRefs.append(detail::topoRefToJson(tr));
    }
    root[QStringLiteral("topoRefs")] = topoRefs;

    if (!meta.scanState.empty()) root[QStringLiteral("scanState")] = detail::serializeScanState(meta.scanState);
    if (!meta.tubeFrameData.isEmpty()) root[QStringLiteral("tubeFrame")] = meta.tubeFrameData;
    if (!meta.legacyTubeData.isEmpty()) root[QStringLiteral("legacyTubeData")] = meta.legacyTubeData;
    if (!meta.rollCageData.isEmpty()) root[QStringLiteral("rollCageData")] = meta.rollCageData;
    return root;
}

bool ProjectSerializerV2::deserializeFromJson(
    const QJsonObject& root,
    PartDocument& doc,
    ProjectMetadataV2& metaOut,
    const QString& projectFilePath,
    QString* errorOut)
{
    if (errorOut) errorOut->clear();
    if (!validateRootObject(root, errorOut)) {
        return false;
    }

    PartDocument staged;
    ProjectMetadataV2 stagedMeta;

    const QJsonObject docObj = root.value(QStringLiteral("document")).toObject();
    staged.setName(docObj.value(QStringLiteral("name")).toString(QStringLiteral("Untitled")));
    int nextObjId = 1;
    int rollbackIdx = -1;
    if (!detail::readStrictInt(docObj, QStringLiteral("nextObjectId"), nextObjId, false, 1, errorOut) ||
        !detail::isValidPositiveId(nextObjId) ||
        !detail::readStrictInt(docObj, QStringLiteral("rollbackIndex"), rollbackIdx, false, -1, errorOut) ||
        rollbackIdx < -1) {
        setErr(errorOut, QStringLiteral("Invalid document.nextObjectId or rollbackIndex in project JSON."));
        return false;
    }

    if (docObj.contains(QStringLiteral("defaultPlaneVisibility"))) {
        if (!docObj.value(QStringLiteral("defaultPlaneVisibility")).isObject()) {
            setErr(errorOut, QStringLiteral("Field 'document.defaultPlaneVisibility' must be an object."));
            return false;
        }
        const QJsonObject dpv = docObj.value(QStringLiteral("defaultPlaneVisibility")).toObject();
        staged.setReferencePlaneVisible(-1, dpv.value(QStringLiteral("xy")).toBool(true));
        staged.setReferencePlaneVisible(-2, dpv.value(QStringLiteral("xz")).toBool(true));
        staged.setReferencePlaneVisible(-3, dpv.value(QStringLiteral("yz")).toBool(true));
    }

    if (docObj.contains(QStringLiteral("defaults")) && !docObj.value(QStringLiteral("defaults")).isObject()) {
        setErr(errorOut, QStringLiteral("Field 'document.defaults' must be a JSON object."));
        return false;
    }
    const QJsonObject defaults = docObj.value(QStringLiteral("defaults")).toObject();
    double defOd = 50.8, defWt = 3.0, defBr = 76.2;
    if (!detail::readFiniteDouble(defaults, QStringLiteral("outerDiameter"), defOd, false, 50.8, errorOut) ||
        !detail::readFiniteDouble(defaults, QStringLiteral("wallThickness"), defWt, false, 3.0, errorOut) ||
        !detail::readFiniteDouble(defaults, QStringLiteral("bendRadius"), defBr, false, 76.2, errorOut)) {
        return false;
    }
    staged.setDefaultOuterDiameter(defOd);
    staged.setDefaultWallThickness(defWt);
    staged.setDefaultBendRadius(defBr);

    for (const QJsonValue& val : root.value(QStringLiteral("referencePlanes")).toArray()) {
        const QJsonObject po = val.toObject();
        int rpid = -1;
        Geometry::Plane pl;
        if (!detail::readStrictInt(po, QStringLiteral("id"), rpid, true, -1, errorOut) ||
            !detail::isValidPositiveId(rpid) ||
            !detail::jsonToPlane(po.value(QStringLiteral("plane")).toObject(), pl)) {
            setErr(errorOut, QStringLiteral("Invalid referencePlane entry during load."));
            return false;
        }
        staged.addReferencePlaneWithId(
            rpid,
            po.value(QStringLiteral("name")).toString(QStringLiteral("Plane")),
            pl, po.value(QStringLiteral("visible")).toBool(true));
    }

    for (const QJsonValue& val : root.value(QStringLiteral("sketches")).toArray()) {
        if (!detail::deserializeSketch(val.toObject(), staged, errorOut)) {
            return false;
        }
    }

    if (!detail::deserializeFeatures(
            root.value(QStringLiteral("features")).toArray(), staged, errorOut, &stagedMeta.loadWarnings)) {
        return false;
    }
    staged.syncSketchDependencies();
    if (staged.hasCircularDependency()) {
        setErr(errorOut, QStringLiteral("Circular dependency detected in project feature/sketch graph."));
        return false;
    }
    if (rollbackIdx > staged.featureCount()) {
        setErr(errorOut, QStringLiteral("document.rollbackIndex (%1) exceeds feature count (%2).")
            .arg(rollbackIdx).arg(staged.featureCount()));
        return false;
    }

    const QJsonObject scanObj = root.value(QStringLiteral("scanRef")).toObject();
    stagedMeta.scanRef.filePath = scanObj.value(QStringLiteral("filePath")).toString();
    stagedMeta.scanRef.relativePath = scanObj.value(QStringLiteral("relativePath")).toString();
    stagedMeta.scanRef.originalTriangles = scanObj.value(QStringLiteral("originalTriangles")).toVariant().toLongLong();
    stagedMeta.scanRef.displayTriangles = scanObj.value(QStringLiteral("displayTriangles")).toVariant().toLongLong();
    if (!projectFilePath.isEmpty() && !stagedMeta.scanRef.relativePath.isEmpty() &&
        (stagedMeta.scanRef.filePath.isEmpty() || !QFileInfo::exists(stagedMeta.scanRef.filePath))) {
        const QDir projDir(QFileInfo(projectFilePath).absolutePath());
        const QString resolved = QDir::cleanPath(projDir.filePath(stagedMeta.scanRef.relativePath));
        if (QFileInfo::exists(resolved) || stagedMeta.scanRef.filePath.isEmpty()) {
            stagedMeta.scanRef.filePath = resolved;
        }
    }

    if (root.contains(QStringLiteral("scanState")) &&
        !detail::deserializeScanState(root.value(QStringLiteral("scanState")).toObject(), stagedMeta.scanState, errorOut)) {
        return false;
    }

    for (const QJsonValue& tv : root.value(QStringLiteral("topoRefs")).toArray()) {
        if (!tv.isObject()) {
            setErr(errorOut, QStringLiteral("Invalid topoRef entry in project JSON."));
            return false;
        }
        TopoRef tr;
        if (!detail::jsonToTopoRef(tv.toObject(), tr, errorOut)) {
            return false;
        }
        stagedMeta.topoRefs.push_back(tr);
    }
    stagedMeta.tubeFrameData = root.value(QStringLiteral("tubeFrame")).toObject();
    stagedMeta.legacyTubeData = root.value(QStringLiteral("legacyTubeData")).toObject();
    stagedMeta.rollCageData = root.value(QStringLiteral("rollCageData")).toObject();

    staged.setNextObjectId(nextObjId);
    if (rollbackIdx >= 0 && rollbackIdx < staged.featureCount()) {
        staged.setRollbackIndex(rollbackIdx);
    }
    staged.rebuild();

    // Commit atomically ONLY after complete validation and rebuild succeed.
    doc.takeStateFrom(staged);
    metaOut = std::move(stagedMeta);
    return true;
}

bool ProjectSerializerV2::saveToFile(
    const PartDocument& doc,
    const ProjectMetadataV2& meta,
    const QString& path,
    QString* errorOut)
{
    if (path.trimmed().isEmpty()) {
        setErr(errorOut, QStringLiteral("Project output path is empty."));
        return false;
    }
    const QJsonObject root = serializeToJson(doc, meta, path);
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setErr(errorOut, QStringLiteral("Cannot open project file for writing: %1 (%2)").arg(path, file.errorString()));
        return false;
    }
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        setErr(errorOut, QStringLiteral("Failed to write full project payload to: %1").arg(path));
        return false;
    }
    if (!file.commit()) {
        setErr(errorOut, QStringLiteral("Atomic commit failed for project file: %1 (%2)").arg(path, file.errorString()));
        return false;
    }
    return true;
}

bool ProjectSerializerV2::loadFromFile(
    PartDocument& doc,
    ProjectMetadataV2& metaOut,
    const QString& path,
    QString* errorOut)
{
    if (path.trimmed().isEmpty() || !QFileInfo::exists(path)) {
        setErr(errorOut, QStringLiteral("Project file does not exist: %1").arg(path));
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setErr(errorOut, QStringLiteral("Cannot open project file for reading: %1 (%2)").arg(path, file.errorString()));
        return false;
    }
    const QByteArray bytes = file.readAll();
    file.close();

    QJsonParseError parseError;
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !jsonDoc.isObject()) {
        setErr(errorOut, QStringLiteral("Corrupt project JSON at offset %1: %2")
            .arg(parseError.offset).arg(parseError.errorString()));
        return false;
    }
    if (!deserializeFromJson(jsonDoc.object(), doc, metaOut, path, errorOut)) {
        return false;
    }
    doc.setFilePath(path);
    doc.setModified(false);
    return true;
}

} // namespace TubeCAD::Model
