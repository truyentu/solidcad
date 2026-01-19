/**
 * @file MultiTubeManager.cpp
 * @brief Implementation of VTK actor management for multiple tubes
 */

#include "MultiTubeManager.h"
#include "../core/occt/RollCageProject.h"

// VTK
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkActor.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkTriangle.h>

// OCCT - Tessellation
#include <BRepMesh_IncrementalMesh.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <Poly_Triangulation.hxx>
#include <BRep_Tool.hxx>
#include <TopLoc_Location.hxx>

// Qt
#include <QDebug>

MultiTubeManager::MultiTubeManager(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

MultiTubeManager::~MultiTubeManager()
{
    clearAllActors();
}

// === Project Connection ===

void MultiTubeManager::setProject(RollCageProject* project)
{
    // Disconnect from old project
    if (m_project) {
        disconnect(m_project, nullptr, this, nullptr);
    }

    m_project = project;

    if (m_project) {
        // Connect to project signals
        connect(m_project, &RollCageProject::tubeAdded,
                this, &MultiTubeManager::onTubeAdded);
        connect(m_project, &RollCageProject::tubeRemoved,
                this, &MultiTubeManager::onTubeRemoved);
        connect(m_project, &RollCageProject::tubeModified,
                this, &MultiTubeManager::onTubeModified);
        connect(m_project, &RollCageProject::tubeBuilt,
                this, &MultiTubeManager::onTubeBuilt);

        // Update all actors from project
        updateAllActors();
    }
}

// === Actor Management ===

bool MultiTubeManager::updateTubeActor(int tubeId)
{
    if (!m_project || !m_renderer) {
        return false;
    }

    const TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) {
        qWarning() << "MultiTubeManager: Tube not found:" << tubeId;
        return false;
    }

    // Get shape to display based on mode
    TopoDS_Shape shapeToDisplay;
    if (m_displayMode == DisplayMode::Trimmed && tube->isTrimmed) {
        shapeToDisplay = tube->trimmedShape;
    } else if (tube->isBuilt) {
        shapeToDisplay = tube->solidShape;
    }

    if (shapeToDisplay.IsNull()) {
        // No geometry to display yet
        return false;
    }

    // Convert to VTK polydata
    vtkSmartPointer<vtkPolyData> polyData = shapeToPolyData(shapeToDisplay);
    if (!polyData || polyData->GetNumberOfPoints() == 0) {
        qWarning() << "MultiTubeManager: Failed to convert shape for tube:" << tubeId;
        return false;
    }

    // Check if actor exists
    if (m_tubeActors.contains(tubeId)) {
        // Update existing actor
        TubeActorData& data = m_tubeActors[tubeId];
        data.polyData = polyData;
        data.mapper->SetInputData(polyData);
        data.isVisible = tube->isVisible;
        data.isSelected = tube->isSelected;
        applyVisualState(data);
    } else {
        // Create new actor
        TubeActorData data = createTubeActor(*tube);
        data.polyData = polyData;
        data.mapper->SetInputData(polyData);
        data.isVisible = tube->isVisible;

        // Add to renderer
        m_renderer->AddActor(data.actor);
        m_tubeActors[tubeId] = data;

        emit tubeActorCreated(tubeId);
    }

    m_renderer->GetRenderWindow()->Render();
    return true;
}

void MultiTubeManager::removeTubeActor(int tubeId)
{
    if (!m_tubeActors.contains(tubeId)) {
        return;
    }

    TubeActorData& data = m_tubeActors[tubeId];

    if (m_renderer && data.actor) {
        m_renderer->RemoveActor(data.actor);
    }

    m_tubeActors.remove(tubeId);

    // Clear selection if this was selected
    if (m_selectedTubeId == tubeId) {
        m_selectedTubeId = -1;
    }
    if (m_highlightedTubeId == tubeId) {
        m_highlightedTubeId = -1;
    }

    emit tubeActorRemoved(tubeId);

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void MultiTubeManager::updateAllActors()
{
    if (!m_project) {
        return;
    }

    // Disable rendering during batch update for better performance
    vtkRenderWindow* renderWindow = nullptr;
    if (m_renderer) {
        renderWindow = m_renderer->GetRenderWindow();
        if (renderWindow) {
            renderWindow->SetAbortRender(1);
        }
    }

    // Remove actors for tubes that no longer exist
    QList<int> existingIds = m_tubeActors.keys();
    for (int id : existingIds) {
        if (!m_project->getTube(id)) {
            removeTubeActor(id);
        }
    }

    // Update/create actors for all tubes
    for (const TubeMember& tube : m_project->tubes()) {
        if (tube.isBuilt) {
            updateTubeActor(tube.id);
        }
    }

    // Re-enable rendering and perform single render at end
    if (renderWindow) {
        renderWindow->SetAbortRender(0);
        renderWindow->Render();
    }
}

void MultiTubeManager::clearAllActors()
{
    QList<int> ids = m_tubeActors.keys();
    for (int id : ids) {
        removeTubeActor(id);
    }
}

bool MultiTubeManager::hasActor(int tubeId) const
{
    return m_tubeActors.contains(tubeId);
}

vtkActor* MultiTubeManager::getActor(int tubeId) const
{
    if (m_tubeActors.contains(tubeId)) {
        return m_tubeActors[tubeId].actor;
    }
    return nullptr;
}

// === Selection ===

void MultiTubeManager::selectTube(int tubeId)
{
    if (tubeId == m_selectedTubeId) {
        return;
    }

    // Deselect previous
    if (m_selectedTubeId >= 0 && m_tubeActors.contains(m_selectedTubeId)) {
        TubeActorData& prevData = m_tubeActors[m_selectedTubeId];
        prevData.isSelected = false;
        applyVisualState(prevData);
    }

    m_selectedTubeId = tubeId;

    // Select new
    if (tubeId >= 0 && m_tubeActors.contains(tubeId)) {
        TubeActorData& data = m_tubeActors[tubeId];
        data.isSelected = true;
        applyVisualState(data);
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }

    emit selectionChanged(tubeId);
}

void MultiTubeManager::deselectAll()
{
    selectTube(-1);
}

void MultiTubeManager::toggleSelection(int tubeId)
{
    if (m_selectedTubeId == tubeId) {
        selectTube(-1);
    } else {
        selectTube(tubeId);
    }
}

// === Highlighting ===

void MultiTubeManager::highlightTube(int tubeId)
{
    if (tubeId == m_highlightedTubeId) {
        return;
    }

    // Clear previous highlight
    if (m_highlightedTubeId >= 0 && m_tubeActors.contains(m_highlightedTubeId)) {
        TubeActorData& prevData = m_tubeActors[m_highlightedTubeId];
        prevData.isHighlighted = false;
        applyVisualState(prevData);
    }

    m_highlightedTubeId = tubeId;

    // Apply new highlight
    if (tubeId >= 0 && m_tubeActors.contains(tubeId)) {
        TubeActorData& data = m_tubeActors[tubeId];
        data.isHighlighted = true;
        applyVisualState(data);
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void MultiTubeManager::clearHighlight()
{
    highlightTube(-1);
}

// === Visibility ===

void MultiTubeManager::setTubeVisible(int tubeId, bool visible)
{
    if (!m_tubeActors.contains(tubeId)) {
        return;
    }

    TubeActorData& data = m_tubeActors[tubeId];
    if (data.isVisible == visible) {
        return;
    }

    data.isVisible = visible;
    data.actor->SetVisibility(visible ? 1 : 0);

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }

    emit visibilityChanged(tubeId, visible);
}

bool MultiTubeManager::isTubeVisible(int tubeId) const
{
    if (m_tubeActors.contains(tubeId)) {
        return m_tubeActors[tubeId].isVisible;
    }
    return false;
}

void MultiTubeManager::showAll()
{
    setAllVisible(true);
}

void MultiTubeManager::hideAll()
{
    setAllVisible(false);
}

void MultiTubeManager::toggleVisibility(int tubeId)
{
    if (m_tubeActors.contains(tubeId)) {
        setTubeVisible(tubeId, !m_tubeActors[tubeId].isVisible);
    }
}

void MultiTubeManager::setAllVisible(bool visible)
{
    for (int tubeId : m_tubeActors.keys()) {
        TubeActorData& data = m_tubeActors[tubeId];
        data.isVisible = visible;
        data.actor->SetVisibility(visible ? 1 : 0);
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

// === Appearance ===

void MultiTubeManager::setTubeColor(int tubeId, double r, double g, double b)
{
    if (!m_tubeActors.contains(tubeId)) {
        return;
    }

    TubeActorData& data = m_tubeActors[tubeId];
    data.baseColor = {r, g, b};
    applyVisualState(data);

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void MultiTubeManager::setAllTubesColor(double r, double g, double b)
{
    for (int tubeId : m_tubeActors.keys()) {
        TubeActorData& data = m_tubeActors[tubeId];
        data.baseColor = {r, g, b};
        applyVisualState(data);
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void MultiTubeManager::setSelectedColor(double r, double g, double b)
{
    m_selectedColor = {r, g, b};

    // Update selected tube if any
    if (m_selectedTubeId >= 0 && m_tubeActors.contains(m_selectedTubeId)) {
        applyVisualState(m_tubeActors[m_selectedTubeId]);
        if (m_renderer) {
            m_renderer->GetRenderWindow()->Render();
        }
    }
}

void MultiTubeManager::setHighlightColor(double r, double g, double b)
{
    m_highlightColor = {r, g, b};

    // Update highlighted tube if any
    if (m_highlightedTubeId >= 0 && m_tubeActors.contains(m_highlightedTubeId)) {
        applyVisualState(m_tubeActors[m_highlightedTubeId]);
        if (m_renderer) {
            m_renderer->GetRenderWindow()->Render();
        }
    }
}

void MultiTubeManager::setTubeOpacity(int tubeId, double opacity)
{
    if (!m_tubeActors.contains(tubeId)) {
        return;
    }

    TubeActorData& data = m_tubeActors[tubeId];
    data.baseOpacity = opacity;
    data.actor->GetProperty()->SetOpacity(opacity);

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void MultiTubeManager::setAllOpacity(double opacity)
{
    for (int tubeId : m_tubeActors.keys()) {
        TubeActorData& data = m_tubeActors[tubeId];
        data.baseOpacity = opacity;
        data.actor->GetProperty()->SetOpacity(opacity);
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

// === Display Mode ===

void MultiTubeManager::setDisplayMode(DisplayMode mode)
{
    if (m_displayMode == mode) {
        return;
    }

    m_displayMode = mode;
    updateAllActors();
}

// === Picking Support ===

int MultiTubeManager::findTubeIdByActor(vtkActor* actor) const
{
    if (!actor) {
        return -1;
    }

    for (auto it = m_tubeActors.begin(); it != m_tubeActors.end(); ++it) {
        if (it.value().actor.Get() == actor) {
            return it.key();
        }
    }

    return -1;
}

// === Private Slots ===

void MultiTubeManager::onTubeAdded(int tubeId)
{
    // Actor will be created when tube is built
    Q_UNUSED(tubeId);
}

void MultiTubeManager::onTubeRemoved(int tubeId)
{
    removeTubeActor(tubeId);
}

void MultiTubeManager::onTubeModified(int tubeId)
{
    updateTubeActor(tubeId);
}

void MultiTubeManager::onTubeBuilt(int tubeId, bool success)
{
    if (success) {
        updateTubeActor(tubeId);
    } else {
        removeTubeActor(tubeId);
    }
}

// === Private Methods ===

vtkSmartPointer<vtkPolyData> MultiTubeManager::shapeToPolyData(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) {
        return nullptr;
    }

    // Tessellate the shape
    // Linear deflection = 0.1mm, Angular deflection = 0.5 rad
    BRepMesh_IncrementalMesh mesher(shape, 0.1, Standard_False, 0.5, Standard_True);
    mesher.Perform();

    if (!mesher.IsDone()) {
        qWarning() << "MultiTubeManager: Tessellation failed";
        return nullptr;
    }

    // Create VTK structures
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> triangles = vtkSmartPointer<vtkCellArray>::New();

    int pointOffset = 0;

    // Iterate over all faces
    for (TopExp_Explorer expFace(shape, TopAbs_FACE); expFace.More(); expFace.Next()) {
        TopoDS_Face face = TopoDS::Face(expFace.Current());

        TopLoc_Location location;
        Handle(Poly_Triangulation) triangulation = BRep_Tool::Triangulation(face, location);

        if (triangulation.IsNull()) {
            continue;
        }

        // Get transformation
        gp_Trsf trsf = location.Transformation();

        // Add nodes
        int nbNodes = triangulation->NbNodes();
        for (int i = 1; i <= nbNodes; ++i) {
            gp_Pnt p = triangulation->Node(i);
            p.Transform(trsf);
            points->InsertNextPoint(p.X(), p.Y(), p.Z());
        }

        // Add triangles
        int nbTriangles = triangulation->NbTriangles();
        for (int i = 1; i <= nbTriangles; ++i) {
            const Poly_Triangle& tri = triangulation->Triangle(i);

            int n1, n2, n3;
            tri.Get(n1, n2, n3);

            // Adjust for 0-based indexing and point offset
            n1 = pointOffset + n1 - 1;
            n2 = pointOffset + n2 - 1;
            n3 = pointOffset + n3 - 1;

            // Handle face orientation
            if (face.Orientation() == TopAbs_REVERSED) {
                std::swap(n2, n3);
            }

            vtkSmartPointer<vtkTriangle> vtkTri = vtkSmartPointer<vtkTriangle>::New();
            vtkTri->GetPointIds()->SetId(0, n1);
            vtkTri->GetPointIds()->SetId(1, n2);
            vtkTri->GetPointIds()->SetId(2, n3);
            triangles->InsertNextCell(vtkTri);
        }

        pointOffset += nbNodes;
    }

    // Create polydata
    vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetPolys(triangles);

    return polyData;
}

TubeActorData MultiTubeManager::createTubeActor(const TubeMember& tube)
{
    TubeActorData data;
    data.tubeId = tube.id;
    data.baseColor = m_defaultColor;
    data.baseOpacity = 1.0;
    data.isVisible = tube.isVisible;
    data.isSelected = tube.isSelected;
    data.isHighlighted = false;

    // Create mapper
    data.mapper = vtkSmartPointer<vtkPolyDataMapper>::New();

    // Create actor
    data.actor = vtkSmartPointer<vtkActor>::New();
    data.actor->SetMapper(data.mapper);

    // Set initial appearance
    applyVisualState(data);

    return data;
}

void MultiTubeManager::applyVisualState(TubeActorData& data)
{
    if (!data.actor) {
        return;
    }

    vtkProperty* prop = data.actor->GetProperty();

    // Determine color based on state (priority: selected > highlighted > base)
    std::array<double, 3> color = data.baseColor;

    if (data.isHighlighted && !data.isSelected) {
        color = m_highlightColor;
    }

    if (data.isSelected) {
        color = m_selectedColor;
    }

    prop->SetColor(color[0], color[1], color[2]);
    prop->SetOpacity(data.baseOpacity);

    // Visual enhancements for selection
    if (data.isSelected) {
        prop->SetLineWidth(2.0);
        prop->SetEdgeVisibility(1);
        prop->SetEdgeColor(1.0, 0.3, 0.0);
    } else {
        prop->SetLineWidth(1.0);
        prop->SetEdgeVisibility(0);
    }

    // Visibility
    data.actor->SetVisibility(data.isVisible ? 1 : 0);
}

void MultiTubeManager::updateActorAppearance(TubeActorData& data)
{
    applyVisualState(data);
}
