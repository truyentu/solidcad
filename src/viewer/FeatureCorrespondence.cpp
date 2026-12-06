#include "VTKViewerWidget.h"

#ifdef TUBECAD_NEW_MODEL
#include <core/export/TubeMaterialMapper.h>
#include <vtkCellArray.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkActor.h>

namespace {

vtkSmartPointer<vtkActor> makeFeaturePolyline(
    const std::vector<gp_Pnt>& points,
    const gp_Vec& offset,
    double r, double g, double b)
{
    if (points.size() < 2) return nullptr;
    auto vtkPointsData = vtkSmartPointer<vtkPoints>::New();
    for (const auto& point : points) {
        gp_Pnt displayed = point;
        displayed.Translate(offset);
        vtkPointsData->InsertNextPoint(displayed.X(), displayed.Y(), displayed.Z());
    }
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    lines->InsertNextCell(static_cast<vtkIdType>(points.size()));
    for (vtkIdType index = 0; index < static_cast<vtkIdType>(points.size()); ++index) {
        lines->InsertCellPoint(index);
    }
    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(vtkPointsData);
    polyData->SetLines(lines);
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(r, g, b);
    actor->GetProperty()->SetLineWidth(4.0);
    actor->GetProperty()->LightingOff();
    actor->PickableOff();
    return actor;
}

} // namespace

void VTKViewerWidget::setFeatureCorrespondence(
    const std::vector<TubeCAD::Import::MappedBoundaryFeature>& features,
    const gp_Trsf& straightTransform)
{
    for (const auto& entry : m_featureOverlayEntries) {
        for (const auto& actor : entry.actors) {
            m_renderer->RemoveActor(actor);
        }
    }
    m_featureOverlayEntries.clear();

    TubeCAD::Export::DevelopedCenterline emptyCenterline;
    TubeCAD::Export::TubeMaterialMapper mapper(emptyCenterline);
    gp_Vec straightOffset;
    if (straightTransform.Form() == gp_Translation) {
        straightOffset = straightTransform.TranslationPart();
    }

    for (const auto& feature : features) {
        FeatureOverlayEntry entry;
        entry.id = feature.id;
        if (auto sourceActor = makeFeaturePolyline(
                feature.sourcePoints, gp_Vec(0, 0, 0), 0.95, 0.25, 0.1)) {
            sourceActor->SetVisibility(0);
            entry.actors.push_back(sourceActor);
            m_renderer->AddActor(sourceActor);
        }
        std::vector<gp_Pnt> straightPoints;
        straightPoints.reserve(feature.materialPoints.size());
        for (const auto& material : feature.materialPoints) {
            straightPoints.push_back(gp_Pnt(
                material.sMm,
                material.radiusMm * std::cos(material.thetaRad),
                material.radiusMm * std::sin(material.thetaRad)));
        }
        if (auto straightActor = makeFeaturePolyline(
                straightPoints, straightOffset, 0.95, 0.25, 0.1)) {
            straightActor->SetVisibility(0);
            entry.actors.push_back(straightActor);
            m_renderer->AddActor(straightActor);
        }
        m_featureOverlayEntries.push_back(std::move(entry));
    }
    m_renderWindow->Render();
}

void VTKViewerWidget::highlightFeature(const QString& featureId)
{
    for (auto& entry : m_featureOverlayEntries) {
        const bool visible = entry.id == featureId;
        for (const auto& actor : entry.actors) {
            actor->SetVisibility(visible ? 1 : 0);
        }
    }
    m_renderWindow->Render();
}
#endif

// This translation unit is included by the main viewer target in the build.
void tubecad_feature_correspondence_anchor() {}

EOF

# Do not use this file directly until the build list is updated.
