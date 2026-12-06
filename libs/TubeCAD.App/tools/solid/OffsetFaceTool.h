// libs/TubeCAD.App/tools/solid/OffsetFaceTool.h
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <Eigen/Core>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <TopoDS_Shape.hxx>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::App {

/**
 * @brief Interactive Push-Pull direct face offset tool (part.offset_face).
 * Supports planar faces, analytical cylindrical radial offset (holes & bosses),
 * multi-face Selection Chips, and real face-normal flip arrows.
 */
class OffsetFaceTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit OffsetFaceTool(Model::PartDocument* document);
    ~OffsetFaceTool() override = default;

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

    bool pickFaceByNormal(int featureId, const Eigen::Vector3d& outwardNormal);
    bool pickFaceAtPoint(int featureId, const Eigen::Vector3d& worldPt, const Eigen::Vector3d& outwardNormal);
    bool removeChipAt(int slotIndex, int chipIndex);
    QStringList chipLabels() const;
    bool primaryFaceAnchorAndNormal(Eigen::Vector3d& outAnchor, Eigen::Vector3d& outOutwardNormal) const;

    int selectedFaceIndex() const { return m_faceIndex; }
    const Model::TopoRef& selectedFaceRef() const noexcept { return m_faceRef; }
    const std::vector<int>& selectedFaceIndices() const noexcept { return m_selectedFaceIndices; }
    const std::vector<Model::TopoRef>& selectedFaceRefs() const noexcept { return m_selectedFaceRefs; }
    int targetBodyId() const { return m_targetFeatureId; }
    double offsetMm() const { return m_offsetMm; }
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;
    bool replacesTargetBodyInPreview(int* outTargetFeatureId = nullptr) const override;

private:
    void populateDefaultFace();
    void syncFaceRefsFromIndices();

    QPointer<Model::PartDocument> m_document;
    int m_targetFeatureId = -1;
    int m_faceIndex = 0;
    Model::TopoRef m_faceRef;
    std::vector<int> m_selectedFaceIndices;
    std::vector<Model::TopoRef> m_selectedFaceRefs;
    bool m_faceIndexSetByUser = false;
    bool m_faceIndexValid = true;
    double m_offsetMm = 5.0;
    bool m_offsetValid = true;
    QString m_customName;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
