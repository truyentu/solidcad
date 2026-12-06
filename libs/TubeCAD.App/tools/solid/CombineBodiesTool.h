// libs/TubeCAD.App/tools/solid/CombineBodiesTool.h
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/Model/Features/BooleanFeature.h>

#include <QPointer>
#include <QString>
#include <QStringList>

#include <vector>

namespace TubeCAD::App {

struct ExternalCombineTool {
    int tubeMemberId = -1;
    QString label;
    TopoDS_Shape shape;
};

class CombineBodiesTool final : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit CombineBodiesTool(Model::PartDocument* document);

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;
    bool replacesTargetBodyInPreview(int* outTargetFeatureId = nullptr) const override;
    TopoDS_Shape buildHighlightedFacesShape() const override;

    void setMainFeatureId(int featureId);
    int mainFeatureId() const noexcept { return m_mainFeatureId; }

    bool toggleToolFeatureId(int featureId);
    bool toggleExternalTubeTool(int tubeMemberId, const TopoDS_Shape& shape, const QString& label);
    bool removeChipAt(int slotIndex, int chipIndex);
    void clearTools();

    QStringList mainChipLabels() const;
    QStringList toolChipLabels() const;
    int totalToolCount() const noexcept
    {
        return static_cast<int>(m_toolFeatureIds.size() + m_externalTools.size());
    }
    int activeSlot() const noexcept { return m_activeSlot; }
    void setActiveSlot(int slot) { m_activeSlot = (slot == 0) ? 0 : 1; }
    Model::BooleanType operation() const noexcept { return m_operation; }
    bool keepToolBodies() const noexcept { return m_keepToolBodies; }

private:
    bool configureFeature(Model::BooleanFeature& feat) const;
    void autoSeedDefaultBodies();

    QPointer<Model::PartDocument> m_document;
    ToolContext m_ctx;
    Model::BooleanType m_operation = Model::BooleanType::Cut;
    int m_mainFeatureId = -1;
    std::vector<int> m_toolFeatureIds;
    std::vector<ExternalCombineTool> m_externalTools;
    bool m_keepToolBodies = false;
    int m_activeSlot = 0; // 0 = Main Body, 1 = Tool Bodies
    QString m_customName;
};

} // namespace TubeCAD::App
