// src/viewer/SurfaceAnalysisOverlay.cpp
#include "viewer/SurfaceAnalysisOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkLine.h>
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
#include <limits>
#include <unordered_map>

namespace TubeCAD::AppShell {
namespace {

uint64_t computeCageTopoSignature(const SubDCore::SubDCage& cage) noexcept
{
    uint64_t h = 14695981039346656037ULL;
    auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ULL; };
    mix(static_cast<uint64_t>(cage.vertexCount()));
    mix(static_cast<uint64_t>(cage.faceCount()));
    for (const auto& f : cage.faces()) {
        mix(static_cast<uint64_t>(f.size()));
        for (int vi : f) mix(static_cast<uint64_t>(vi + 1));
    }
    mix(static_cast<uint64_t>(cage.edgeCreases().size()));
    uint64_t creaseAcc = 0;
    for (const auto& [ek, sh] : cage.edgeCreases()) {
        creaseAcc += ek * 1315423911ULL ^ static_cast<uint64_t>(std::llround(sh * 1000.0));
    }
    mix(creaseAcc);
    return h;
}

std::array<unsigned char, 3> heatmapLut5Band(double signedMm, double rangeMm) noexcept
{
    const double t = std::clamp((signedMm / std::max(0.05, rangeMm) + 1.0) * 0.5, 0.0, 1.0);
    static constexpr double kStops[5][3] = {
        {37.0, 99.0, 235.0}, {6.0, 182.0, 212.0}, {34.0, 197.0, 94.0},
        {245.0, 158.0, 11.0}, {239.0, 68.0, 68.0}
    };
    const double scaled = t * 4.0;
    const int i0 = std::clamp(static_cast<int>(std::floor(scaled)), 0, 3);
    const double f = scaled - static_cast<double>(i0);
    return {
        static_cast<unsigned char>(kStops[i0][0] + f * (kStops[i0 + 1][0] - kStops[i0][0])),
        static_cast<unsigned char>(kStops[i0][1] + f * (kStops[i0 + 1][1] - kStops[i0][1])),
        static_cast<unsigned char>(kStops[i0][2] + f * (kStops[i0 + 1][2] - kStops[i0][2]))
    };
}

std::array<double, 3> panelPastelColor(size_t idx) noexcept
{
    static constexpr double kColors[6][3] = {
        {0.22, 0.74, 0.97}, {0.20, 0.83, 0.60}, {0.96, 0.62, 0.04},
        {0.65, 0.55, 0.98}, {0.98, 0.44, 0.52}, {0.18, 0.83, 0.75}
    };
    const size_t k = idx % 6ULL;
    return {kColors[k][0], kColors[k][1], kColors[k][2]};
}

vtkSmartPointer<vtkPolyData> shapeToPolyData(const TopoDS_Shape& shape)
{
    auto pd = vtkSmartPointer<vtkPolyData>::New();
    if (shape.IsNull()) return pd;
    BRepMesh_IncrementalMesh mesher(shape, 0.6, Standard_False, 0.35, Standard_True);
    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto tris = vtkSmartPointer<vtkCellArray>::New();
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        TopLoc_Location loc;
        const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(TopoDS::Face(exp.Current()), loc);
        if (tri.IsNull() || tri->NbTriangles() == 0) continue;
        const gp_Trsf trsf = loc.Transformation();
        const vtkIdType base = pts->GetNumberOfPoints();
        for (int i = 1; i <= tri->NbNodes(); ++i) {
            const gp_Pnt p = tri->Node(i).Transformed(trsf);
            pts->InsertNextPoint(p.X(), p.Y(), p.Z());
        }
        for (int t = 1; t <= tri->NbTriangles(); ++t) {
            int n1 = 0, n2 = 0, n3 = 0;
            tri->Triangle(t).Get(n1, n2, n3);
            vtkIdType ids[3] = {base + n1 - 1, base + n2 - 1, base + n3 - 1};
            tris->InsertNextCell(3, ids);
        }
    }
    pd->SetPoints(pts);
    pd->SetPolys(tris);
    return pd;
}

vtkSmartPointer<vtkActor> makeMeshActor(vtkPolyData* pd, double r, double g, double b, double opacity,
                                        bool edgeVis, double er, double eg, double eb, vtkRenderer* ren)
{
    auto map = vtkSmartPointer<vtkPolyDataMapper>::New();
    map->SetInputData(pd);
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(map);
    actor->PickableOff();
    auto* prop = actor->GetProperty();
    prop->SetColor(r, g, b);
    prop->SetOpacity(opacity);
    if (edgeVis) { prop->EdgeVisibilityOn(); prop->SetEdgeColor(er, eg, eb); }
    ren->AddActor(actor);
    return actor;
}

} // namespace

SurfaceAnalysisOverlay::SurfaceAnalysisOverlay(VTKViewerWidget* vtkWidget) : m_vtkWidget(vtkWidget) {}
SurfaceAnalysisOverlay::~SurfaceAnalysisOverlay() { clearAll(); }

void SurfaceAnalysisOverlay::removeActor(vtkSmartPointer<vtkActor>& actor)
{
    if (actor && m_vtkWidget && m_vtkWidget->getRenderer()) m_vtkWidget->getRenderer()->RemoveActor(actor);
    actor = nullptr;
}

void SurfaceAnalysisOverlay::renderNow()
{
    if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
}

bool SurfaceAnalysisOverlay::ensureTessellator(const SubDCore::SubDCage& cage)
{
    if (cage.empty()) return false;
    const uint64_t topoHash = computeCageTopoSignature(cage);
    if (!m_tess.isInitialized() || m_cachedTopoHash != topoHash) {
        SubDCore::FastTessOptions opts;
        opts.samplesPerFaceAxis = 4;
        if (!m_tess.initialize(cage, opts)) return false;
        m_cachedTopoHash = topoHash;
        return true;
    }
    return m_tess.updatePositions(cage.vertices());
}

bool SurfaceAnalysisOverlay::uploadColoredSurfaceMesh(
    const SubDCore::FastTessMesh& mesh,
    const std::vector<std::array<unsigned char, 3>>& ptRgb,
    double opacity,
    bool renderImmediately)
{
    m_lastVertexColors = ptRgb;
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return false;
    const vtkIdType nPts = static_cast<vtkIdType>(mesh.positions.size());
    const vtkIdType nQuads = static_cast<vtkIdType>(mesh.quadIndices.size());
    const bool reuse = m_colorActor && m_colorPoints && m_colorScalars && m_colorPolyData &&
                       m_colorPoints->GetNumberOfPoints() == nPts && m_colorPolyData->GetNumberOfPolys() == nQuads;
    if (!reuse) {
        m_colorPoints = vtkSmartPointer<vtkPoints>::New();
        m_colorPoints->SetDataTypeToFloat();
        m_colorPoints->SetNumberOfPoints(nPts);
        auto cells = vtkSmartPointer<vtkCellArray>::New();
        cells->AllocateEstimate(nQuads, 4);
        for (vtkIdType qi = 0; qi < nQuads; ++qi) {
            const auto& q = mesh.quadIndices[static_cast<size_t>(qi)];
            vtkIdType ids[4] = {q[0], q[1], q[2], q[3]};
            cells->InsertNextCell(4, ids);
        }
        m_colorScalars = vtkSmartPointer<vtkUnsignedCharArray>::New();
        m_colorScalars->SetNumberOfComponents(3);
        m_colorScalars->SetNumberOfTuples(nPts);
        m_colorPolyData = vtkSmartPointer<vtkPolyData>::New();
        m_colorPolyData->SetPoints(m_colorPoints);
        m_colorPolyData->SetPolys(cells);
        m_colorPolyData->GetPointData()->SetScalars(m_colorScalars);
        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputData(m_colorPolyData);
        mapper->SetScalarModeToUsePointData();
        mapper->SetColorModeToDirectScalars();
        mapper->SetResolveCoincidentTopologyToPolygonOffset();
        mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2.0, -2.0);
        removeActor(m_colorActor);
        m_colorActor = vtkSmartPointer<vtkActor>::New();
        m_colorActor->SetMapper(mapper);
        m_colorActor->PickableOff();
        m_colorActor->GetProperty()->LightingOff();
        m_vtkWidget->getRenderer()->AddActor(m_colorActor);
    }
    for (vtkIdType i = 0; i < nPts; ++i) {
        const auto& p = mesh.positions[static_cast<size_t>(i)];
        m_colorPoints->SetPoint(i, p.x(), p.y(), p.z());
        m_colorScalars->SetTypedTuple(i, ptRgb[static_cast<size_t>(i)].data());
    }
    m_colorPoints->Modified();
    m_colorScalars->Modified();
    m_colorActor->GetProperty()->SetOpacity(opacity);
    m_colorActor->SetVisibility(1);
    if (renderImmediately) renderNow();
    return true;
}

bool SurfaceAnalysisOverlay::updateHeatmapOverlay(const SubDCore::SubDCage& cage,
                                                  const SubDCore::SignedDeviationMap& devMap,
                                                  double rangeMm)
{
    if (!ensureTessellator(cage)) return false;
    const auto t0 = std::chrono::steady_clock::now();
    const auto& mesh = m_tess.activeMesh();
    const size_t nPts = mesh.positions.size();
    std::vector<std::array<unsigned char, 3>> rgb(nPts, {34, 197, 94});
    const bool hasSamples = !devMap.perSampleSignedMm.empty() &&
                            devMap.samplePositions.size() == devMap.perSampleSignedMm.size();
    if (hasSamples && devMap.perSampleSignedMm.size() == nPts) {
        for (size_t i = 0; i < nPts; ++i) rgb[i] = heatmapLut5Band(devMap.perSampleSignedMm[i], rangeMm);
    } else if (hasSamples) {
        // Compute spatial cell hash over samplePositions for fast O(1) accurate lookup
        Eigen::Vector3d bbMin = devMap.samplePositions.front(), bbMax = bbMin;
        for (const auto& sp : devMap.samplePositions) { bbMin = bbMin.cwiseMin(sp); bbMax = bbMax.cwiseMax(sp); }
        const double cell = std::max(2.0, (bbMax - bbMin).norm() / 24.0);
        auto cellKey = [&](const Eigen::Vector3d& p) -> int64_t {
            const int64_t ix = static_cast<int64_t>(std::floor(p.x() / cell));
            const int64_t iy = static_cast<int64_t>(std::floor(p.y() / cell));
            const int64_t iz = static_cast<int64_t>(std::floor(p.z() / cell));
            return (ix * 73856093LL) ^ (iy * 19349663LL) ^ (iz * 83492791LL);
        };
        std::unordered_map<int64_t, std::vector<size_t>> grid;
        grid.reserve(devMap.samplePositions.size());
        for (size_t s = 0; s < devMap.samplePositions.size(); ++s) grid[cellKey(devMap.samplePositions[s])].push_back(s);
        for (size_t i = 0; i < nPts; ++i) {
            const Eigen::Vector3d& p = mesh.positions[i];
            double bestD2 = std::numeric_limits<double>::infinity(), signedVal = 0.0;
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dz = -1; dz <= 1; ++dz) {
                        const auto it = grid.find(cellKey(p + Eigen::Vector3d(dx * cell, dy * cell, dz * cell)));
                        if (it == grid.end()) continue;
                        for (size_t s : it->second) {
                            const double d2 = (devMap.samplePositions[s] - p).squaredNorm();
                            if (d2 < bestD2) { bestD2 = d2; signedVal = devMap.perSampleSignedMm[s]; }
                        }
                    }
            if (!std::isfinite(bestD2)) {
                for (size_t s = 0; s < devMap.samplePositions.size(); ++s) {
                    const double d2 = (devMap.samplePositions[s] - p).squaredNorm();
                    if (d2 < bestD2) { bestD2 = d2; signedVal = devMap.perSampleSignedMm[s]; }
                }
            }
            rgb[i] = heatmapLut5Band(signedVal, rangeMm);
        }
    }
    const bool uploaded = uploadColoredSurfaceMesh(mesh, rgb, 0.96, false);
    m_lastUpdateMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (uploaded) renderNow();
    return true;
}

bool SurfaceAnalysisOverlay::updateZebraOverlay(const SubDCore::SubDCage& cage,
                                                const Eigen::Vector3d& viewDir,
                                                int stripeCount,
                                                bool horizontal)
{
    if (!ensureTessellator(cage)) return false;
    const auto t0 = std::chrono::steady_clock::now();
    const auto& mesh = m_tess.activeMesh();
    const size_t nPts = mesh.positions.size();
    bool useCamPos = false;
    Eigen::Vector3d camPos = Eigen::Vector3d::Zero();
    Eigen::Vector3d v = viewDir;
    if (m_vtkWidget && m_vtkWidget->getRenderer() && m_vtkWidget->getRenderer()->GetActiveCamera()) {
        double pos[3] = {0.0, 0.0, 400.0};
        m_vtkWidget->getRenderer()->GetActiveCamera()->GetPosition(pos);
        camPos = Eigen::Vector3d(pos[0], pos[1], pos[2]);
        useCamPos = true;
    } else {
        const double vn = v.norm();
        v = (vn > 1e-9) ? Eigen::Vector3d(v / vn) : Eigen::Vector3d::UnitZ();
    }
    const double freq = static_cast<double>(std::clamp(stripeCount, 4, 64)) * 3.14159265358979323846;
    std::vector<std::array<unsigned char, 3>> rgb(nPts);
    for (size_t i = 0; i < nPts; ++i) {
        Eigen::Vector3d vi = v;
        if (useCamPos) {
            vi = camPos - mesh.positions[i];
            const double ln = vi.norm();
            vi = (ln > 1e-9) ? Eigen::Vector3d(vi / ln) : Eigen::Vector3d::UnitZ();
        }
        const Eigen::Vector3d& n = mesh.normals[i];
        const Eigen::Vector3d refl = (2.0 * n.dot(vi)) * n - vi;
        const unsigned char shade = (std::sin((horizontal ? refl.y() : refl.x()) * freq) >= 0.0) ? 244 : 22;
        rgb[i] = {shade, shade, shade};
    }
    const bool uploaded = uploadColoredSurfaceMesh(mesh, rgb, 0.98, false);
    m_lastUpdateMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (uploaded) renderNow();
    return true;
}

SubDCore::DraftAnalysisResult SurfaceAnalysisOverlay::updateDraftOverlay(
    const SubDCore::SubDCage& cage, const Eigen::Vector3d& pullDir, double minDraftDeg)
{
    SubDCore::DraftAnalysisResult res;
    if (!ensureTessellator(cage)) return res;
    const auto t0 = std::chrono::steady_clock::now();
    res = m_tess.computeDraftAngles(pullDir, minDraftDeg);
    if (!res.ok) return res;
    const auto& mesh = m_tess.activeMesh();
    const size_t nPts = mesh.positions.size();
    std::vector<std::array<unsigned char, 3>> rgb(nPts, {34, 197, 94});
    for (size_t i = 0; i < nPts && i < mesh.draftBands.size(); ++i) {
        if (mesh.draftBands[i] == SubDCore::DraftBand::UndercutRed) rgb[i] = {239, 68, 68};
        else if (mesh.draftBands[i] == SubDCore::DraftBand::MarginalYellow) rgb[i] = {245, 158, 11};
    }
    const bool uploaded = uploadColoredSurfaceMesh(mesh, rgb, 0.95, false);
    m_lastUpdateMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (uploaded) renderNow();
    return res;
}

bool SurfaceAnalysisOverlay::updateKeepOutGlow(const SubDCore::SubDCage& cage,
                                               const SubDCore::KeepOutQueryResult& query,
                                               double minClearanceMm)
{
    if (!ensureTessellator(cage)) return false;
    const auto t0 = std::chrono::steady_clock::now();
    const auto& mesh = m_tess.activeMesh();
    const size_t nPts = mesh.positions.size();
    const double minClr = std::max(0.5, minClearanceMm);
    std::vector<double> faceMinClr(cage.faceCount(), minClr + 5.0);
    for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
        double fm = minClr + 5.0;
        for (int vi : cage.faces()[fi]) {
            if (vi >= 0 && static_cast<size_t>(vi) < query.perVertexEffectiveClearanceMm.size()) {
                fm = std::min(fm, query.perVertexEffectiveClearanceMm[static_cast<size_t>(vi)]);
            }
        }
        faceMinClr[fi] = fm;
    }
    std::vector<std::array<unsigned char, 3>> rgb(nPts, m_darkTheme ? std::array<unsigned char, 3>{38, 148, 204}
                                                                    : std::array<unsigned char, 3>{56, 168, 224});
    for (size_t i = 0; i < nPts; ++i) {
        const int bfi = (i < mesh.sampleBaseFace.size()) ? mesh.sampleBaseFace[i] : -1;
        const double c = (bfi >= 0 && static_cast<size_t>(bfi) < faceMinClr.size()) ? faceMinClr[static_cast<size_t>(bfi)] : (minClr + 5.0);
        if (c <= 0.0) rgb[i] = {220, 38, 38};
        else if (c < minClr) rgb[i] = {249, 115, 22};
    }
    uploadColoredSurfaceMesh(mesh, rgb, 0.90);
    m_lastUpdateMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return true;
}

void SurfaceAnalysisOverlay::clearSurfaceColorOverlay()
{
    removeActor(m_colorActor);
    m_colorPolyData = nullptr; m_colorPoints = nullptr; m_colorScalars = nullptr;
    renderNow();
}

void SurfaceAnalysisOverlay::setWheelArchEnvelopes(const std::vector<SubDCore::WheelArchEnvelope>& envelopes)
{
    clearWheelArchEnvelopes();
    m_wheelArchCount = static_cast<int>(envelopes.size());
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    for (const auto& env : envelopes) {
        auto pts = vtkSmartPointer<vtkPoints>::New();
        for (const auto& v : env.mesh.vertices) pts->InsertNextPoint(v.x(), v.y(), v.z());
        auto tris = vtkSmartPointer<vtkCellArray>::New();
        for (const auto& f : env.mesh.triangles) { vtkIdType ids[3] = {f[0], f[1], f[2]}; tris->InsertNextCell(3, ids); }
        auto pd = vtkSmartPointer<vtkPolyData>::New();
        pd->SetPoints(pts); pd->SetPolys(tris);
        m_wheelArchActors.push_back(makeMeshActor(pd, 0.13, 0.83, 0.93, 0.16, true, 0.03, 0.57, 0.70, ren));
    }
    renderNow();
}

void SurfaceAnalysisOverlay::clearWheelArchEnvelopes()
{
    for (auto& a : m_wheelArchActors) removeActor(a);
    m_wheelArchActors.clear(); m_wheelArchCount = 0; renderNow();
}

vtkSmartPointer<vtkActor> SurfaceAnalysisOverlay::buildPointGlyphActor(
    const std::vector<Eigen::Vector3d>& pts, unsigned char r, unsigned char g, unsigned char b, float pointSize)
{
    if (pts.empty() || !m_vtkWidget || !m_vtkWidget->getRenderer()) return nullptr;
    auto vPts = vtkSmartPointer<vtkPoints>::New();
    for (const auto& p : pts) vPts->InsertNextPoint(p.x(), p.y(), p.z());
    auto pd = vtkSmartPointer<vtkPolyData>::New();
    pd->SetPoints(vPts);
    auto glyph = vtkSmartPointer<vtkVertexGlyphFilter>::New();
    glyph->SetInputData(pd); glyph->Update();
    auto map = vtkSmartPointer<vtkPolyDataMapper>::New();
    map->SetInputConnection(glyph->GetOutputPort());
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(map); actor->PickableOff();
    actor->GetProperty()->SetColor(r / 255.0, g / 255.0, b / 255.0);
    actor->GetProperty()->SetPointSize(pointSize);
    actor->GetProperty()->RenderPointsAsSpheresOn();
    m_vtkWidget->getRenderer()->AddActor(actor);
    return actor;
}

void SurfaceAnalysisOverlay::setClampedVertices(const SubDCore::SubDCage& cage, const std::vector<int>& clampedIndices)
{
    clearClampedVertices();
    std::vector<Eigen::Vector3d> pts;
    pts.reserve(clampedIndices.size());
    for (int vi : clampedIndices) {
        if (vi >= 0 && static_cast<size_t>(vi) < cage.vertexCount()) pts.push_back(cage.vertices()[static_cast<size_t>(vi)]);
    }
    m_clampedMarkerCount = pts.size();
    m_clampedActor = buildPointGlyphActor(pts, 220, 38, 38, 11.0f);
    renderNow();
}

void SurfaceAnalysisOverlay::clearClampedVertices() { removeActor(m_clampedActor); m_clampedMarkerCount = 0; renderNow(); }

void SurfaceAnalysisOverlay::focusCameraOnPoint(const Eigen::Vector3d& pt, double radiusMm)
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    vtkCamera* cam = m_vtkWidget->getRenderer()->GetActiveCamera();
    if (!cam) return;
    double pos[3], fp[3];
    cam->GetPosition(pos); cam->GetFocalPoint(fp);
    Eigen::Vector3d dir(pos[0] - fp[0], pos[1] - fp[1], pos[2] - fp[2]);
    if (dir.norm() < 1e-6) dir = Eigen::Vector3d(1.0, 1.0, 1.0);
    const Eigen::Vector3d newPos = pt + dir.normalized() * std::max(25.0, radiusMm * 2.5);
    cam->SetFocalPoint(pt.x(), pt.y(), pt.z());
    cam->SetPosition(newPos.x(), newPos.y(), newPos.z());
    m_vtkWidget->getRenderer()->ResetCameraClippingRange();
    renderNow();
}

void SurfaceAnalysisOverlay::setOpenEndpointMarkers(const std::vector<Eigen::Vector3d>& pts)
{
    clearOpenEndpointMarkers();
    m_openEndpointCount = pts.size();
    m_openEndActor = buildPointGlyphActor(pts, 249, 115, 22, 12.5f);
    renderNow();
}

void SurfaceAnalysisOverlay::clearOpenEndpointMarkers() { removeActor(m_openEndActor); m_openEndpointCount = 0; renderNow(); }

void SurfaceAnalysisOverlay::setDiagnosticErrorFaces(const SubDCore::SubDCage& cage, const std::vector<int>& badBaseFaces)
{
    clearDiagnosticErrorFaces();
    m_diagErrorFaceCount = badBaseFaces.size();
    if (badBaseFaces.empty() || cage.empty() || !m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    auto pts = vtkSmartPointer<vtkPoints>::New();
    for (const auto& v : cage.vertices()) pts->InsertNextPoint(v.x(), v.y(), v.z());
    auto cells = vtkSmartPointer<vtkCellArray>::New();
    for (int fi : badBaseFaces) {
        if (fi < 0 || static_cast<size_t>(fi) >= cage.faceCount()) continue;
        const auto& f = cage.faces()[static_cast<size_t>(fi)];
        if (f.size() < 3) continue;
        std::vector<vtkIdType> ids(f.begin(), f.end());
        cells->InsertNextCell(static_cast<vtkIdType>(ids.size()), ids.data());
    }
    auto pd = vtkSmartPointer<vtkPolyData>::New();
    pd->SetPoints(pts); pd->SetPolys(cells);
    m_diagErrorActor = makeMeshActor(pd, 0.94, 0.22, 0.22, 0.85, true, 1.0, 0.85, 0.0, m_vtkWidget->getRenderer());
    renderNow();
}

void SurfaceAnalysisOverlay::clearDiagnosticErrorFaces() { removeActor(m_diagErrorActor); m_diagErrorFaceCount = 0; renderNow(); }

void SurfaceAnalysisOverlay::setSplitPanelsShapes(const std::vector<SurfaceBRep::SplitPanelPiece>& panels,
                                                  uint64_t highlightedPanelUid)
{
    clearSplitPanelsShapes();
    m_panelCount = panels.size();
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    for (size_t i = 0; i < panels.size(); ++i) {
        const auto& p = panels[i];
        if (p.shape.IsNull()) continue;
        const auto col = panelPastelColor(i);
        const bool hi = (highlightedPanelUid > 0 && p.panelUid == highlightedPanelUid);
        auto pd = shapeToPolyData(p.shape);
        m_panelActors.push_back(makeMeshActor(pd, col[0], col[1], col[2], hi ? 1.0 : 0.86, true,
                                              hi ? 1.0 : 0.12, hi ? 0.90 : 0.20, hi ? 0.25 : 0.28, ren));
    }
    renderNow();
}

void SurfaceAnalysisOverlay::clearSplitPanelsShapes()
{
    for (auto& a : m_panelActors) removeActor(a);
    m_panelActors.clear(); m_panelCount = 0; renderNow();
}

void SurfaceAnalysisOverlay::setSplitStripPreview(const std::vector<std::vector<Eigen::Vector3d>>& polylines)
{
    clearSplitStripPreview();
    if (polylines.empty() || !m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    for (const auto& poly : polylines) {
        if (poly.size() < 2) continue;
        const vtkIdType start = pts->GetNumberOfPoints();
        for (const auto& p : poly) pts->InsertNextPoint(p.x(), p.y(), p.z());
        for (size_t i = 0; i + 1 < poly.size(); ++i) {
            auto ln = vtkSmartPointer<vtkLine>::New();
            ln->GetPointIds()->SetId(0, start + static_cast<vtkIdType>(i));
            ln->GetPointIds()->SetId(1, start + static_cast<vtkIdType>(i + 1));
            lines->InsertNextCell(ln);
        }
    }
    auto pd = vtkSmartPointer<vtkPolyData>::New();
    pd->SetPoints(pts); pd->SetLines(lines);
    m_stripPreviewActor = makeMeshActor(pd, 0.98, 0.45, 0.09, 1.0, false, 0.0, 0.0, 0.0, m_vtkWidget->getRenderer());
    m_stripPreviewActor->GetProperty()->SetLineWidth(2.6f);
    renderNow();
}

void SurfaceAnalysisOverlay::clearSplitStripPreview() { removeActor(m_stripPreviewActor); renderNow(); }
void SurfaceAnalysisOverlay::setDarkTheme(bool darkSky) { m_darkTheme = darkSky; }

void SurfaceAnalysisOverlay::clearAll()
{
    clearSurfaceColorOverlay(); clearWheelArchEnvelopes(); clearClampedVertices();
    clearOpenEndpointMarkers(); clearDiagnosticErrorFaces(); clearSplitPanelsShapes(); clearSplitStripPreview();
}

} // namespace TubeCAD::AppShell
