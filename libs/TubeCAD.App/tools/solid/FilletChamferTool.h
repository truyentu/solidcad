// libs/TubeCAD.App/tools/solid/FilletChamferTool.h
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>

#include <QPointer>
#include <QString>
#include <QStringList>

#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <memory>
#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::App {

class FilletChamferTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit FilletChamferTool(Model::PartDocument* document, bool defaultChamfer = false);
    ~FilletChamferTool() override = default;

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
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;

    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;
    bool replacesTargetBodyInPreview(int* outTargetFeatureId = nullptr) const override;
    TopoDS_Shape buildHighlightedFacesShape() const override;

    void pickEdgeByRay(const Eigen::Vector3d& rayOrigin, const Eigen::Vector3d& rayDir, double pickRadiusMm = 6.0);
    int pickFaceLoop(int featureId, int bodyId, const TopoDS_Face& face);
    bool pickFullRoundFace(int featureId, int bodyId, const TopoDS_Face& face, const QString& label);
    bool removeChipAt(int slotIndex, int chipIndex);
    QStringList chipLabels() const;

    void setSelectionIntentMode(int mode); // 0=Single, 1=Tangent, 2=Face Loop
    int selectionIntentMode() const noexcept { return m_selectionIntentMode; }

    void setInitialEdgeRefs(const std::vector<Model::TopoRef>& refs, int targetFeatureId);
    const std::vector<Model::TopoRef>& selectedEdgeRefs() const { return m_edgeRefs; }
    const std::vector<Model::TopoRef>& fullRoundFaceRefs() const { return m_fullRoundFaceRefs; }
    double sizeMm() const { return m_size; }
    double effectiveSize2Mm() const { return (m_chamferType == 1) ? m_size2 : m_size; }
    double chamferAngleDeg() const noexcept { return m_chamferAngleDeg; }
    bool isChamferMode() const { return m_isChamfer; }
    bool isFullRoundMode() const noexcept { return !m_isChamfer && m_filletMode == 1; }
    bool isAllEdges() const noexcept { return m_allEdges; }
    int chamferType() const noexcept { return m_chamferType; } // 0=Sym, 1=D1xD2, 2=Dist x Angle
    bool isFlipSides() const noexcept { return m_flipSides; }
    int targetFeatureId() const { return m_selectedTargetFeatureId; }

private:
    QPointer<Model::PartDocument> m_document;
    bool m_defaultChamfer = false;
    bool m_isChamfer = false;
    int m_filletMode = 0;  // 0 = Constant Radius, 1 = Full Round (3 Faces)
    int m_chamferType = 0; // 0 = Symmetric (D x 45 deg), 1 = D1 x D2, 2 = Distance x Angle
    bool m_flipSides = false;
    double m_size = 2.0;
    double m_size2 = 2.0;
    double m_chamferAngleDeg = 45.0;
    bool m_sizeValid = true;
    bool m_size2Valid = true;
    bool m_angleValid = true;
    bool m_tangentPropagation = true;
    int m_selectionIntentMode = 1; // 0=Single, 1=Tangent, 2=Face Loop
    bool m_allEdges = false;
    mutable bool m_lastPreviewFailed = false;
    mutable TopoDS_Shape m_lastGeneratedFaces;
    int m_selectedTargetFeatureId = -1;
    std::vector<Model::TopoRef> m_edgeRefs;
    std::vector<Model::TopoRef> m_fullRoundFaceRefs;
    QStringList m_fullRoundFaceLabels;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
