// libs/TubeCAD.Model/src/Parametric/FeatureRegistry.cpp
// Singleton canonical FeatureRegistry & automatic AI JSON Schema exporter (Layer 2, 0% VTK/QtGui).
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include "FeatureDefsInternal.h"

#include <QJsonArray>
#include <QJsonObject>

namespace TubeCAD::Model {

namespace {
QJsonArray maskToEntityLabels(std::uint32_t mask)
{
    QJsonArray out;
    if (mask & TopoPickMask::Sketch)     out.append(QStringLiteral("Sketch"));
    if (mask & TopoPickMask::SolidBody)  out.append(QStringLiteral("SolidBody"));
    if (mask & TopoPickMask::PlanarFace) out.append(QStringLiteral("PlanarFace"));
    if (mask & TopoPickMask::AnyFace)    out.append(QStringLiteral("AnyFace"));
    if (mask & TopoPickMask::SolidEdge)  out.append(QStringLiteral("SolidEdge"));
    if (mask & TopoPickMask::DatumPlane) out.append(QStringLiteral("DatumPlane"));
    if (mask & TopoPickMask::TubeMember) out.append(QStringLiteral("TubeMember"));
    return out;
}
} // namespace

FeatureRegistry& FeatureRegistry::instance()
{
    static FeatureRegistry s_registry;
    return s_registry;
}

FeatureRegistry::FeatureRegistry()
{
    registerBuiltinSolidFeatures();
}

void FeatureRegistry::registerBuiltinSolidFeatures()
{
    detail::registerSketchBasedSolidFeatureDefs(*this);
    detail::registerSweepLoftRibSolidFeatureDefs(*this);
    detail::registerEdgeHoleAndBooleanFeatureDefs(*this);
    detail::registerModifyAndBodyFeatureDefs(*this);
    detail::registerParametricDatumFeatureDefs(*this);
    detail::registerSurfaceFeatureDefs(*this);
}

bool FeatureRegistry::registerDefinition(std::unique_ptr<IFeatureDefinition> def)
{
    if (!def || def->typeId().isEmpty() || findByTypeId(def->typeId()) != nullptr) {
        return false;
    }
    m_definitions.push_back(std::move(def));
    return true;
}

bool FeatureRegistry::registerDatumDefinition(std::unique_ptr<IFeatureDefinition> def)
{
    if (!def || def->typeId().isEmpty() || findByTypeId(def->typeId()) != nullptr) {
        return false;
    }
    m_datumDefinitions.push_back(std::move(def));
    return true;
}

bool FeatureRegistry::registerSheetMetalDefinition(std::unique_ptr<IFeatureDefinition> def)
{
    if (!def || def->typeId().isEmpty() || findByTypeId(def->typeId()) != nullptr) {
        return false;
    }
    m_sheetMetalDefinitions.push_back(std::move(def));
    return true;
}

bool FeatureRegistry::registerSurfaceDefinition(std::unique_ptr<IFeatureDefinition> def)
{
    if (!def || def->typeId().isEmpty() || findByTypeId(def->typeId()) != nullptr) {
        return false;
    }
    m_surfaceDefinitions.push_back(std::move(def));
    return true;
}

const IFeatureDefinition* FeatureRegistry::findByTypeId(const QString& typeId) const
{
    for (const auto& def : m_definitions) {
        if (def && def->typeId() == typeId) return def.get();
    }
    for (const auto& def : m_datumDefinitions) {
        if (def && def->typeId() == typeId) return def.get();
    }
    for (const auto& def : m_sheetMetalDefinitions) {
        if (def && def->typeId() == typeId) return def.get();
    }
    for (const auto& def : m_surfaceDefinitions) {
        if (def && def->typeId() == typeId) return def.get();
    }
    return nullptr;
}

const IFeatureDefinition* FeatureRegistry::findByModelTypeName(const QString& modelTypeName) const
{
    for (const auto& def : m_definitions) {
        if (def && def->modelTypeName() == modelTypeName) return def.get();
    }
    for (const auto& def : m_datumDefinitions) {
        if (def && def->modelTypeName() == modelTypeName) return def.get();
    }
    for (const auto& def : m_sheetMetalDefinitions) {
        if (def && def->modelTypeName() == modelTypeName) return def.get();
    }
    for (const auto& def : m_surfaceDefinitions) {
        if (def && def->modelTypeName() == modelTypeName) return def.get();
    }
    return nullptr;
}

const IFeatureDefinition* FeatureRegistry::findByFeature(const IFeature& feat) const
{
    return findByModelTypeName(feat.typeName());
}

std::vector<const IFeatureDefinition*> FeatureRegistry::allDefinitions() const
{
    std::vector<const IFeatureDefinition*> out;
    out.reserve(m_definitions.size());
    for (const auto& def : m_definitions) {
        if (def) out.push_back(def.get());
    }
    return out;
}

std::vector<const IFeatureDefinition*> FeatureRegistry::datumDefinitions() const
{
    std::vector<const IFeatureDefinition*> out;
    out.reserve(m_datumDefinitions.size());
    for (const auto& def : m_datumDefinitions) {
        if (def) out.push_back(def.get());
    }
    return out;
}

std::vector<const IFeatureDefinition*> FeatureRegistry::sheetMetalDefinitions() const
{
    std::vector<const IFeatureDefinition*> out;
    out.reserve(m_sheetMetalDefinitions.size());
    for (const auto& def : m_sheetMetalDefinitions) {
        if (def) out.push_back(def.get());
    }
    return out;
}

std::vector<const IFeatureDefinition*> FeatureRegistry::surfaceDefinitions() const
{
    std::vector<const IFeatureDefinition*> out;
    out.reserve(m_surfaceDefinitions.size());
    for (const auto& def : m_surfaceDefinitions) {
        if (def) out.push_back(def.get());
    }
    return out;
}

QJsonObject FeatureRegistry::exportAiJsonSchema() const
{
    QJsonObject root;
    root[QStringLiteral("$schema")] = QStringLiteral("https://json-schema.org/draft/2020-12/schema");
    root[QStringLiteral("schemaVersion")] = QStringLiteral("tubecad.ai_schema.v1");
    root[QStringLiteral("title")] = QStringLiteral("TubeCAD Dual-Native Canonical Feature & Transaction Schema");
    root[QStringLiteral("units")] = QJsonObject{
        {QStringLiteral("length"), QStringLiteral("mm")},
        {QStringLiteral("angle"), QStringLiteral("deg")},
        {QStringLiteral("floatingPoint"), QStringLiteral("IEEE-754 double (unquantized)")}
    };

    QJsonArray featuresArr;
    for (const auto& def : m_definitions) {
        if (!def) continue;
        QJsonArray paramsArr;
        for (const auto& ps : def->paramSpecs()) {
            QJsonObject po;
            po[QStringLiteral("key")] = ps.key;
            po[QStringLiteral("displayLabel")] = ps.displayLabel;
            po[QStringLiteral("kind")] = paramKindToString(ps.kind);
            po[QStringLiteral("default")] = ps.defaultValue.toJson();
            po[QStringLiteral("editableInCard")] = ps.editableInCard;
            if (ps.kind == ParamKind::LengthMm || ps.kind == ParamKind::AngleDeg || ps.kind == ParamKind::Integer) {
                po[QStringLiteral("min")] = ps.minVal;
                po[QStringLiteral("max")] = ps.maxVal;
                po[QStringLiteral("step")] = ps.stepVal;
                if (ps.kind == ParamKind::LengthMm) po[QStringLiteral("unit")] = QStringLiteral("mm");
                else if (ps.kind == ParamKind::AngleDeg) po[QStringLiteral("unit")] = QStringLiteral("deg");
            }
            if (!ps.enumOptions.isEmpty()) {
                QJsonArray opts;
                for (const QString& s : ps.enumOptions) opts.append(s);
                po[QStringLiteral("enumOptions")] = opts;
            }
            if (ps.topoMask != TopoPickMask::None) {
                po[QStringLiteral("allowedTargets")] = maskToEntityLabels(ps.topoMask);
                po[QStringLiteral("minPickCount")] = ps.minPickCount;
                po[QStringLiteral("maxPickCount")] = ps.maxPickCount;
            }
            paramsArr.append(po);
        }

        featuresArr.append(QJsonObject{
            {QStringLiteral("typeId"), def->typeId()},
            {QStringLiteral("modelTypeName"), def->modelTypeName()},
            {QStringLiteral("displayName"), def->displayName()},
            {QStringLiteral("iconName"), def->iconName()},
            {QStringLiteral("schemaVersion"), def->schemaVersion()},
            {QStringLiteral("isCutFeature"), def->isCutFeature()},
            {QStringLiteral("parameters"), paramsArr}
        });
    }
    root[QStringLiteral("featureCount")] = featuresArr.size();
    root[QStringLiteral("features")] = featuresArr;

    root[QStringLiteral("transactionOps")] = QJsonArray{
        QStringLiteral("CreateFeatureOp"),
        QStringLiteral("UpdateFeatureParamsOp"),
        QStringLiteral("DeleteFeatureOp"),
        QStringLiteral("SetSuppressedOp"),
        QStringLiteral("SetRollbackIndexOp"),
        QStringLiteral("PatchSketchOp"),
        QStringLiteral("CreateDatumPlaneOp"),
        QStringLiteral("CreateSketchOp"),
        QStringLiteral("WorkspaceDomainOp")
    };
    return root;
}

} // namespace TubeCAD::Model
