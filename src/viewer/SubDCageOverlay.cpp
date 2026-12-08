// src/viewer/SubDCageOverlay.cpp
#include "viewer/SubDCageOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <Eigen/Geometry>

#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkFloatArray.h>
#include <vtkLine.h>
#include <vtkPlaneSource.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkUnsignedCharArray.h>
#include <vtkVertexGlyphFilter.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_set>

namespace TubeCAD::AppShell {

namespace {

void creaseColorRgb(double sharpness, unsigned char outRgb[3], bool darkTheme) noexcept
{
    if (sharpness >= 9.0) { // 100% hard crease: Red
        outRgb[0] = 239; outRgb[1] = 68; outRgb[2] = 68;
    } else if (sharpness >= 4.5) { // 60% crease: Amber
        outRgb[0] = 245; outRgb[1] = 158; outRgb[2] = 11;
    } else if (sharpness >= 1.0) { // 30% semi-sharp: Emerald-Teal
        outRgb[0] = 16; outRgb[1] = 185; outRgb[2] = 129;
    } else {
        if (darkTheme) { outRgb[0] = 148; outRgb[1] = 163; outRgb[2] = 184; }
        else { outRgb[0] = 51; outRgb[1] = 65; outRgb[2] = 85; }
    }
}

} // namespace

SubDCageOverlay::SubDCageOverlay(VTKViewerWidget* vtkWidget)
    : m_vtkWidget(vtkWidget)
{
}

SubDCageOverlay::~SubDCageOverlay()
{
    removeAllActors();
}

void SubDCageOverlay::removeAllActors()
{
    if (m_vtkWidget && m_vtkWidget->getRenderer()) {
        vtkRenderer* ren = m_vtkWidget->getRenderer();
        if (m_surfActor) ren->RemoveActor(m_surfActor);
        if (m_wireActor) ren->RemoveActor(m_wireActor);
        if (m_vertMarkerActor) ren->RemoveActor(m_vertMarkerActor);
        if (m_symPlaneActor) ren->RemoveActor(m_symPlaneActor);
    }
    m_surfActor = nullptr;
    m_wireActor = nullptr;
    m_vertMarkerActor = nullptr;
    m_symPlaneActor = nullptr;
}

void SubDCageOverlay::renderNow()
{
    if (m_vtkWidget && m_vtkWidget->renderWindow()) {
        m_vtkWidget->renderWindow()->Render();
    }
}

bool SubDCageOverlay::setCage(const SubDCore::SubDCage& cage)
{
    if (cage.empty()) {
        clear();
        return false;
    }
    const auto t0 = std::chrono::steady_clock::now();
    SubDCore::FastTessOptions opts;
    opts.samplesPerFaceAxis = 4;
    if (!m_tess.initialize(cage, opts)) {
        return false;
    }
    m_tess.setDisplayMode(m_displayMode, cage.vertices());
    m_visible = true;
    rebuildSurfacePipeline();
    applySurfaceCellColors(cage);
    rebuildControlWireAndMarkers(cage);
    const auto t1 = std::chrono::steady_clock::now();
    m_lastUpdateMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    renderNow();
    return true;
}

bool SubDCageOverlay::updateControlPositions(const SubDCore::SubDCage& cage,
                                             const std::vector<Eigen::Vector3d>* prevVertices,
                                             const std::vector<int>& movedVertices)
{
    if (cage.empty()) return false;
    if (!m_tess.isInitialized() || m_tess.controlVertexCount() != cage.vertexCount()) {
        return setCage(cage);
    }
    const auto t0 = std::chrono::steady_clock::now();
    if (!m_tess.updatePositions(cage.vertices())) {
        return false;
    }
    if (prevVertices && prevVertices->size() == cage.vertexCount()) {
        const auto fold = SubDCore::SubDTopologyOps::checkOneRingFold(cage, *prevVertices, movedVertices);
        m_invalidFaces.clear();
        for (int fi : fold.invalidFaceIndices) m_invalidFaces.insert(fi);
    }
    updateSurfaceBuffersInPlace(cage);
    rebuildControlWireAndMarkers(cage);
    const auto t1 = std::chrono::steady_clock::now();
    m_lastUpdateMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    renderNow();
    return true;
}

bool SubDCageOverlay::setDisplayMode(SubDCore::FastTessDisplayMode mode, const SubDCore::SubDCage& cage)
{
    m_displayMode = mode;
    if (cage.empty()) return false;
    if (!m_tess.isInitialized() || m_tess.controlVertexCount() != cage.vertexCount()) {
        return setCage(cage);
    }
    const auto t0 = std::chrono::steady_clock::now();
    if (!m_tess.setDisplayMode(mode, cage.vertices())) return false;
    rebuildSurfacePipeline();
    applySurfaceCellColors(cage);
    const auto t1 = std::chrono::steady_clock::now();
    m_lastUpdateMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    renderNow();
    return true;
}

void SubDCageOverlay::setSelection(const std::vector<int>& verts,
                                   const std::vector<SubDCore::EdgePair>& edges,
                                   const std::vector<int>& faces)
{
    m_selVerts.clear();
    m_selEdges.clear();
    m_selFaces.clear();
    for (int v : verts) m_selVerts.insert(v);
    for (const auto& e : edges) m_selEdges.insert(SubDCore::SubDCage::makeEdgeKey(e.first, e.second));
    for (int f : faces) m_selFaces.insert(f);
}

void SubDCageOverlay::setInvalidFaceIndices(const std::vector<int>& invalidFaces)
{
    m_invalidFaces.clear();
    for (int fi : invalidFaces) m_invalidFaces.insert(fi);
}

void SubDCageOverlay::setSymmetryPlane(const std::optional<SubDCore::SymmetryPlaneSpec>& spec,
                                       const Eigen::Vector3d& bboxCenter,
                                       double halfExtentMm)
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    if (m_symPlaneActor) {
        m_vtkWidget->getRenderer()->RemoveActor(m_symPlaneActor);
        m_symPlaneActor = nullptr;
    }
    if (!spec.has_value()) {
        renderNow();
        return;
    }
    const Eigen::Vector3d n = SubDCore::SubDSymmetryOps::unitNormal(*spec);
    const Eigen::Vector3d c = SubDCore::SubDSymmetryOps::projectOntoPlane(bboxCenter, *spec);
    const Eigen::Vector3d ref = (std::abs(n.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitY();
    const Eigen::Vector3d u = ref.cross(n).normalized() * halfExtentMm;
    const Eigen::Vector3d v = n.cross(u).normalized() * halfExtentMm;
    const Eigen::Vector3d p0 = c - u - v;
    const Eigen::Vector3d p1 = c + u - v;
    const Eigen::Vector3d p2 = c - u + v;

    auto ps = vtkSmartPointer<vtkPlaneSource>::New();
    ps->SetOrigin(p0.x(), p0.y(), p0.z());
    ps->SetPoint1(p1.x(), p1.y(), p1.z());
    ps->SetPoint2(p2.x(), p2.y(), p2.z());
    ps->Update();

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(ps->GetOutputPort());
    m_symPlaneActor = vtkSmartPointer<vtkActor>::New();
    m_symPlaneActor->SetMapper(mapper);
    m_symPlaneActor->PickableOff();
    m_symPlaneActor->GetProperty()->SetColor(0.05, 0.58, 0.53);
    m_symPlaneActor->GetProperty()->SetOpacity(0.14);
    m_symPlaneActor->GetProperty()->EdgeVisibilityOn();
    m_symPlaneActor->GetProperty()->SetEdgeColor(0.08, 0.72, 0.65);
    m_vtkWidget->getRenderer()->AddActor(m_symPlaneActor);
    renderNow();
}

void SubDCageOverlay::setScanPushBack(bool enabled)
{
    m_scanPushBack = enabled;
    if (!m_vtkWidget) return;
    if (vtkActor* mesh = m_vtkWidget->meshActor()) {
        mesh->GetProperty()->SetOpacity(enabled ? 0.52 : 1.0);
        if (auto* map = mesh->GetMapper()) {
            map->SetResolveCoincidentTopologyToPolygonOffset();
            map->SetRelativeCoincidentTopologyPolygonOffsetParameters(enabled ? 2.0 : 0.0, enabled ? 2.0 : 0.0);
        }
    }
    renderNow();
}

void SubDCageOverlay::setDarkTheme(bool darkSky)
{
    m_darkTheme = darkSky;
}

void SubDCageOverlay::setVisible(bool visible)
{
    m_visible = visible;
    if (m_surfActor) m_surfActor->SetVisibility(visible ? 1 : 0);
    if (m_wireActor) m_wireActor->SetVisibility(visible ? 1 : 0);
    if (m_vertMarkerActor) m_vertMarkerActor->SetVisibility(visible ? 1 : 0);
    if (m_symPlaneActor) m_symPlaneActor->SetVisibility(visible ? 1 : 0);
    renderNow();
}

void SubDCageOverlay::clear()
{
    m_visible = false;
    m_selVerts.clear();
    m_selEdges.clear();
    m_selFaces.clear();
    m_invalidFaces.clear();
    removeAllActors();
    setScanPushBack(false);
    renderNow();
}

void SubDCageOverlay::rebuildSurfacePipeline()
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    const auto& mesh = m_tess.activeMesh();
    const vtkIdType nPts = static_cast<vtkIdType>(mesh.positions.size());
    const vtkIdType nQuads = static_cast<vtkIdType>(mesh.quadIndices.size());

    m_surfPoints = vtkSmartPointer<vtkPoints>::New();
    m_surfPoints->SetDataTypeToFloat();
    m_surfPoints->SetNumberOfPoints(nPts);

    m_surfNormals = vtkSmartPointer<vtkFloatArray>::New();
    m_surfNormals->SetNumberOfComponents(3);
    m_surfNormals->SetNumberOfTuples(nPts);

    for (vtkIdType i = 0; i < nPts; ++i) {
        const auto& p = mesh.positions[static_cast<size_t>(i)];
        m_surfPoints->SetPoint(i, p.x(), p.y(), p.z());
        const auto& n = mesh.normals[static_cast<size_t>(i)];
        m_surfNormals->SetTuple3(i, static_cast<float>(n.x()), static_cast<float>(n.y()), static_cast<float>(n.z()));
    }

    auto cells = vtkSmartPointer<vtkCellArray>::New();
    cells->AllocateEstimate(nQuads, 4);
    for (vtkIdType qi = 0; qi < nQuads; ++qi) {
        const auto& q = mesh.quadIndices[static_cast<size_t>(qi)];
        vtkIdType ids[4] = {q[0], q[1], q[2], q[3]};
        cells->InsertNextCell(4, ids);
    }

    m_surfCellColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    m_surfCellColors->SetNumberOfComponents(3);
    m_surfCellColors->SetNumberOfTuples(nQuads);

    m_surfPolyData = vtkSmartPointer<vtkPolyData>::New();
    m_surfPolyData->SetPoints(m_surfPoints);
    m_surfPolyData->SetPolys(cells);
    m_surfPolyData->GetPointData()->SetNormals(m_surfNormals);
    m_surfPolyData->GetCellData()->SetScalars(m_surfCellColors);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(m_surfPolyData);
    mapper->SetScalarModeToUseCellData();
    mapper->SetColorModeToDirectScalars();

    if (m_surfActor) m_vtkWidget->getRenderer()->RemoveActor(m_surfActor);
    m_surfActor = vtkSmartPointer<vtkActor>::New();
    m_surfActor->SetMapper(mapper);
    m_surfActor->PickableOff();
    m_surfActor->GetProperty()->SetOpacity(0.88);
    m_surfActor->GetProperty()->SetSpecular(0.25);
    m_surfActor->GetProperty()->SetSpecularPower(24.0);
    m_surfActor->GetProperty()->SetEdgeVisibility(m_displayMode == SubDCore::FastTessDisplayMode::BoxCage ? 1 : 0);
    m_surfActor->GetProperty()->SetEdgeColor(0.08, 0.25, 0.38);
    m_surfActor->SetVisibility(m_visible ? 1 : 0);
    m_vtkWidget->getRenderer()->AddActor(m_surfActor);
}

void SubDCageOverlay::updateSurfaceBuffersInPlace(const SubDCore::SubDCage& cage)
{
    if (!m_surfPoints || !m_surfNormals || !m_surfPolyData) {
        rebuildSurfacePipeline();
        applySurfaceCellColors(cage);
        return;
    }
    const auto& mesh = m_tess.activeMesh();
    const vtkIdType nPts = static_cast<vtkIdType>(mesh.positions.size());
    if (m_surfPoints->GetNumberOfPoints() != nPts) {
        rebuildSurfacePipeline();
        applySurfaceCellColors(cage);
        return;
    }
    for (vtkIdType i = 0; i < nPts; ++i) {
        const auto& p = mesh.positions[static_cast<size_t>(i)];
        m_surfPoints->SetPoint(i, p.x(), p.y(), p.z());
        const auto& n = mesh.normals[static_cast<size_t>(i)];
        m_surfNormals->SetTuple3(i, static_cast<float>(n.x()), static_cast<float>(n.y()), static_cast<float>(n.z()));
    }
    m_surfPoints->Modified();
    m_surfNormals->Modified();
    applySurfaceCellColors(cage);
}

void SubDCageOverlay::applySurfaceCellColors(const SubDCore::SubDCage& cage)
{
    if (!m_surfCellColors) return;
    const auto& mesh = m_tess.activeMesh();
    const vtkIdType nQuads = static_cast<vtkIdType>(mesh.quadIndices.size());
    if (m_surfCellColors->GetNumberOfTuples() != nQuads) return;

    for (vtkIdType qi = 0; qi < nQuads; ++qi) {
        const int baseFi = (static_cast<size_t>(qi) < mesh.displayQuadBaseFace.size())
            ? mesh.displayQuadBaseFace[static_cast<size_t>(qi)] : -1;
        unsigned char rgb[3] = {56, 168, 224}; // Default smooth Sub-D cerulean
        if (m_darkTheme) { rgb[0] = 38; rgb[1] = 148; rgb[2] = 204; }

        if (baseFi >= 0 && m_invalidFaces.count(baseFi) > 0) {
            rgb[0] = 239; rgb[1] = 68; rgb[2] = 68; // Bright RED 1-ring fold / self-intersect!
        } else if (baseFi >= 0 && m_selFaces.count(baseFi) > 0) {
            rgb[0] = 245; rgb[1] = 158; rgb[2] = 11; // Selected Amber
        } else if (baseFi >= 0 && static_cast<size_t>(baseFi) < cage.faceBoundaryGroups().size()) {
            const int reg = SubDCore::SubDCage::unpackUserRegion(cage.faceBoundaryGroups()[static_cast<size_t>(baseFi)]);
            if (reg == SubDCore::SubDCage::kRegionFlatPad) {
                rgb[0] = 34; rgb[1] = 211; rgb[2] = 238; // SubDFlatPad Cyan
            } else if (reg == SubDCore::SubDCage::kRegionFlange) {
                rgb[0] = 251; rgb[1] = 146; rgb[2] = 60; // SubDFlange Warm Amber
            }
        }
        m_surfCellColors->SetTypedTuple(qi, rgb);
    }
    m_surfCellColors->Modified();
}

void SubDCageOverlay::rebuildControlWireAndMarkers(const SubDCore::SubDCage& cage)
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    if (m_wireActor) { ren->RemoveActor(m_wireActor); m_wireActor = nullptr; }
    if (m_vertMarkerActor) { ren->RemoveActor(m_vertMarkerActor); m_vertMarkerActor = nullptr; }

    // 1. Control Cage Wireframe with Crease Color Spectrum
    auto pts = vtkSmartPointer<vtkPoints>::New();
    for (const auto& v : cage.vertices()) pts->InsertNextPoint(v.x(), v.y(), v.z());
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    auto lineColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    lineColors->SetNumberOfComponents(3);

    std::unordered_set<uint64_t> seenEdges;
    for (const auto& f : cage.faces()) {
        const int n = static_cast<int>(f.size());
        for (int i = 0; i < n; ++i) {
            const int a = f[static_cast<size_t>(i)];
            const int b = f[static_cast<size_t>((i + 1) % n)];
            const uint64_t ek = SubDCore::SubDCage::makeEdgeKey(a, b);
            if (!seenEdges.insert(ek).second) continue;
            auto ln = vtkSmartPointer<vtkLine>::New();
            ln->GetPointIds()->SetId(0, a);
            ln->GetPointIds()->SetId(1, b);
            lines->InsertNextCell(ln);
            unsigned char rgb[3] = {51, 65, 85};
            if (m_selEdges.count(ek) > 0) {
                rgb[0] = 245; rgb[1] = 158; rgb[2] = 11;
            } else {
                creaseColorRgb(cage.edgeCrease(a, b), rgb, m_darkTheme);
            }
            lineColors->InsertNextTypedTuple(rgb);
        }
    }

    auto wirePd = vtkSmartPointer<vtkPolyData>::New();
    wirePd->SetPoints(pts);
    wirePd->SetLines(lines);
    wirePd->GetCellData()->SetScalars(lineColors);
    auto wireMap = vtkSmartPointer<vtkPolyDataMapper>::New();
    wireMap->SetInputData(wirePd);
    wireMap->SetScalarModeToUseCellData();
    wireMap->SetColorModeToDirectScalars();

    m_wireActor = vtkSmartPointer<vtkActor>::New();
    m_wireActor->SetMapper(wireMap);
    m_wireActor->PickableOff();
    m_wireActor->GetProperty()->SetLineWidth(1.8f);
    m_wireActor->SetVisibility(m_visible ? 1 : 0);
    ren->AddActor(m_wireActor);

    // 2. Vertex Markers: Pin (Purple), Free-Pull (Cyan), Selected (Amber)
    auto vPts = vtkSmartPointer<vtkPoints>::New();
    auto vColors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    vColors->SetNumberOfComponents(3);
    for (int vi = 0; vi < static_cast<int>(cage.vertexCount()); ++vi) {
        const bool isSel = m_selVerts.count(vi) > 0;
        const bool isPin = cage.isVertexPinned(vi);
        const bool isFree = cage.isVertexFreePull(vi);
        if (!isSel && !isPin && !isFree) continue;
        const auto& p = cage.vertices()[static_cast<size_t>(vi)];
        vPts->InsertNextPoint(p.x(), p.y(), p.z());
        unsigned char rgb[3] = {245, 158, 11};
        if (isSel) { rgb[0] = 245; rgb[1] = 158; rgb[2] = 11; }
        else if (isPin) { rgb[0] = 168; rgb[1] = 85; rgb[2] = 247; }      // Purple Pin
        else if (isFree) { rgb[0] = 34; rgb[1] = 211; rgb[2] = 238; }    // Cyan Free-Pull
        vColors->InsertNextTypedTuple(rgb);
    }
    if (vPts->GetNumberOfPoints() > 0) {
        auto mPd = vtkSmartPointer<vtkPolyData>::New();
        mPd->SetPoints(vPts);
        mPd->GetPointData()->SetScalars(vColors);
        auto glyph = vtkSmartPointer<vtkVertexGlyphFilter>::New();
        glyph->SetInputData(mPd);
        glyph->Update();
        auto mMap = vtkSmartPointer<vtkPolyDataMapper>::New();
        mMap->SetInputConnection(glyph->GetOutputPort());
        mMap->SetColorModeToDirectScalars();
        m_vertMarkerActor = vtkSmartPointer<vtkActor>::New();
        m_vertMarkerActor->SetMapper(mMap);
        m_vertMarkerActor->PickableOff();
        m_vertMarkerActor->GetProperty()->SetPointSize(8.5f);
        m_vertMarkerActor->GetProperty()->RenderPointsAsSpheresOn();
        m_vertMarkerActor->SetVisibility(m_visible ? 1 : 0);
        ren->AddActor(m_vertMarkerActor);
    }
}

} // namespace TubeCAD::AppShell
