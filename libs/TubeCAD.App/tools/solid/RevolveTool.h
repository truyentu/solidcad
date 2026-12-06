/**
 * @file RevolveTool.h
 * @brief Interactive Boss / Cut Revolve tool supporting Auto Centerline, Sketch Y/X, SketchLine & 3D Picked Axis
 */
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>

#include <Eigen/Core>
#include <QPointer>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <memory>
#include <vector>

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

namespace TubeCAD::App {

class RevolveTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit RevolveTool(Model::PartDocument* document);
    ~RevolveTool() override = default;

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

    int targetSketchId() const { return m_selectedSketchId; }
    int axisMode() const { return m_axisMode; }
    bool isReversed() const { return m_reverseDir; }
    double angleDeg() const { return m_angleDeg; }
    void setCustomAxis3D(const Eigen::Vector3d& origin, const Eigen::Vector3d& dir, const QString& label);
    bool pickSketchLineAxis(const Model::Sketch& sketch, int sketchLineId);
    bool customAxis3D(Eigen::Vector3d& outOrigin, Eigen::Vector3d& outDir) const;
    int pickedSketchLineId() const noexcept { return m_pickedSketchLineId; }
    void toggleSelectedContourIndex(int profileIdx);
    const std::vector<int>& selectedContourIndices() const { return m_selectedContourIndices; }
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;

private:
    QPointer<Model::PartDocument> m_document;
    bool m_isCut = false;
    int m_axisMode = 0; // 0=Auto CLine, 1=Sketch Y, 2=Sketch X, 3=Picked Axis
    bool m_midPlane = false;
    bool m_reverseDir = false;
    double m_angleDeg = 360.0;
    double m_angle2Deg = 0.0;
    bool m_angleValid = true;
    bool m_angle2Valid = true;
    bool m_mergeResult = false;
    bool m_thinEnabled = false;
    int m_thinMode = 1;
    double m_thinThicknessMm = 2.0;
    double m_thinThickness2Mm = 2.0;
    bool m_thin1Valid = true;
    bool m_thin2Valid = true;
    int m_selectedSketchId = -1;
    int m_pickedSketchLineId = -1;
    Eigen::Vector3d m_customAxisOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_customAxisDir = Eigen::Vector3d::UnitY();
    bool m_hasCustomAxis = false;
    QString m_customAxisLabel;
    std::vector<int> m_selectedContourIndices;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
