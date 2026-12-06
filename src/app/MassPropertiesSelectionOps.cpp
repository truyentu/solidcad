// src/app/MassPropertiesSelectionOps.cpp
#include "MassPropertiesSelectionOps.h"

#include "SolidRaycastHelper.h"
#include "TubeFrameController.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <tube/TubeToolSession.h>

#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkSphereSource.h>

#include <algorithm>
#include <limits>

namespace TubeCAD::AppShell {

void MassPropertiesSelectionOps::clear()
{
    m_selectedFeatureIds.clear();
    m_selectedTubeIds.clear();
}

bool MassPropertiesSelectionOps::toggleByRay(
    TubeCAD::Model::PartDocument* doc,
    TubeFrameController* tubeCtrl,
    const Eigen::Vector3d& rayO,
    const Eigen::Vector3d& unitD,
    QString& outStatusMsg)
{
    double bestT = std::numeric_limits<double>::infinity();
    int bestFeatId = -1;
    int bestTubeId = -1;
    QString bestName;

    if (doc) {
        for (const auto& body : doc->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            double hitT = 0.0;
            Eigen::Vector3d hp, hn;
            if (raycastSolidBody(body.shape, rayO, unitD, hitT, hp, hn) && hitT < bestT) {
                bestT = hitT;
                bestFeatId = body.sourceFeatureId;
                bestTubeId = -1;
                bestName = body.name;
            }
        }
    }
    if (tubeCtrl && tubeCtrl->session()) {
        const auto hidden = tubeCtrl->hiddenMemberIds();
        for (const auto& m : tubeCtrl->session()->assembly.members()) {
            if (std::find(hidden.begin(), hidden.end(), m.id) != hidden.end()) continue;
            if (m.activeShape().IsNull()) continue;
            double hitT = 0.0;
            Eigen::Vector3d hp, hn;
            if (raycastSolidBody(m.activeShape(), rayO, unitD, hitT, hp, hn) && hitT < bestT) {
                bestT = hitT;
                bestFeatId = -1;
                bestTubeId = m.id;
                bestName = m.name();
            }
        }
    }

    if (bestFeatId > 0) {
        auto it = std::find(m_selectedFeatureIds.begin(), m_selectedFeatureIds.end(), bestFeatId);
        if (it != m_selectedFeatureIds.end()) m_selectedFeatureIds.erase(it);
        else m_selectedFeatureIds.push_back(bestFeatId);
        outStatusMsg = QStringLiteral("Mass Properties: toggled body '%1' (%2 selected)")
            .arg(bestName).arg(totalSelectedCount());
        return true;
    }
    if (bestTubeId > 0) {
        auto it = std::find(m_selectedTubeIds.begin(), m_selectedTubeIds.end(), bestTubeId);
        if (it != m_selectedTubeIds.end()) m_selectedTubeIds.erase(it);
        else m_selectedTubeIds.push_back(bestTubeId);
        outStatusMsg = QStringLiteral("Mass Properties: toggled tube '%1' (%2 selected)")
            .arg(bestName).arg(totalSelectedCount());
        return true;
    }
    return false;
}

bool MassPropertiesSelectionOps::removeChipAt(int chipIndex)
{
    if (chipIndex < 0) return false;
    const int nFeat = static_cast<int>(m_selectedFeatureIds.size());
    if (chipIndex < nFeat) {
        m_selectedFeatureIds.erase(m_selectedFeatureIds.begin() + chipIndex);
        return true;
    }
    const int tIdx = chipIndex - nFeat;
    if (tIdx >= 0 && tIdx < static_cast<int>(m_selectedTubeIds.size())) {
        m_selectedTubeIds.erase(m_selectedTubeIds.begin() + tIdx);
        return true;
    }
    return false;
}

QStringList MassPropertiesSelectionOps::chipLabels(
    TubeCAD::Model::PartDocument* doc,
    TubeFrameController* tubeCtrl) const
{
    QStringList out;
    if (doc) {
        for (int fid : m_selectedFeatureIds) {
            const auto* f = doc->feature(fid);
            out.append(f ? f->name() : QStringLiteral("Body #%1").arg(fid));
        }
    }
    if (tubeCtrl && tubeCtrl->session()) {
        for (int tid : m_selectedTubeIds) {
            const auto* m = tubeCtrl->session()->assembly.member(tid);
            out.append(m ? QStringLiteral("Tube: %1").arg(m->name()) : QStringLiteral("Tube #%1").arg(tid));
        }
    }
    return out;
}

TubeCAD::Model::MassPropertiesReport MassPropertiesSelectionOps::computeReport(
    TubeCAD::Model::PartDocument* doc,
    TubeFrameController* tubeCtrl,
    double densityGCm3,
    bool includeAllTubes) const
{
    if (!doc) return {};
    if (hasSelection()) {
        std::vector<TopoDS_Shape> shapes;
        for (const auto& body : doc->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            if (std::find(m_selectedFeatureIds.begin(), m_selectedFeatureIds.end(), body.sourceFeatureId) != m_selectedFeatureIds.end()) {
                shapes.push_back(body.shape);
            }
        }
        if (tubeCtrl && tubeCtrl->session()) {
            for (int tid : m_selectedTubeIds) {
                if (const auto* m = tubeCtrl->session()->assembly.member(tid); m && !m->activeShape().IsNull()) {
                    shapes.push_back(m->activeShape());
                }
            }
        }
        return TubeCAD::Model::MassPropertiesCalculator::computeForShapes(shapes, densityGCm3);
    }

    std::vector<TopoDS_Shape> tubeShapes;
    if (includeAllTubes && tubeCtrl && tubeCtrl->session()) {
        for (const auto& m : tubeCtrl->session()->assembly.members()) {
            if (!m.activeShape().IsNull()) tubeShapes.push_back(m.activeShape());
        }
    }
    return TubeCAD::Model::MassPropertiesCalculator::computeForDocument(*doc, densityGCm3, tubeShapes);
}

QString MassPropertiesSelectionOps::formatBanner(const TubeCAD::Model::MassPropertiesReport& rep) const
{
    if (!rep.valid) {
        return QStringLiteral("0 active CAD solids / tubes (STL reference scan is excluded)");
    }
    const QString scopeTag = hasSelection()
        ? QStringLiteral("[Selected: %1] ").arg(totalSelectedCount())
        : QStringLiteral("[All Active: %1] ").arg(rep.solidBodyCount);
    return QStringLiteral("%1Mass: %2 kg (%3 g) | Vol: %4 cm³ | Area: %5 mm²\nCOM: (%6, %7, %8) mm | I_princ: (%9, %10, %11) g·cm²")
        .arg(scopeTag)
        .arg(rep.massKg, 0, 'f', 4).arg(rep.massGrams, 0, 'f', 1).arg(rep.volumeCm3, 0, 'f', 2).arg(rep.surfaceAreaMm2, 0, 'f', 0)
        .arg(rep.centerOfMassMm.x(), 0, 'f', 2).arg(rep.centerOfMassMm.y(), 0, 'f', 2).arg(rep.centerOfMassMm.z(), 0, 'f', 2)
        .arg(rep.principalMomentsGCm2.x(), 0, 'f', 1).arg(rep.principalMomentsGCm2.y(), 0, 'f', 1).arg(rep.principalMomentsGCm2.z(), 0, 'f', 1);
}

void MassPropertiesSelectionOps::updateComActors(
    vtkRenderer* ren,
    vtkSmartPointer<vtkActor>& sphereActor,
    vtkSmartPointer<vtkActor>& crossActor,
    const TubeCAD::Model::MassPropertiesReport& rep)
{
    if (!ren) return;
    if (!rep.valid) { clearComActors(ren, sphereActor, crossActor); return; }
    const auto& c = rep.centerOfMassMm;
    vtkNew<vtkSphereSource> sph;
    sph->SetCenter(c.x(), c.y(), c.z());
    sph->SetRadius(4.2);
    sph->SetThetaResolution(20);
    sph->SetPhiResolution(20);
    sph->Update();
    auto sm = vtkSmartPointer<vtkPolyDataMapper>::New();
    sm->SetInputData(sph->GetOutput());
    if (!sphereActor) {
        sphereActor = vtkSmartPointer<vtkActor>::New();
        sphereActor->PickableOff();
        sphereActor->GetProperty()->SetColor(0.93, 0.20, 0.35);
        ren->AddActor(sphereActor);
    }
    sphereActor->SetMapper(sm);

    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    const double a = 16.0;
    pts->InsertNextPoint(c.x() - a, c.y(), c.z()); pts->InsertNextPoint(c.x() + a, c.y(), c.z());
    pts->InsertNextPoint(c.x(), c.y() - a, c.z()); pts->InsertNextPoint(c.x(), c.y() + a, c.z());
    pts->InsertNextPoint(c.x(), c.y(), c.z() - a); pts->InsertNextPoint(c.x(), c.y(), c.z() + a);
    for (vtkIdType k = 0; k < 6; k += 2) { vtkIdType seg[2] = {k, k + 1}; lines->InsertNextCell(2, seg); }
    auto pd = vtkSmartPointer<vtkPolyData>::New();
    pd->SetPoints(pts);
    pd->SetLines(lines);
    auto lm = vtkSmartPointer<vtkPolyDataMapper>::New();
    lm->SetInputData(pd);
    if (!crossActor) {
        crossActor = vtkSmartPointer<vtkActor>::New();
        crossActor->PickableOff();
        crossActor->GetProperty()->SetColor(0.98, 0.80, 0.08);
        crossActor->GetProperty()->SetLineWidth(2.6f);
        ren->AddActor(crossActor);
    }
    crossActor->SetMapper(lm);
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}

void MassPropertiesSelectionOps::clearComActors(
    vtkRenderer* ren,
    vtkSmartPointer<vtkActor>& sphereActor,
    vtkSmartPointer<vtkActor>& crossActor)
{
    if (!ren) return;
    if (sphereActor) { ren->RemoveActor(sphereActor); sphereActor = nullptr; }
    if (crossActor) { ren->RemoveActor(crossActor); crossActor = nullptr; }
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}

} // namespace TubeCAD::AppShell
