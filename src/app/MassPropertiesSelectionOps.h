// src/app/MassPropertiesSelectionOps.h
// Stage B-3 (B3-04e): Per-body / per-tube Mass Properties selection & 3D COM marker helper.
#pragma once

#include <TubeCAD/Model/Core/MassPropertiesCalculator.h>

#include <Eigen/Core>
#include <QString>
#include <QStringList>
#include <vtkSmartPointer.h>

#include <vector>

class TubeFrameController;
class vtkActor;
class vtkRenderer;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::AppShell {

class MassPropertiesSelectionOps {
public:
    void clear();
    bool hasSelection() const noexcept { return !m_selectedFeatureIds.empty() || !m_selectedTubeIds.empty(); }
    int totalSelectedCount() const noexcept
    {
        return static_cast<int>(m_selectedFeatureIds.size() + m_selectedTubeIds.size());
    }

    bool toggleByRay(TubeCAD::Model::PartDocument* doc,
                     TubeFrameController* tubeCtrl,
                     const Eigen::Vector3d& rayO,
                     const Eigen::Vector3d& unitD,
                     QString& outStatusMsg);
    bool removeChipAt(int chipIndex);
    QStringList chipLabels(TubeCAD::Model::PartDocument* doc,
                           TubeFrameController* tubeCtrl) const;

    TubeCAD::Model::MassPropertiesReport computeReport(
        TubeCAD::Model::PartDocument* doc,
        TubeFrameController* tubeCtrl,
        double densityGCm3,
        bool includeAllTubes) const;

    QString formatBanner(const TubeCAD::Model::MassPropertiesReport& rep) const;

    static void updateComActors(vtkRenderer* ren,
                                vtkSmartPointer<vtkActor>& sphereActor,
                                vtkSmartPointer<vtkActor>& crossActor,
                                const TubeCAD::Model::MassPropertiesReport& rep);
    static void clearComActors(vtkRenderer* ren,
                               vtkSmartPointer<vtkActor>& sphereActor,
                               vtkSmartPointer<vtkActor>& crossActor);

private:
    std::vector<int> m_selectedFeatureIds;
    std::vector<int> m_selectedTubeIds;
};

} // namespace TubeCAD::AppShell
