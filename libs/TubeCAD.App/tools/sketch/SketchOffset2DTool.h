// libs/TubeCAD.App/tools/sketch/SketchOffset2DTool.h
// Layer 3 SOLIDWORKS x Onshape 2D Offset Entities tool (Direct Chain Pick, Bi-directional, Cap Ends, Progressive Disclosure).
#pragma once

#include "SketchFabTools.h"

#include <TubeCAD/Model/Sketch/SketchChainOffsetOps.h>

#include <QString>

namespace TubeCAD::App {

class SketchOffsetTool : public SketchFabToolBase {
public:
    explicit SketchOffsetTool(std::shared_ptr<SketchToolState> state);
    ~SketchOffsetTool() override = default;

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    QString liveMetricKey() const override { return QStringLiteral("offset_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;

    // Interactive direct-canvas helpers (used by SketchOffsetCanvasDriver & tests)
    void setSeedEntity(int entityId);
    void clearSeedEntity();
    int seedEntityId() const;
    void setDistanceMm(double distMm);
    double distanceMm() const { return m_distanceMm; }
    void setReverseDirection(bool rev);
    void flipDirection();
    bool isReversed() const { return m_reverseDirection; }
    bool isSelectChain() const { return m_selectChain; }
    bool isBidirectional() const { return m_bidirectional; }
    Model::OffsetCapEnds capEnds() const { return m_capEnds; }
    bool isMakeBaseConstruction() const { return m_makeBaseConstruction; }

    bool isCurrentSelectionClosedLoop() const;
    Model::OffsetChainOptions currentOptions() const;
    Model::OffsetPreviewResult currentPreview() const;
    QString selectionChipLabel() const;

private:
    int resolveSeedEntityId() const;
    static bool isOffsettableCurve(const Model::Sketch& sk, int entityId);

    int m_seedEntityId = -1;
    double m_distanceMm = 5.0;
    bool m_selectChain = true;
    bool m_reverseDirection = false;
    bool m_bidirectional = false;
    Model::OffsetCapEnds m_capEnds = Model::OffsetCapEnds::None;
    bool m_makeBaseConstruction = false;

    bool m_offsetValid = true;
    bool m_reverseFromSignedOffset = false;
    bool m_legacyProfileValid = true;
};

} // namespace TubeCAD::App
