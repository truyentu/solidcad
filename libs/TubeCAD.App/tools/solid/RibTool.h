// libs/TubeCAD.App/tools/solid/RibTool.h
// Layer-4 headless interactive 3D Rib / Stiffener Web tool (INS-SW-07 F03 — ZERO VTK/QtWidgets).
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Model/Features/RibFeature.h>

#include <QPointer>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <memory>

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

namespace TubeCAD::App {

class RibTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit RibTool(Model::PartDocument* document);
    ~RibTool() override = default;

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
    bool isMaterialFlipped() const { return m_flipMaterialSide; }
    Model::Sketch* targetRibSketch() const { return findRibSketch(); }

private:
    Model::Sketch* findRibSketch() const;

    QPointer<Model::PartDocument> m_document;
    int m_selectedSketchId = -1;
    int m_targetFeatureId = -1;
    Model::RibExtrudeDir m_extrudeDir = Model::RibExtrudeDir::ParallelToSketch;
    Model::RibThicknessSide m_thicknessSide = Model::RibThicknessSide::BothSides;
    double m_thicknessMm = 6.0;
    double m_draftAngleDeg = 0.0;
    bool m_thicknessValid = true;
    bool m_draftValid = true;
    bool m_flipMaterialSide = false;
    std::vector<int> m_sketchChoiceIds;
    std::vector<int> m_bodyChoiceIds;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
