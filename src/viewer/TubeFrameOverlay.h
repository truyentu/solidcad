/**
 * @file TubeFrameOverlay.h
 * @brief Layer-3 VTK overlay rendering TubeFrameAssembly solids and red Min Clamp violation segments
 */

#pragma once

#include <QObject>

#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

#include <unordered_map>
#include <unordered_set>
#include <vector>

class vtkActor;
class vtkPolyData;
class vtkRenderer;

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <tube/TubeToolSession.h>
#endif

class TubeFrameOverlay : public QObject
{
    Q_OBJECT

public:
    explicit TubeFrameOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~TubeFrameOverlay() override;

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    void syncAssembly(const TubeCAD::TubeCore::TubeFrameAssembly& assembly,
                      const std::unordered_set<int>& hiddenMemberIds = {});
    void syncViolationHighlights(
        const std::vector<TubeCAD::App::TubeHighlightSegment>& highlights);
    void setGhostPreview(const TubeCAD::App::TubeGhostPreviewData& ghost);
    void clearGhostPreview();
#endif
    void clear();

    int memberActorCount() const noexcept { return static_cast<int>(m_memberActors.size()); }
    int highlightActorCount() const noexcept { return static_cast<int>(m_highlightActors.size()); }
    int ghostActorCount() const noexcept { return static_cast<int>(m_ghostActors.size()); }

private:
    void clearMemberActors();
    void clearHighlightActors();
    void clearGhostActors();
    void renderIfReady();

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static vtkSmartPointer<vtkPolyData> shapeToPolyData(const TopoDS_Shape& shape);
    void rebuildHighlightActors();

    std::vector<TubeCAD::App::TubeHighlightSegment> m_committedHighlights;
    std::vector<TubeCAD::App::TubeHighlightSegment> m_previewHighlights;
#endif

    vtkWeakPointer<vtkRenderer> m_renderer;
    std::unordered_map<int, vtkSmartPointer<vtkActor>> m_memberActors;
    std::vector<vtkSmartPointer<vtkActor>> m_highlightActors;
    std::vector<vtkSmartPointer<vtkActor>> m_ghostActors;
};
