/**
 * @file CenterlineVisualizer.cpp
 * @brief Implementation of CenterlineVisualizer class
 */

#include "CenterlineVisualizer.h"
#include "../core/tube/TubeCenterline.h"

#include <gp_Pnt.hxx>

#include <vtkRenderer.h>
#include <vtkUnsignedCharArray.h>
#include <vtkCellArray.h>
#include <vtkPointData.h>
#include <vtkCellData.h>
#include <vtkProperty.h>
#include <vtkCellPicker.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>

#include <QDebug>
#include <QTimer>

#include <algorithm>
#include <stdexcept>

CenterlineVisualizer::CenterlineVisualizer(QObject* parent)
    : QObject(parent)
{
    setupPipeline();

    // Create debounce timer - single shot, fires after delay
    m_debounceTimer = new QTimer(this);
    m_debounceTimer->setSingleShot(true);
    m_debounceTimer->setInterval(50);  // 50ms debounce delay
    connect(m_debounceTimer, &QTimer::timeout, this, [this]() {
        performDeferredUpdate();
    });
}

CenterlineVisualizer::~CenterlineVisualizer()
{
    removeFromRenderer();
}

void CenterlineVisualizer::setupPipeline()
{
    // === Point Visualization Pipeline ===

    // Points container
    m_vtkPoints = vtkSmartPointer<vtkPoints>::New();

    // PolyData for points
    m_pointsPolyData = vtkSmartPointer<vtkPolyData>::New();
    m_pointsPolyData->SetPoints(m_vtkPoints);

    // Vertex cells for each point
    vtkSmartPointer<vtkCellArray> vertices = vtkSmartPointer<vtkCellArray>::New();
    m_pointsPolyData->SetVerts(vertices);

    // Colors per point
    m_pointColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    m_pointColors->SetNumberOfComponents(3);
    m_pointColors->SetName("Colors");
    m_pointsPolyData->GetPointData()->SetScalars(m_pointColors);

    // Sphere glyph source
    m_sphereSource = vtkSmartPointer<vtkSphereSource>::New();
    m_sphereSource->SetRadius(m_pointSize);
    m_sphereSource->SetThetaResolution(16);
    m_sphereSource->SetPhiResolution(16);

    // Glyph3D to place spheres at each point
    m_pointGlyph = vtkSmartPointer<vtkGlyph3D>::New();
    m_pointGlyph->SetInputData(m_pointsPolyData);
    m_pointGlyph->SetSourceConnection(m_sphereSource->GetOutputPort());
    m_pointGlyph->SetScaleModeToDataScalingOff();
    m_pointGlyph->SetColorModeToColorByScalar();
    m_pointGlyph->ScalingOff();

    // Mapper
    m_pointMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_pointMapper->SetInputConnection(m_pointGlyph->GetOutputPort());
    m_pointMapper->SetScalarModeToUsePointData();
    m_pointMapper->ScalarVisibilityOn();

    // Actor
    m_pointActor = vtkSmartPointer<vtkActor>::New();
    m_pointActor->SetMapper(m_pointMapper);
    m_pointActor->GetProperty()->SetAmbient(0.3);
    m_pointActor->GetProperty()->SetDiffuse(0.7);

    // === Segment Visualization Pipeline ===

    m_segmentPoints = vtkSmartPointer<vtkPoints>::New();
    m_segmentLines = vtkSmartPointer<vtkCellArray>::New();

    m_segmentsPolyData = vtkSmartPointer<vtkPolyData>::New();
    m_segmentsPolyData->SetPoints(m_segmentPoints);
    m_segmentsPolyData->SetLines(m_segmentLines);

    // Colors per segment
    m_segmentColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    m_segmentColors->SetNumberOfComponents(3);
    m_segmentColors->SetName("Colors");
    m_segmentsPolyData->GetCellData()->SetScalars(m_segmentColors);

    // Mapper
    m_segmentMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_segmentMapper->SetInputData(m_segmentsPolyData);
    m_segmentMapper->SetScalarModeToUseCellData();

    // Actor
    m_segmentActor = vtkSmartPointer<vtkActor>::New();
    m_segmentActor->SetMapper(m_segmentMapper);
    m_segmentActor->GetProperty()->SetLineWidth(static_cast<float>(m_lineWidth));
}

void CenterlineVisualizer::setRenderer(vtkRenderer* renderer)
{
    if (m_renderer == renderer) {
        return;
    }

    removeFromRenderer();
    m_renderer = renderer;

    if (m_renderer && m_visible) {
        addToRenderer();
    }
}

void CenterlineVisualizer::setCenterline(TubeCenterline* centerline)
{
    if (m_centerline) {
        disconnect(m_centerline, nullptr, this, nullptr);
    }

    m_centerline = centerline;

    if (m_centerline) {
        connect(m_centerline, &TubeCenterline::centerlineChanged,
                this, &CenterlineVisualizer::update);
    }

    update();
}

void CenterlineVisualizer::update()
{
    // Debounce mechanism: restart timer on each call
    // This batches rapid updates and waits for a quiet period before executing
    m_updatePending = true;

    // If already updating, the timer will catch up after current update finishes
    if (m_updating) {
        qDebug() << "CenterlineVisualizer::update() QUEUED (currently updating)";
        return;
    }

    // (Re)start the debounce timer - resets on each call
    m_debounceTimer->start();
    qDebug() << "CenterlineVisualizer::update() timer started/restarted";
}

void CenterlineVisualizer::performDeferredUpdate()
{
    qDebug() << "CenterlineVisualizer::performDeferredUpdate() BEGIN";

    // Guard against re-entrancy
    if (m_updating) {
        qDebug() << "CenterlineVisualizer::performDeferredUpdate() SKIPPED (already updating)";
        // Re-queue if there was a pending update
        if (m_updatePending) {
            m_debounceTimer->start();
        }
        return;
    }

    m_updating = true;
    m_updatePending = false;

    try {
        if (!m_centerline) {
            qDebug() << "CenterlineVisualizer::performDeferredUpdate() no centerline";
            m_updating = false;
            return;
        }

        qDebug() << "CenterlineVisualizer::performDeferredUpdate() calling updatePointsData";
        updatePointsData();
        qDebug() << "CenterlineVisualizer::performDeferredUpdate() calling updateSegmentsData";
        updateSegmentsData();
        qDebug() << "CenterlineVisualizer::performDeferredUpdate() data updated";

        // Now render
        if (m_renderer && m_renderer->GetRenderWindow()) {
            qDebug() << "CenterlineVisualizer::performDeferredUpdate() Render() BEGIN";
            m_renderer->GetRenderWindow()->Render();
            qDebug() << "CenterlineVisualizer::performDeferredUpdate() Render() END";
        }
    } catch (const std::exception& e) {
        qDebug() << "CenterlineVisualizer::performDeferredUpdate() EXCEPTION:" << e.what();
    } catch (...) {
        qDebug() << "CenterlineVisualizer::performDeferredUpdate() UNKNOWN EXCEPTION";
    }

    m_updating = false;
    qDebug() << "CenterlineVisualizer::performDeferredUpdate() END";

    // Check if another update was queued while we were updating
    if (m_updatePending) {
        qDebug() << "CenterlineVisualizer::performDeferredUpdate() re-queuing pending update";
        m_debounceTimer->start();
    }
}

void CenterlineVisualizer::updatePointsData()
{
    qDebug() << "updatePointsData() BEGIN";
    if (!m_pointsPolyData) {
        qDebug() << "updatePointsData() no m_pointsPolyData";
        return;
    }

    // Create fresh VTK objects each time (safer than Reset)
    vtkSmartPointer<vtkPoints> newPoints = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> vertices = vtkSmartPointer<vtkCellArray>::New();
    vtkSmartPointer<vtkUnsignedCharArray> newColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    newColors->SetNumberOfComponents(3);
    newColors->SetName("Colors");

    if (!m_centerline) {
        qDebug() << "updatePointsData() no m_centerline";
        m_pointsPolyData->SetPoints(newPoints);
        m_pointsPolyData->SetVerts(vertices);
        m_pointsPolyData->GetPointData()->SetScalars(newColors);
        m_pointsPolyData->Modified();
        return;
    }

    // SAFETY: Copy points to local vector to avoid race condition
    // if centerline is modified via Qt signals during iteration.
    qDebug() << "updatePointsData() copying points...";
    std::vector<TubeCenterlinePoint> pointsCopy;
    try {
        pointsCopy = m_centerline->points();  // Copy, not reference
    } catch (...) {
        qDebug() << "updatePointsData() EXCEPTION copying points";
        m_pointsPolyData->SetPoints(newPoints);
        m_pointsPolyData->SetVerts(vertices);
        m_pointsPolyData->GetPointData()->SetScalars(newColors);
        m_pointsPolyData->Modified();
        return;
    }
    int numPoints = static_cast<int>(pointsCopy.size());
    qDebug() << "updatePointsData() copied" << numPoints << "points";

    for (int i = 0; i < numPoints; ++i) {
        qDebug() << "updatePointsData() processing point" << i;
        const TubeCenterlinePoint& pt = pointsCopy[i];
        qDebug() << "updatePointsData() point" << i << "state=" << static_cast<int>(pt.state);

        // Add point position
        vtkIdType pid = newPoints->InsertNextPoint(
            pt.position.X(),
            pt.position.Y(),
            pt.position.Z()
        );

        // Add vertex cell
        vertices->InsertNextCell(1);
        vertices->InsertCellPoint(pid);

        // Determine color
        unsigned char color[3];

        if (i == m_selectedPointIndex || isSelected(i)) {
            // Selected point (single or multi-select) - yellow
            color[0] = m_selectedColor[0];
            color[1] = m_selectedColor[1];
            color[2] = m_selectedColor[2];
        } else if (i == m_hoveredPointIndex) {
            // Hovered point - lighter version of state color
            switch (pt.state) {
                case PointState::ANCHOR:
                    color[0] = 255; color[1] = 128; color[2] = 128; // Light red
                    break;
                case PointState::FIXED:
                    color[0] = 128; color[1] = 178; color[2] = 255; // Light blue
                    break;
                case PointState::FLEXIBLE:
                    color[0] = 128; color[1] = 255; color[2] = 128; // Light green
                    break;
                case PointState::TANGENT:
                    color[0] = 255; color[1] = 200; color[2] = 128; // Light orange
                    break;
            }
        } else {
            // Normal state color
            switch (pt.state) {
                case PointState::ANCHOR:
                    color[0] = m_anchorColor[0];
                    color[1] = m_anchorColor[1];
                    color[2] = m_anchorColor[2];
                    break;
                case PointState::FIXED:
                    color[0] = m_fixedColor[0];
                    color[1] = m_fixedColor[1];
                    color[2] = m_fixedColor[2];
                    break;
                case PointState::FLEXIBLE:
                    color[0] = m_flexibleColor[0];
                    color[1] = m_flexibleColor[1];
                    color[2] = m_flexibleColor[2];
                    break;
                case PointState::TANGENT:
                    color[0] = m_tangentColor[0];
                    color[1] = m_tangentColor[1];
                    color[2] = m_tangentColor[2];
                    break;
            }
        }

        newColors->InsertNextTypedTuple(color);
    }

    qDebug() << "updatePointsData() setting polydata...";
    m_pointsPolyData->SetPoints(newPoints);
    m_pointsPolyData->SetVerts(vertices);
    m_pointsPolyData->GetPointData()->SetScalars(newColors);
    m_pointsPolyData->Modified();

    qDebug() << "updatePointsData() updating glyph...";
    // Force glyph to update with new data
    if (m_pointGlyph) {
        m_pointGlyph->SetInputData(m_pointsPolyData);
        m_pointGlyph->Update();
    }

    // Keep references
    m_vtkPoints = newPoints;
    m_pointColors = newColors;
    qDebug() << "updatePointsData() END";
}

void CenterlineVisualizer::updateSegmentsData()
{
    qDebug() << "updateSegmentsData() BEGIN";
    if (!m_segmentsPolyData) {
        qDebug() << "updateSegmentsData() no m_segmentsPolyData";
        return;
    }

    // Create fresh VTK objects each time (safer than Reset)
    vtkSmartPointer<vtkPoints> newPoints = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> newLines = vtkSmartPointer<vtkCellArray>::New();
    vtkSmartPointer<vtkUnsignedCharArray> newColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    newColors->SetNumberOfComponents(3);
    newColors->SetName("Colors");

    if (!m_centerline) {
        m_segmentsPolyData->SetPoints(newPoints);
        m_segmentsPolyData->SetLines(newLines);
        m_segmentsPolyData->GetCellData()->SetScalars(newColors);
        m_segmentsPolyData->Modified();
        return;
    }

    // SAFETY: Copy segments to local vector to avoid iterator invalidation
    // if rebuildSegments() is called via Qt signals during iteration.
    // This prevents crash when segments vector is modified while we're reading it.
    qDebug() << "updateSegmentsData() copying segments...";
    std::vector<CenterlineSegment> segments;
    try {
        segments = m_centerline->segments();  // Copy, not reference
    } catch (...) {
        qDebug() << "updateSegmentsData() EXCEPTION copying segments";
        m_segmentsPolyData->SetPoints(newPoints);
        m_segmentsPolyData->SetLines(newLines);
        m_segmentsPolyData->GetCellData()->SetScalars(newColors);
        m_segmentsPolyData->Modified();
        return;
    }
    size_t segCount = segments.size();
    qDebug() << "updateSegmentsData() copied" << segCount << "segments";

    // SAFETY: Also copy points to avoid race condition with getPoint()
    qDebug() << "updateSegmentsData() copying points...";
    std::vector<TubeCenterlinePoint> pointsCopy;
    try {
        pointsCopy = m_centerline->points();  // Copy, not reference
    } catch (...) {
        qDebug() << "updateSegmentsData() EXCEPTION copying points";
        m_segmentsPolyData->SetPoints(newPoints);
        m_segmentsPolyData->SetLines(newLines);
        m_segmentsPolyData->GetCellData()->SetScalars(newColors);
        m_segmentsPolyData->Modified();
        return;
    }
    int numPoints = static_cast<int>(pointsCopy.size());
    qDebug() << "updateSegmentsData() copied" << numPoints << "points";

    for (int i = 0; i < numPoints; ++i) {
        const TubeCenterlinePoint& pt = pointsCopy[i];

        newPoints->InsertNextPoint(
            pt.position.X(),
            pt.position.Y(),
            pt.position.Z()
        );
    }

    // Build line segments
    for (size_t s = 0; s < segCount; ++s) {
        const CenterlineSegment& seg = segments[s];

        if (seg.startPointIdx < 0 || seg.startPointIdx >= numPoints ||
            seg.endPointIdx < 0 || seg.endPointIdx >= numPoints) {
            continue;
        }

        // Segment color based on confirmed state
        unsigned char color[3];
        if (seg.confirmed) {
            color[0] = m_confirmedLineColor[0];
            color[1] = m_confirmedLineColor[1];
            color[2] = m_confirmedLineColor[2];
        } else {
            color[0] = m_previewLineColor[0];
            color[1] = m_previewLineColor[1];
            color[2] = m_previewLineColor[2];
        }

        // Check if this segment has arc samples (bend visualization)
        if (!seg.arcSamples.empty() && seg.arcSamples.size() >= 2) {
            // Arc exists at junction (startPointIdx)
            // Arc samples contain: T1 -> arc curve points -> T2
            // T1 is tangent point on PREVIOUS segment
            // T2 is tangent point on THIS segment
            //
            // Draw complete path:
            // 1. Line from previous point to T1
            // 2. Arc curve (T1 -> ... -> T2)
            // 3. Line from T2 to endPoint

            unsigned char arcColor[3] = {255, 165, 0};  // Orange for arcs

            // 1. Draw line from previous point to T1 (if previous point exists)
            if (seg.startPointIdx > 0) {
                const TubeCenterlinePoint& prevPt = pointsCopy[seg.startPointIdx - 1];
                const gp_Pnt& t1 = seg.arcSamples.front();

                vtkIdType prevId = newPoints->InsertNextPoint(
                    prevPt.position.X(), prevPt.position.Y(), prevPt.position.Z());
                vtkIdType t1Id = newPoints->InsertNextPoint(t1.X(), t1.Y(), t1.Z());

                newLines->InsertNextCell(2);
                newLines->InsertCellPoint(prevId);
                newLines->InsertCellPoint(t1Id);
                newColors->InsertNextTypedTuple(color);
            }

            // 2. Draw arc curve
            for (size_t i = 0; i < seg.arcSamples.size() - 1; ++i) {
                const gp_Pnt& p1 = seg.arcSamples[i];
                const gp_Pnt& p2 = seg.arcSamples[i + 1];

                vtkIdType id1 = newPoints->InsertNextPoint(p1.X(), p1.Y(), p1.Z());
                vtkIdType id2 = newPoints->InsertNextPoint(p2.X(), p2.Y(), p2.Z());

                newLines->InsertNextCell(2);
                newLines->InsertCellPoint(id1);
                newLines->InsertCellPoint(id2);

                newColors->InsertNextTypedTuple(arcColor);
            }

            // 3. Draw line from T2 to endPoint
            const gp_Pnt& t2 = seg.arcSamples.back();
            const TubeCenterlinePoint& endPt = pointsCopy[seg.endPointIdx];

            vtkIdType t2Id = newPoints->InsertNextPoint(t2.X(), t2.Y(), t2.Z());
            vtkIdType endId = newPoints->InsertNextPoint(
                endPt.position.X(), endPt.position.Y(), endPt.position.Z());

            newLines->InsertNextCell(2);
            newLines->InsertCellPoint(t2Id);
            newLines->InsertCellPoint(endId);
            newColors->InsertNextTypedTuple(color);

        } else {
            // No arc - check if we should draw straight line
            // If the NEXT segment has arc at its startPoint (which is our endPoint),
            // don't draw this segment (next segment will draw prev->T1)
            bool nextSegHasArc = false;
            if (s + 1 < segCount) {
                const CenterlineSegment& nextSeg = segments[s + 1];
                if (!nextSeg.arcSamples.empty() && nextSeg.arcSamples.size() >= 2) {
                    nextSegHasArc = true;
                }
            }

            if (!nextSegHasArc) {
                // Draw straight line segment between points
                newLines->InsertNextCell(2);
                newLines->InsertCellPoint(seg.startPointIdx);
                newLines->InsertCellPoint(seg.endPointIdx);

                newColors->InsertNextTypedTuple(color);
            }
            // If next segment has arc, skip drawing - next segment handles prev->T1
        }
    }

    qDebug() << "updateSegmentsData() built" << segCount << "segments";

    qDebug() << "updateSegmentsData() setting polydata...";
    // Update polydata with new arrays
    m_segmentsPolyData->SetPoints(newPoints);
    m_segmentsPolyData->SetLines(newLines);
    m_segmentsPolyData->GetCellData()->SetScalars(newColors);
    m_segmentsPolyData->Modified();

    qDebug() << "updateSegmentsData() updating mapper...";
    // Force mapper update
    if (m_segmentMapper) {
        m_segmentMapper->Update();
    }

    // Keep references to prevent early destruction
    m_segmentPoints = newPoints;
    m_segmentLines = newLines;
    m_segmentColors = newColors;
    qDebug() << "updateSegmentsData() END";
}

void CenterlineVisualizer::addToRenderer()
{
    if (!m_renderer || m_addedToRenderer) {
        return;
    }

    m_renderer->AddActor(m_pointActor);
    m_renderer->AddActor(m_segmentActor);
    m_addedToRenderer = true;
}

void CenterlineVisualizer::removeFromRenderer()
{
    if (!m_renderer || !m_addedToRenderer) {
        return;
    }

    m_renderer->RemoveActor(m_pointActor);
    m_renderer->RemoveActor(m_segmentActor);
    m_addedToRenderer = false;
}

void CenterlineVisualizer::setVisible(bool visible)
{
    if (m_visible == visible) {
        return;
    }

    m_visible = visible;

    if (m_renderer) {
        if (visible) {
            addToRenderer();
        } else {
            removeFromRenderer();
        }
        if (m_renderer->GetRenderWindow()) {
            m_renderer->GetRenderWindow()->Render();
        }
    }
}

bool CenterlineVisualizer::isVisible() const
{
    return m_visible;
}

void CenterlineVisualizer::setSelectedPoint(int index)
{
    if (m_selectedPointIndex == index) {
        return;
    }

    m_selectedPointIndex = index;
    update();  // Use debounced update instead of direct updatePointsData()
}

void CenterlineVisualizer::setHoveredPoint(int index)
{
    if (m_hoveredPointIndex == index) {
        return;
    }

    m_hoveredPointIndex = index;
    update();  // Use debounced update instead of direct updatePointsData()
}

int CenterlineVisualizer::pickPoint(int screenX, int screenY)
{
    if (!m_renderer || !m_centerline) {
        return -1;
    }

    vtkSmartPointer<vtkCellPicker> picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.01);
    picker->AddPickList(m_pointActor);
    picker->PickFromListOn();

    // Perform pick
    picker->Pick(screenX, screenY, 0, m_renderer);

    if (picker->GetCellId() < 0) {
        return -1;
    }

    // Get picked position
    double pos[3];
    picker->GetPickPosition(pos);

    // Find closest point in centerline
    double minDist = std::numeric_limits<double>::max();
    int closestIdx = -1;

    int numPoints = m_centerline->pointCount();
    for (int i = 0; i < numPoints; ++i) {
        const TubeCenterlinePoint* pt = m_centerline->getPoint(i);
        if (!pt) continue;

        double dx = pt->position.X() - pos[0];
        double dy = pt->position.Y() - pos[1];
        double dz = pt->position.Z() - pos[2];
        double dist = dx*dx + dy*dy + dz*dz;

        if (dist < minDist) {
            minDist = dist;
            closestIdx = i;
        }
    }

    // Check if within tolerance (point size)
    if (minDist > m_pointSize * m_pointSize * 4) {
        return -1;
    }

    return closestIdx;
}

// === Visual Settings ===

void CenterlineVisualizer::setAnchorColor(double r, double g, double b)
{
    m_anchorColor[0] = static_cast<unsigned char>(r * 255);
    m_anchorColor[1] = static_cast<unsigned char>(g * 255);
    m_anchorColor[2] = static_cast<unsigned char>(b * 255);
    update();  // Use debounced update
}

void CenterlineVisualizer::setFixedColor(double r, double g, double b)
{
    m_fixedColor[0] = static_cast<unsigned char>(r * 255);
    m_fixedColor[1] = static_cast<unsigned char>(g * 255);
    m_fixedColor[2] = static_cast<unsigned char>(b * 255);
    update();  // Use debounced update
}

void CenterlineVisualizer::setFlexibleColor(double r, double g, double b)
{
    m_flexibleColor[0] = static_cast<unsigned char>(r * 255);
    m_flexibleColor[1] = static_cast<unsigned char>(g * 255);
    m_flexibleColor[2] = static_cast<unsigned char>(b * 255);
    update();  // Use debounced update
}

void CenterlineVisualizer::setTangentColor(double r, double g, double b)
{
    m_tangentColor[0] = static_cast<unsigned char>(r * 255);
    m_tangentColor[1] = static_cast<unsigned char>(g * 255);
    m_tangentColor[2] = static_cast<unsigned char>(b * 255);
    update();  // Use debounced update
}

void CenterlineVisualizer::setSelectedColor(double r, double g, double b)
{
    m_selectedColor[0] = static_cast<unsigned char>(r * 255);
    m_selectedColor[1] = static_cast<unsigned char>(g * 255);
    m_selectedColor[2] = static_cast<unsigned char>(b * 255);
    update();  // Use debounced update
}

void CenterlineVisualizer::setPointSize(double size)
{
    m_pointSize = size;
    m_sphereSource->SetRadius(size);
    m_sphereSource->Modified();

    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void CenterlineVisualizer::setLineWidth(double width)
{
    m_lineWidth = width;
    m_segmentActor->GetProperty()->SetLineWidth(static_cast<float>(width));

    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}

// === Multi-selection methods ===

void CenterlineVisualizer::addToSelection(int index)
{
    if (index < 0 || isSelected(index)) {
        return;
    }

    m_selectedPoints.push_back(index);
    update();  // Use debounced update
}

void CenterlineVisualizer::removeFromSelection(int index)
{
    auto it = std::find(m_selectedPoints.begin(), m_selectedPoints.end(), index);
    if (it != m_selectedPoints.end()) {
        m_selectedPoints.erase(it);
        update();  // Use debounced update
    }
}

void CenterlineVisualizer::toggleSelection(int index)
{
    if (isSelected(index)) {
        removeFromSelection(index);
    } else {
        addToSelection(index);
    }
}

void CenterlineVisualizer::clearSelection()
{
    if (m_selectedPoints.empty() && m_selectedPointIndex < 0) {
        return;
    }

    m_selectedPoints.clear();
    m_selectedPointIndex = -1;
    update();  // Use debounced update
}

bool CenterlineVisualizer::isSelected(int index) const
{
    return std::find(m_selectedPoints.begin(), m_selectedPoints.end(), index) != m_selectedPoints.end();
}
