// src/viewer/Surface3DCurveOverlay.cpp
#include "viewer/Surface3DCurveOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GCPnts_UniformDeflection.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkPolyLine.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkVertexGlyphFilter.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::AppShell {
namespace {

double pointSegmentDistToRayMm(const Eigen::Vector3d& rayO, const Eigen::Vector3d& rayD,
                               const Eigen::Vector3d& p0, const Eigen::Vector3d& p1)
{
    const Eigen::Vector3d u = p1 - p0;
    const double segLen2 = u.squaredNorm();
    if (segLen2 <= 1e-12) {
        const double t = std::max(0.0, (p0 - rayO).dot(rayD));
        return ((rayO + rayD * t) - p0).norm();
    }
    const Eigen::Vector3d w0 = rayO - p0;
    const double a = rayD.squaredNorm();
    const double b = rayD.dot(u);
    const double c = segLen2;
    const double d = rayD.dot(w0);
    const double e = u.dot(w0);
    const double denom = a * c - b * b;
    double sc = 0.0, tc = 0.0;
    if (denom > 1e-12) {
        sc = std::max(0.0, (b * e - c * d) / denom);
        tc = std::clamp((a * e - b * d) / denom, 0.0, 1.0);
        sc = std::max(0.0, ((p0 + u * tc) - rayO).dot(rayD) / std::max(a, 1e-12));
    } else {
        tc = std::clamp(e / c, 0.0, 1.0);
        sc = std::max(0.0, ((p0 + u * tc) - rayO).dot(rayD) / std::max(a, 1e-12));
    }
    return ((rayO + rayD * sc) - (p0 + u * tc)).norm();
}

} // namespace

Surface3DCurveOverlay::Surface3DCurveOverlay(VTKViewerWidget* vtkWidget)
    : m_vtkWidget(vtkWidget)
{}

Surface3DCurveOverlay::~Surface3DCurveOverlay()
{
    clearAll();
}

std::vector<std::vector<Eigen::Vector3d>> Surface3DCurveOverlay::sampleWirePolylines(const TopoDS_Wire& wire)
{
    std::vector<std::vector<Eigen::Vector3d>> out;
    if (wire.IsNull()) return out;
    try {
        for (BRepTools_WireExplorer we(wire); we.More(); we.Next()) {
            const TopoDS_Edge edge = we.Current();
            if (edge.IsNull()) continue;
            BRepAdaptor_Curve crv(edge);
            const double u0 = crv.FirstParameter();
            const double u1 = crv.LastParameter();
            if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) < 1e-12) continue;

            std::vector<Eigen::Vector3d> poly;
            GCPnts_UniformDeflection disc(crv, 0.05, u0, u1, Standard_True);
            if (disc.IsDone() && disc.NbPoints() >= 2) {
                poly.reserve(static_cast<size_t>(disc.NbPoints()));
                for (int i = 1; i <= disc.NbPoints(); ++i) {
                    const gp_Pnt p = disc.Value(i);
                    poly.emplace_back(p.X(), p.Y(), p.Z());
                }
            } else {
                constexpr int kFallbackSegs = 24;
                poly.reserve(kFallbackSegs + 1);
                for (int i = 0; i <= kFallbackSegs; ++i) {
                    const double u = u0 + (u1 - u0) * (static_cast<double>(i) / kFallbackSegs);
                    const gp_Pnt p = crv.Value(u);
                    poly.emplace_back(p.X(), p.Y(), p.Z());
                }
            }
            if (poly.size() >= 2ULL) out.push_back(std::move(poly));
        }
    } catch (const Standard_Failure&) {
    }
    return out;
}

bool Surface3DCurveOverlay::upsertCurveFeature(const TubeCAD::Model::SubD3DCurveFeature& feature)
{
    if (!feature.isValid() || feature.wire().IsNull()) {
        removeCurve(feature.id());
        return false;
    }
    return upsertCurveWire(feature.id(), feature.wire(), feature.sharpCornerPoints3D(), feature.capturePathEdgeRefs());
}

bool Surface3DCurveOverlay::upsertCurveWire(int featureId,
                                            const TopoDS_Wire& wire,
                                            const std::vector<Eigen::Vector3d>& sharpCorners,
                                            const std::vector<TubeCAD::Model::TopoRef>& pathEdgeRefs)
{
    auto polylines = sampleWirePolylines(wire);
    if (polylines.empty()) return false;

    auto it = m_entries.find(featureId);
    if (it != m_entries.end()) detachEntryActors(it->second);

    CurveEntry& entry = m_entries[featureId];
    entry.featureId = featureId;
    entry.polylines = std::move(polylines);
    entry.sharpCorners = sharpCorners;
    entry.pathEdgeRefs = pathEdgeRefs;
    rebuildActors(entry);
    renderNow();
    return true;
}

void Surface3DCurveOverlay::removeCurve(int featureId)
{
    auto it = m_entries.find(featureId);
    if (it == m_entries.end()) return;
    detachEntryActors(it->second);
    m_entries.erase(it);
    if (m_highlightedId == featureId) m_highlightedId = -1;
    renderNow();
}

void Surface3DCurveOverlay::setHighlightedCurve(int featureId)
{
    if (m_highlightedId == featureId) return;
    m_highlightedId = featureId;
    for (auto& [id, entry] : m_entries) updateActorStyle(entry);
    renderNow();
}

void Surface3DCurveOverlay::setDarkTheme(bool darkSky)
{
    m_darkTheme = darkSky;
    for (auto& [id, entry] : m_entries) updateActorStyle(entry);
    renderNow();
}

void Surface3DCurveOverlay::setVisible(bool visible)
{
    m_visible = visible;
    for (auto& [id, entry] : m_entries) {
        if (entry.lineActor) entry.lineActor->SetVisibility(visible ? 1 : 0);
        if (entry.cornerActor) entry.cornerActor->SetVisibility(visible ? 1 : 0);
    }
    renderNow();
}

void Surface3DCurveOverlay::clearAll()
{
    for (auto& [id, entry] : m_entries) detachEntryActors(entry);
    m_entries.clear();
    m_highlightedId = -1;
    renderNow();
}

bool Surface3DCurveOverlay::pickNearestCurve(const Eigen::Vector3d& rayOrigin,
                                             const Eigen::Vector3d& rayDir,
                                             double maxRayDistMm,
                                             int& outFeatureId,
                                             std::vector<TubeCAD::Model::TopoRef>* outPathEdgeRefs) const
{
    if (!m_visible || m_entries.empty()) return false;
    const double dLen = rayDir.norm();
    if (!std::isfinite(dLen) || dLen <= 1e-12) return false;
    const Eigen::Vector3d unitDir = rayDir / dLen;

    double bestDist = maxRayDistMm;
    const CurveEntry* bestEntry = nullptr;
    for (const auto& [id, entry] : m_entries) {
        for (const auto& poly : entry.polylines) {
            for (size_t i = 0; i + 1 < poly.size(); ++i) {
                const double dist = pointSegmentDistToRayMm(rayOrigin, unitDir, poly[i], poly[i + 1]);
                if (dist <= bestDist) {
                    bestDist = dist;
                    bestEntry = &entry;
                }
            }
        }
    }
    if (!bestEntry) return false;
    outFeatureId = bestEntry->featureId;
    if (outPathEdgeRefs) *outPathEdgeRefs = bestEntry->pathEdgeRefs;
    return true;
}

size_t Surface3DCurveOverlay::totalSamplePointCount() const noexcept
{
    size_t total = 0;
    for (const auto& [id, e] : m_entries) {
        for (const auto& poly : e.polylines) total += poly.size();
    }
    return total;
}

size_t Surface3DCurveOverlay::sharpCornerCount() const noexcept
{
    size_t total = 0;
    for (const auto& [id, e] : m_entries) total += e.sharpCorners.size();
    return total;
}

std::array<unsigned char, 3> Surface3DCurveOverlay::activeLineColorRgb() const noexcept
{
    return m_darkTheme ? std::array<unsigned char, 3>{34, 211, 238}   // #22D3EE Dark Sky
                       : std::array<unsigned char, 3>{6, 182, 212};   // #06B6D4 Photo Booth
}

void Surface3DCurveOverlay::rebuildActors(CurveEntry& entry)
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    auto* ren = m_vtkWidget->getRenderer();

    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    for (const auto& poly : entry.polylines) {
        auto pl = vtkSmartPointer<vtkPolyLine>::New();
        pl->GetPointIds()->SetNumberOfIds(static_cast<vtkIdType>(poly.size()));
        for (size_t i = 0; i < poly.size(); ++i) {
            const vtkIdType pid = pts->InsertNextPoint(poly[i].x(), poly[i].y(), poly[i].z());
            pl->GetPointIds()->SetId(static_cast<vtkIdType>(i), pid);
        }
        lines->InsertNextCell(pl);
    }
    auto pd = vtkSmartPointer<vtkPolyData>::New();
    pd->SetPoints(pts);
    pd->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(pd);
    entry.lineActor = vtkSmartPointer<vtkActor>::New();
    entry.lineActor->SetMapper(mapper);
    entry.lineActor->PickableOn();
    entry.lineActor->SetVisibility(m_visible ? 1 : 0);
    ren->AddActor(entry.lineActor);

    if (!entry.sharpCorners.empty()) {
        auto cPts = vtkSmartPointer<vtkPoints>::New();
        for (const auto& p : entry.sharpCorners) cPts->InsertNextPoint(p.x(), p.y(), p.z());
        auto cPd = vtkSmartPointer<vtkPolyData>::New();
        cPd->SetPoints(cPts);
        auto glyph = vtkSmartPointer<vtkVertexGlyphFilter>::New();
        glyph->SetInputData(cPd);
        glyph->Update();
        auto cMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        cMapper->SetInputConnection(glyph->GetOutputPort());
        entry.cornerActor = vtkSmartPointer<vtkActor>::New();
        entry.cornerActor->SetMapper(cMapper);
        entry.cornerActor->PickableOff();
        entry.cornerActor->SetVisibility(m_visible ? 1 : 0);
        ren->AddActor(entry.cornerActor);
    }

    updateActorStyle(entry);
}

void Surface3DCurveOverlay::updateActorStyle(CurveEntry& entry)
{
    const bool isHi = (entry.featureId == m_highlightedId);
    const auto rgb = activeLineColorRgb();
    if (entry.lineActor) {
        auto* prop = entry.lineActor->GetProperty();
        if (isHi) prop->SetColor(0.220, 0.741, 0.973); // #38BDF8 highlighted
        else prop->SetColor(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0);
        prop->SetLineWidth(isHi ? 3.5f : lineWidthPx());
        prop->LightingOff();
    }
    if (entry.cornerActor) {
        auto* prop = entry.cornerActor->GetProperty();
        if (m_darkTheme) prop->SetColor(0.984, 0.749, 0.141); // #FBBF24
        else prop->SetColor(0.961, 0.620, 0.043);             // #F59E0B
        prop->SetPointSize(8.0f);
        prop->RenderPointsAsSpheresOn();
        prop->LightingOff();
    }
}

void Surface3DCurveOverlay::detachEntryActors(CurveEntry& entry)
{
    if (m_vtkWidget && m_vtkWidget->getRenderer()) {
        if (entry.lineActor) m_vtkWidget->getRenderer()->RemoveActor(entry.lineActor);
        if (entry.cornerActor) m_vtkWidget->getRenderer()->RemoveActor(entry.cornerActor);
    }
    entry.lineActor = nullptr;
    entry.cornerActor = nullptr;
}

void Surface3DCurveOverlay::renderNow()
{
    if (m_vtkWidget && m_vtkWidget->renderWindow()) {
        m_vtkWidget->renderWindow()->Render();
    }
}

} // namespace TubeCAD::AppShell
