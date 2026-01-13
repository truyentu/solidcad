/**
 * @file TubePreviewManager.cpp
 * @brief Implementation of centerline and tube preview visualization
 */

#include "TubePreviewManager.h"

#include <vtkRenderer.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkGlyph3D.h>
#include <vtkSphereSource.h>
#include <vtkTubeFilter.h>
#include <vtkPolyLine.h>
#include <vtkCellArray.h>
#include <vtkUnsignedCharArray.h>
#include <vtkPointData.h>

TubePreviewManager::TubePreviewManager(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
    , m_tubeRadius(25.0)
    , m_pointSize(5.0)
    , m_selectedIndex(-1)
    , m_visible(true)
    , m_pointsVisible(true)
    , m_centerlineVisible(true)
    , m_tubePreviewVisible(true)
    , m_tubeOpacity(0.4)
{
    // Default colors
    m_pointColor[0] = 1.0; m_pointColor[1] = 0.3; m_pointColor[2] = 0.3;       // Red
    m_selectedPointColor[0] = 0.0; m_selectedPointColor[1] = 1.0; m_selectedPointColor[2] = 0.0; // Green
    m_centerlineColor[0] = 1.0; m_centerlineColor[1] = 1.0; m_centerlineColor[2] = 0.0;  // Yellow
    m_tubeColor[0] = 0.0; m_tubeColor[1] = 0.8; m_tubeColor[2] = 1.0;          // Cyan

    // Initialize data structures
    m_points = vtkSmartPointer<vtkPoints>::New();

    createActors();
}

TubePreviewManager::~TubePreviewManager()
{
    // Remove actors from renderer
    if (m_renderer) {
        if (m_pointsActor) m_renderer->RemoveActor(m_pointsActor);
        if (m_centerlineActor) m_renderer->RemoveActor(m_centerlineActor);
        if (m_tubeActor) m_renderer->RemoveActor(m_tubeActor);
    }
}

void TubePreviewManager::createActors()
{
    // === Points Actor (spheres at each PI point) ===
    m_sphereSource = vtkSmartPointer<vtkSphereSource>::New();
    m_sphereSource->SetRadius(m_pointSize);
    m_sphereSource->SetPhiResolution(12);
    m_sphereSource->SetThetaResolution(12);

    m_pointsPolyData = vtkSmartPointer<vtkPolyData>::New();
    m_pointsPolyData->SetPoints(m_points);

    m_pointColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    m_pointColors->SetNumberOfComponents(3);
    m_pointColors->SetName("Colors");

    m_pointsGlyph = vtkSmartPointer<vtkGlyph3D>::New();
    m_pointsGlyph->SetSourceConnection(m_sphereSource->GetOutputPort());
    m_pointsGlyph->SetInputData(m_pointsPolyData);
    m_pointsGlyph->SetScaleModeToDataScalingOff();
    m_pointsGlyph->SetColorModeToColorByScalar();

    vtkSmartPointer<vtkPolyDataMapper> pointsMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    pointsMapper->SetInputConnection(m_pointsGlyph->GetOutputPort());
    pointsMapper->SetScalarModeToUsePointData();
    pointsMapper->ScalarVisibilityOn();

    m_pointsActor = vtkSmartPointer<vtkActor>::New();
    m_pointsActor->SetMapper(pointsMapper);

    // === Centerline Actor (polyline) ===
    m_centerlinePolyData = vtkSmartPointer<vtkPolyData>::New();

    vtkSmartPointer<vtkPolyDataMapper> centerlineMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    centerlineMapper->SetInputData(m_centerlinePolyData);

    m_centerlineActor = vtkSmartPointer<vtkActor>::New();
    m_centerlineActor->SetMapper(centerlineMapper);
    m_centerlineActor->GetProperty()->SetColor(m_centerlineColor);
    m_centerlineActor->GetProperty()->SetLineWidth(3.0);

    // === Tube Actor (tube filter on centerline) ===
    m_tubeFilter = vtkSmartPointer<vtkTubeFilter>::New();
    m_tubeFilter->SetInputData(m_centerlinePolyData);
    m_tubeFilter->SetRadius(m_tubeRadius);
    m_tubeFilter->SetNumberOfSides(20);
    m_tubeFilter->CappingOn();

    vtkSmartPointer<vtkPolyDataMapper> tubeMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    tubeMapper->SetInputConnection(m_tubeFilter->GetOutputPort());

    m_tubeActor = vtkSmartPointer<vtkActor>::New();
    m_tubeActor->SetMapper(tubeMapper);
    m_tubeActor->GetProperty()->SetColor(m_tubeColor);
    m_tubeActor->GetProperty()->SetOpacity(m_tubeOpacity);

    // Add actors to renderer
    if (m_renderer) {
        m_renderer->AddActor(m_pointsActor);
        m_renderer->AddActor(m_centerlineActor);
        m_renderer->AddActor(m_tubeActor);
    }
}

// === Point Management ===

void TubePreviewManager::addPoint(double x, double y, double z)
{
    m_points->InsertNextPoint(x, y, z);
    updateVisualization();
    emit pointsChanged();
}

void TubePreviewManager::updatePoint(int index, double x, double y, double z)
{
    if (index >= 0 && index < m_points->GetNumberOfPoints()) {
        m_points->SetPoint(index, x, y, z);
        m_points->Modified();
        updateVisualization();
        emit pointsChanged();
    }
}

void TubePreviewManager::removePoint(int index)
{
    if (index < 0 || index >= m_points->GetNumberOfPoints()) return;

    // Create new points array without the removed point
    vtkSmartPointer<vtkPoints> newPoints = vtkSmartPointer<vtkPoints>::New();
    for (vtkIdType i = 0; i < m_points->GetNumberOfPoints(); ++i) {
        if (i != index) {
            double p[3];
            m_points->GetPoint(i, p);
            newPoints->InsertNextPoint(p);
        }
    }
    m_points->DeepCopy(newPoints);

    // Adjust selected index
    if (m_selectedIndex == index) {
        m_selectedIndex = -1;
    } else if (m_selectedIndex > index) {
        m_selectedIndex--;
    }

    updateVisualization();
    emit pointsChanged();
}

void TubePreviewManager::clearPoints()
{
    m_points->Reset();
    m_selectedIndex = -1;
    updateVisualization();
    emit pointsChanged();
}

int TubePreviewManager::pointCount() const
{
    return static_cast<int>(m_points->GetNumberOfPoints());
}

bool TubePreviewManager::getPoint(int index, double& x, double& y, double& z) const
{
    if (index < 0 || index >= m_points->GetNumberOfPoints()) {
        return false;
    }
    double p[3];
    m_points->GetPoint(index, p);
    x = p[0]; y = p[1]; z = p[2];
    return true;
}

// === Configuration ===

void TubePreviewManager::setTubeRadius(double radius)
{
    m_tubeRadius = radius;
    if (m_tubeFilter) {
        m_tubeFilter->SetRadius(radius);
        m_tubeFilter->Modified();
    }
}

void TubePreviewManager::setPointSize(double size)
{
    m_pointSize = size;
    if (m_sphereSource) {
        m_sphereSource->SetRadius(size);
        m_sphereSource->Modified();
    }
}

void TubePreviewManager::setSelectedPointIndex(int index)
{
    m_selectedIndex = index;
    updatePointColors();
}

// === Visibility ===

void TubePreviewManager::setVisible(bool visible)
{
    m_visible = visible;
    if (m_pointsActor) m_pointsActor->SetVisibility(visible && m_pointsVisible);
    if (m_centerlineActor) m_centerlineActor->SetVisibility(visible && m_centerlineVisible);
    if (m_tubeActor) m_tubeActor->SetVisibility(visible && m_tubePreviewVisible);
}

void TubePreviewManager::setPointsVisible(bool visible)
{
    m_pointsVisible = visible;
    if (m_pointsActor) m_pointsActor->SetVisibility(m_visible && visible);
}

void TubePreviewManager::setCenterlineVisible(bool visible)
{
    m_centerlineVisible = visible;
    if (m_centerlineActor) m_centerlineActor->SetVisibility(m_visible && visible);
}

void TubePreviewManager::setTubePreviewVisible(bool visible)
{
    m_tubePreviewVisible = visible;
    if (m_tubeActor) m_tubeActor->SetVisibility(m_visible && visible);
}

// === Opacity ===

void TubePreviewManager::setTubeOpacity(double opacity)
{
    m_tubeOpacity = opacity;
    if (m_tubeActor) {
        m_tubeActor->GetProperty()->SetOpacity(opacity);
    }
}

// === Colors ===

void TubePreviewManager::setPointColor(double r, double g, double b)
{
    m_pointColor[0] = r; m_pointColor[1] = g; m_pointColor[2] = b;
    updatePointColors();
}

void TubePreviewManager::setSelectedPointColor(double r, double g, double b)
{
    m_selectedPointColor[0] = r; m_selectedPointColor[1] = g; m_selectedPointColor[2] = b;
    updatePointColors();
}

void TubePreviewManager::setCenterlineColor(double r, double g, double b)
{
    m_centerlineColor[0] = r; m_centerlineColor[1] = g; m_centerlineColor[2] = b;
    if (m_centerlineActor) {
        m_centerlineActor->GetProperty()->SetColor(r, g, b);
    }
}

void TubePreviewManager::setTubeColor(double r, double g, double b)
{
    m_tubeColor[0] = r; m_tubeColor[1] = g; m_tubeColor[2] = b;
    if (m_tubeActor) {
        m_tubeActor->GetProperty()->SetColor(r, g, b);
    }
}

// === Update Visualization ===

void TubePreviewManager::updateVisualization()
{
    updatePointsActor();
    updateCenterlineActor();
    updateTubeActor();
}

void TubePreviewManager::updatePointsActor()
{
    // Update polydata with current points
    m_pointsPolyData->SetPoints(m_points);
    m_pointsPolyData->Modified();

    // Update colors
    updatePointColors();

    // Update glyph
    m_pointsGlyph->Update();
}

void TubePreviewManager::updatePointColors()
{
    vtkIdType numPoints = m_points->GetNumberOfPoints();

    m_pointColors->Reset();
    m_pointColors->SetNumberOfTuples(numPoints);

    unsigned char normalColor[3] = {
        static_cast<unsigned char>(m_pointColor[0] * 255),
        static_cast<unsigned char>(m_pointColor[1] * 255),
        static_cast<unsigned char>(m_pointColor[2] * 255)
    };

    unsigned char selectedColor[3] = {
        static_cast<unsigned char>(m_selectedPointColor[0] * 255),
        static_cast<unsigned char>(m_selectedPointColor[1] * 255),
        static_cast<unsigned char>(m_selectedPointColor[2] * 255)
    };

    for (vtkIdType i = 0; i < numPoints; ++i) {
        if (i == m_selectedIndex) {
            m_pointColors->SetTypedTuple(i, selectedColor);
        } else {
            m_pointColors->SetTypedTuple(i, normalColor);
        }
    }

    m_pointsPolyData->GetPointData()->SetScalars(m_pointColors);
    m_pointsPolyData->Modified();
}

void TubePreviewManager::updateCenterlineActor()
{
    vtkIdType numPoints = m_points->GetNumberOfPoints();

    if (numPoints < 2) {
        // Not enough points for a line
        m_centerlinePolyData->Initialize();
        m_centerlineActor->SetVisibility(false);
        return;
    }

    // Create polyline connecting all points
    m_centerlinePolyData->SetPoints(m_points);

    vtkSmartPointer<vtkPolyLine> polyLine = vtkSmartPointer<vtkPolyLine>::New();
    polyLine->GetPointIds()->SetNumberOfIds(numPoints);
    for (vtkIdType i = 0; i < numPoints; ++i) {
        polyLine->GetPointIds()->SetId(i, i);
    }

    vtkSmartPointer<vtkCellArray> cells = vtkSmartPointer<vtkCellArray>::New();
    cells->InsertNextCell(polyLine);

    m_centerlinePolyData->SetLines(cells);
    m_centerlinePolyData->Modified();

    m_centerlineActor->SetVisibility(m_visible && m_centerlineVisible);
}

void TubePreviewManager::updateTubeActor()
{
    vtkIdType numPoints = m_points->GetNumberOfPoints();

    if (numPoints < 2) {
        m_tubeActor->SetVisibility(false);
        return;
    }

    // Tube filter already connected to centerlinePolyData
    m_tubeFilter->Modified();
    m_tubeFilter->Update();

    m_tubeActor->SetVisibility(m_visible && m_tubePreviewVisible);
}
