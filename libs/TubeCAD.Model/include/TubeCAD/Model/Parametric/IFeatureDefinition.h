// libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/IFeatureDefinition.h
// Layer 2 "Write Once, Dual-Native" canonical feature contract & FeatureRegistry (ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>

#include <QJsonObject>
#include <QString>

#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::Scan {
class ImmutableRawMesh;
class ScanBvh;
} // namespace TubeCAD::Scan

namespace TubeCAD::Model {

class PartDocument;

class IWorkspaceDomainExecutor {
public:
    virtual ~IWorkspaceDomainExecutor() = default;
    virtual QJsonObject captureDomainState() const = 0;
    virtual bool restoreDomainState(const QJsonObject& snap, QString* errorOut = nullptr) = 0;
    virtual bool executeDomainOp(const QString& domainTypeId,
                                 const QString& name,
                                 ParamBag& inoutParams,
                                 std::vector<int>& outCreatedPartFeatureIds,
                                 QString* errorOut = nullptr) = 0;
    virtual QString computeExtraDomainHash() const { return {}; }
};

struct CadWorkspaceContext {
    PartDocument* partDocument = nullptr;
    const Scan::ImmutableRawMesh* rawScanMesh = nullptr;
    const Scan::ScanBvh* scanBvh = nullptr;
    std::optional<StlExtrudeTarget> stlExtrudeTarget;
    IWorkspaceDomainExecutor* domainExecutor = nullptr;
};

class IFeatureDefinition {
public:
    virtual ~IFeatureDefinition() = default;

    virtual QString typeId() const = 0;         // Canonical ID, e.g. "solid.extrude"
    virtual QString modelTypeName() const = 0;  // Matches IFeature::typeName(), e.g. "ExtrudeFeature"
    virtual QString displayName() const = 0;    // Human label, e.g. "Extrude"
    virtual QString iconName() const = 0;       // Ribbon/Card icon token, e.g. "extrude"
    virtual int schemaVersion() const { return 1; }
    virtual bool isCutFeature() const { return false; }

    virtual const std::vector<ParamSpec>& paramSpecs() const = 0;

    virtual std::unique_ptr<IFeature> createInstance(int objectId) const = 0;
    virtual ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const = 0;
    virtual bool applyParams(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const = 0;
    virtual ParamBag extractParams(const IFeature& feat) const = 0;
};

class FeatureRegistry {
public:
    static FeatureRegistry& instance();

    bool registerDefinition(std::unique_ptr<IFeatureDefinition> def);
    bool registerDatumDefinition(std::unique_ptr<IFeatureDefinition> def);
    bool registerSheetMetalDefinition(std::unique_ptr<IFeatureDefinition> def);
    bool registerSurfaceDefinition(std::unique_ptr<IFeatureDefinition> def);

    const IFeatureDefinition* findByTypeId(const QString& typeId) const;
    const IFeatureDefinition* findByModelTypeName(const QString& modelTypeName) const;
    const IFeatureDefinition* findByFeature(const IFeature& feat) const;

    std::vector<const IFeatureDefinition*> allDefinitions() const;
    std::vector<const IFeatureDefinition*> datumDefinitions() const;
    std::vector<const IFeatureDefinition*> sheetMetalDefinitions() const;
    std::vector<const IFeatureDefinition*> surfaceDefinitions() const;
    std::size_t count() const noexcept { return m_definitions.size(); }

    // Generates canonical JSON Schema for MCP / Sidecar / CLI (--mode=export-ai-schema)
    QJsonObject exportAiJsonSchema() const;

private:
    FeatureRegistry();
    void registerBuiltinSolidFeatures();

    std::vector<std::unique_ptr<IFeatureDefinition>> m_definitions;
    std::vector<std::unique_ptr<IFeatureDefinition>> m_datumDefinitions;
    std::vector<std::unique_ptr<IFeatureDefinition>> m_sheetMetalDefinitions;
    std::vector<std::unique_ptr<IFeatureDefinition>> m_surfaceDefinitions;
};

} // namespace TubeCAD::Model
