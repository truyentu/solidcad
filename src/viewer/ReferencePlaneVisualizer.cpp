/**
 * @file ReferencePlaneVisualizer.cpp
 * @brief SOLIDWORKS-style ultra-translucent reference planes, decoupled crisp borders, and active Sketch plane retention
 */

#ifdef TUBECAD_NEW_MODEL

#include "ReferencePlaneVisualizer.h"
#include "ReferencePlaneActorBuilder.h"

#include <TubeCAD/Model/Documents/PartDocument.h>

#include <vtkCamera.h>
#include <vtkCellPicker.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkTextProperty.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kSwHoverRgb[3] = {1.0, 0.55, 0.0};
constexpr double kSwHoverEdgeRgb[3] = {1.0, 0.65, 0.05};
constexpr double kSwSelectedRgb[3] = {0.0, 0.62, 1.0};
constexpr double kSwSelectedEdgeRgb[3] = {0.0, 0.85, 1.0};

} // namespace

ReferencePlaneVisualizer::ReferencePlaneVisualizer(vtkRenderer* renderer, QObject* parent)
    : QObject(parent), m_renderer(renderer) {}

ReferencePlaneVisualizer::~ReferencePlaneVisualizer()
{
    removeSketchCustomActorsFromRenderer();
    removeDraftActorsFromRenderer();
    removeAllActorsFromRenderer();
}

void ReferencePlaneVisualizer::setPartDocument(TubeCAD::Model::PartDocument* doc)
{
    if (m_document) { disconnect(m_document, nullptr, this, nullptr); clearAll(); }
    m_document = doc;
    if (m_document) updateAll();
}

void ReferencePlaneVisualizer::updateAll()
{
    if (!m_document || !m_renderer) return;

    const int prevHover = m_hoveredPlaneId;
    const int prevSel = m_selectedPlaneId;
    removeAllActorsFromRenderer();

    for (const auto& plane : m_document->referencePlanes()) {
        m_planeBaseVisible[plane.id] = plane.isVisible;
        const double sz = effectivePlaneSize(plane);
        if (auto fill = ReferencePlaneActorBuilder::createFillActor(plane.plane, sz)) {
            m_planeActors[plane.id] = fill;
            m_renderer->AddActor(fill);
        }
        if (auto border = ReferencePlaneActorBuilder::createBorderActor(plane.plane, sz)) {
            m_borderActors[plane.id] = border;
            m_renderer->AddActor(border);
        }
        if (auto label = ReferencePlaneActorBuilder::createLabelActor(plane.plane, sz, plane.name)) {
            m_labelActors[plane.id] = label;
            m_renderer->AddActor(label);
        }
    }

    m_hoveredPlaneId = m_planeActors.contains(prevHover) ? prevHover : 0;
    m_selectedPlaneId = m_planeActors.contains(prevSel) ? prevSel : 0;
    for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) {
        applyPlaneStyle(it.key());
        updatePlaneVisibility(it.key());
    }
    render();
}

void ReferencePlaneVisualizer::removeAllActorsFromRenderer()
{
    if (m_renderer) {
        for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) m_renderer->RemoveActor(it.value());
        for (auto it = m_borderActors.cbegin(); it != m_borderActors.cend(); ++it) m_renderer->RemoveActor(it.value());
        for (auto it = m_labelActors.cbegin(); it != m_labelActors.cend(); ++it) m_renderer->RemoveActor(it.value());
    }
    m_planeActors.clear(); m_borderActors.clear(); m_labelActors.clear(); m_planeBaseVisible.clear();
    m_hoveredPlaneId = 0; m_selectedPlaneId = 0;
}

void ReferencePlaneVisualizer::removeSketchCustomActorsFromRenderer()
{
    if (m_renderer) {
        if (m_sketchContextCustomBorder) m_renderer->RemoveActor(m_sketchContextCustomBorder);
        if (m_sketchContextCustomLabel) m_renderer->RemoveActor(m_sketchContextCustomLabel);
    }
    m_sketchContextCustomBorder = nullptr; m_sketchContextCustomLabel = nullptr;
}

void ReferencePlaneVisualizer::removeDraftActorsFromRenderer()
{
    if (m_renderer) {
        if (m_draftPlaneActor) m_renderer->RemoveActor(m_draftPlaneActor);
        if (m_draftBorderActor) m_renderer->RemoveActor(m_draftBorderActor);
        if (m_draftNormalActor) m_renderer->RemoveActor(m_draftNormalActor);
        if (m_draftLabelActor) m_renderer->RemoveActor(m_draftLabelActor);
    }
    m_draftPlaneActor = nullptr; m_draftBorderActor = nullptr; m_draftNormalActor = nullptr; m_draftLabelActor = nullptr;
}

void ReferencePlaneVisualizer::clearDraftPlanePreview()
{
    if (!m_draftPlaneActor && !m_draftBorderActor && !m_draftNormalActor && !m_draftLabelActor) return;
    removeDraftActorsFromRenderer(); render();
}

void ReferencePlaneVisualizer::setDraftPlanePreview(const TubeCAD::Geometry::Plane& plane, const QString& label)
{
    if (!m_renderer) return;
    removeDraftActorsFromRenderer();
    TubeCAD::Model::ReferencePlane temp;
    temp.id = 999999; temp.name = label.isEmpty() ? QStringLiteral("Preview Plane") : label;
    temp.plane = plane; temp.isVisible = true;
    const double sz = effectivePlaneSize(temp);

    if ((m_draftPlaneActor = ReferencePlaneActorBuilder::createFillActor(plane, sz))) {
        m_draftPlaneActor->SetPickable(0);
        auto styleProp = [](vtkProperty* p) { if (p) { p->SetColor(kSwSelectedRgb[0], kSwSelectedRgb[1], kSwSelectedRgb[2]); p->SetOpacity(0.18); } };
        styleProp(m_draftPlaneActor->GetProperty()); styleProp(m_draftPlaneActor->GetBackfaceProperty());
        m_renderer->AddActor(m_draftPlaneActor);
    }
    if ((m_draftBorderActor = ReferencePlaneActorBuilder::createBorderActor(plane, sz))) {
        m_draftBorderActor->GetProperty()->SetColor(kSwSelectedEdgeRgb[0], kSwSelectedEdgeRgb[1], kSwSelectedEdgeRgb[2]);
        m_draftBorderActor->GetProperty()->SetLineWidth(3.2f); m_draftBorderActor->GetProperty()->SetOpacity(0.96);
        m_renderer->AddActor(m_draftBorderActor);
    }
    if ((m_draftNormalActor = ReferencePlaneActorBuilder::createNormalArrowActor(plane, 55.0))) m_renderer->AddActor(m_draftNormalActor);
    if ((m_draftLabelActor = ReferencePlaneActorBuilder::createLabelActor(plane, sz, temp.name))) {
        if (auto* tp = m_draftLabelActor->GetTextProperty()) { tp->SetColor(kSwSelectedEdgeRgb[0], kSwSelectedEdgeRgb[1], kSwSelectedEdgeRgb[2]); tp->SetFontSize(13); }
        m_renderer->AddActor(m_draftLabelActor);
    }
    render();
}

void ReferencePlaneVisualizer::setSketchContextPlane(int planeId)
{
    removeSketchCustomActorsFromRenderer();
    m_sketchContextPlaneId = planeId;
    for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) { applyPlaneStyle(it.key()); updatePlaneVisibility(it.key()); }
    render();
}

void ReferencePlaneVisualizer::setSketchContextCustomPlane(const TubeCAD::Geometry::Plane& plane, const QString& label)
{
    m_sketchContextPlaneId = 0;
    removeSketchCustomActorsFromRenderer();
    for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) { applyPlaneStyle(it.key()); updatePlaneVisibility(it.key()); }
    if (!m_renderer) return;

    const double sz = std::clamp(m_planeSize * 0.65, 160.0, 520.0);
    if ((m_sketchContextCustomBorder = ReferencePlaneActorBuilder::createBorderActor(plane, sz))) {
        if (vtkProperty* p = m_sketchContextCustomBorder->GetProperty()) { p->SetColor(0.14, 0.62, 0.92); p->SetOpacity(0.90); p->SetLineWidth(1.9f); }
        m_renderer->AddActor(m_sketchContextCustomBorder);
    }
    if ((m_sketchContextCustomLabel = ReferencePlaneActorBuilder::createLabelActor(plane, sz, label.isEmpty() ? QStringLiteral("Sketch Plane") : label))) {
        if (auto* tp = m_sketchContextCustomLabel->GetTextProperty()) { tp->SetColor(0.14, 0.62, 0.92); tp->SetFontSize(12); }
        m_renderer->AddActor(m_sketchContextCustomLabel);
    }
    for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) updatePlaneVisibility(it.key());
    render();
}

void ReferencePlaneVisualizer::clearSketchContext()
{
    m_sketchContextPlaneId = 0;
    removeSketchCustomActorsFromRenderer();
    for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) { applyPlaneStyle(it.key()); updatePlaneVisibility(it.key()); }
    render();
}

void ReferencePlaneVisualizer::showOnlyActiveSketchPlane(const TubeCAD::Geometry::Plane& sketchPlane, const QString& fallbackLabel)
{
    m_visible = false;
    if (m_document) {
        const auto sn = sketchPlane.normal().normalized();
        for (const auto& rp : m_document->referencePlanes()) {
            if (std::abs(sn.dot(rp.plane.normal().normalized())) >= 0.9998 && rp.plane.distance(sketchPlane.origin()) <= 1e-3) {
                setSketchContextPlane(rp.id); return;
            }
        }
    }
    const int onIdx = fallbackLabel.indexOf(QLatin1String(" on "));
    setSketchContextCustomPlane(sketchPlane, (onIdx >= 0) ? fallbackLabel.mid(onIdx + 4).trimmed() : fallbackLabel);
}

void ReferencePlaneVisualizer::restoreFromSketchContext(bool visibleIn3D) { m_visible = visibleIn3D; clearSketchContext(); }

bool ReferencePlaneVisualizer::isSketchContextVisibleForPlane(int planeId) const
{
    auto bit = m_borderActors.constFind(planeId);
    auto pit = m_planeActors.constFind(planeId);
    return bit != m_borderActors.cend() && bit.value() && bit.value()->GetVisibility() != 0 &&
           pit != m_planeActors.cend() && pit.value() && pit.value()->GetPickable() == 0;
}

void ReferencePlaneVisualizer::clearAll()
{
    m_sketchContextPlaneId = 0;
    removeSketchCustomActorsFromRenderer(); removeDraftActorsFromRenderer(); removeAllActorsFromRenderer();
    render();
}

void ReferencePlaneVisualizer::setVisible(bool visible)
{
    m_visible = visible;
    for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) { applyPlaneStyle(it.key()); updatePlaneVisibility(it.key()); }
    render();
}

void ReferencePlaneVisualizer::setPlaneVisible(int planeId, bool visible)
{
    m_planeBaseVisible[planeId] = visible;
    if (m_document) m_document->setReferencePlaneVisible(planeId, visible);
    updatePlaneVisibility(planeId); render();
}

void ReferencePlaneVisualizer::enterSelectionMode() { m_selectionMode = true; setVisible(true); }
void ReferencePlaneVisualizer::exitSelectionMode() { m_selectionMode = false; setHoveredPlane(0); }

void ReferencePlaneVisualizer::setHoveredPlane(int planeId)
{
    if (m_hoveredPlaneId == planeId) return;
    const int oldHover = m_hoveredPlaneId;
    m_hoveredPlaneId = (planeId != 0 && m_planeActors.contains(planeId)) ? planeId : 0;
    if (oldHover != 0) { applyPlaneStyle(oldHover); updatePlaneVisibility(oldHover); }
    if (m_hoveredPlaneId != 0) { applyPlaneStyle(m_hoveredPlaneId); updatePlaneVisibility(m_hoveredPlaneId); }
    render();
}

void ReferencePlaneVisualizer::setSelectedPlane(int planeId)
{
    const int nextSel = (planeId != 0 && m_planeActors.contains(planeId)) ? planeId : 0;
    if (m_selectedPlaneId == nextSel) return;
    const int oldSel = m_selectedPlaneId;
    m_selectedPlaneId = nextSel;
    if (oldSel != 0) { applyPlaneStyle(oldSel); updatePlaneVisibility(oldSel); }
    if (m_selectedPlaneId != 0) { applyPlaneStyle(m_selectedPlaneId); updatePlaneVisibility(m_selectedPlaneId); }
    render();
    emit planeSelectionChanged(m_selectedPlaneId);
}

void ReferencePlaneVisualizer::clearSelection() { setSelectedPlane(0); }

int ReferencePlaneVisualizer::findPlaneByActor(vtkActor* actor) const
{
    if (!actor) return 0;
    for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) {
        if (it.value().GetPointer() == actor) return it.key();
    }
    return 0;
}

int ReferencePlaneVisualizer::findPlaneAtScreenPos(int screenX, int screenY, double dpr) const
{
    return pickPlaneAtScreenPos(screenX, screenY, dpr).planeId;
}

ReferencePlaneVisualizer::PlanePickHit ReferencePlaneVisualizer::pickPlaneAtScreenPos(
    int screenX, int screenY, double dpr) const
{
    if (!m_renderer || !m_document || m_planeActors.isEmpty()) return {};
    const double pxScale = (std::isfinite(dpr) && dpr > 0.25) ? dpr : 1.0;

    m_renderer->SetDisplayPoint(screenX, screenY, 0.0);
    m_renderer->DisplayToWorld();
    double nw[4] = {0.0, 0.0, 0.0, 0.0};
    m_renderer->GetWorldPoint(nw);
    m_renderer->SetDisplayPoint(screenX, screenY, 1.0);
    m_renderer->DisplayToWorld();
    double fw[4] = {0.0, 0.0, 0.0, 0.0};
    m_renderer->GetWorldPoint(fw);

    if (std::abs(nw[3]) > 1e-9 && std::abs(fw[3]) > 1e-9) {
        const double ox = nw[0] / nw[3], oy = nw[1] / nw[3], oz = nw[2] / nw[3];
        double dx = fw[0] / fw[3] - ox, dy = fw[1] / fw[3] - oy, dz = fw[2] / fw[3] - oz;
        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (std::isfinite(len) && len > 1e-9) {
            dx /= len; dy /= len; dz /= len;
            double camPos[3] = {ox, oy, oz}, camDop[3] = {dx, dy, dz}, clipR[2] = {0.01, 10000.0};
            if (vtkCamera* cam = m_renderer->GetActiveCamera()) {
                cam->GetPosition(camPos); cam->GetDirectionOfProjection(camDop); cam->GetClippingRange(clipR);
            }
            if (const double cl = std::hypot(camDop[0], std::hypot(camDop[1], camDop[2])); cl > 1e-9) {
                camDop[0] /= cl; camDop[1] /= cl; camDop[2] /= cl;
            }
            const double nearDist = std::max(1e-3, clipR[0] * 1.001);

            PlanePickHit bestLabel, bestGeom;
            double bestLabelT = 1e30, bestGeomScore = 1e30;
            auto proj = [ren = m_renderer.GetPointer()](double wx, double wy, double wz, double d[3]) {
                ren->SetWorldPoint(wx, wy, wz, 1.0); ren->WorldToDisplay(); ren->GetDisplayPoint(d);
                return std::isfinite(d[0]) && std::isfinite(d[1]) && std::isfinite(d[2]);
            };
            auto testClippedSeg = [&](int planeId, const double pA[3], const double pB[3], double tolPx, double scoreBias) {
                const double zA = (pA[0] - camPos[0]) * camDop[0] + (pA[1] - camPos[1]) * camDop[1] + (pA[2] - camPos[2]) * camDop[2] - nearDist;
                const double zB = (pB[0] - camPos[0]) * camDop[0] + (pB[1] - camPos[1]) * camDop[1] + (pB[2] - camPos[2]) * camDop[2] - nearDist;
                if (zA < 0.0 && zB < 0.0) return;
                double qA[3] = {pA[0], pA[1], pA[2]}, qB[3] = {pB[0], pB[1], pB[2]};
                if (zA < 0.0) { const double k = zA / (zA - zB); for (int i = 0; i < 3; ++i) qA[i] += k * (pB[i] - pA[i]); }
                else if (zB < 0.0) { const double k = zA / (zA - zB); for (int i = 0; i < 3; ++i) qB[i] = pA[i] + k * (pB[i] - pA[i]); }
                double dA[3] = {0, 0, 0}, dB[3] = {0, 0, 0};
                if (!proj(qA[0], qA[1], qA[2], dA) || !proj(qB[0], qB[1], qB[2], dB)) return;
                const double ex = dB[0] - dA[0], ey = dB[1] - dA[1], elen2 = ex * ex + ey * ey;
                const double s = (elen2 > 1e-6) ? std::clamp(((screenX - dA[0]) * ex + (screenY - dA[1]) * ey) / elen2, 0.0, 1.0) : 0.0;
                if (std::hypot(screenX - (dA[0] + s * ex), screenY - (dA[1] + s * ey)) <= tolPx) {
                    const double tA = std::max(1e-3, (qA[0] - ox) * dx + (qA[1] - oy) * dy + (qA[2] - oz) * dz);
                    const double tB = std::max(1e-3, (qB[0] - ox) * dx + (qB[1] - oy) * dy + (qB[2] - oz) * dz);
                    const double tSeg = (1.0 - s) * tA + s * tB;
                    if (tSeg + scoreBias < bestGeomScore) { bestGeomScore = tSeg + scoreBias; bestGeom = {planeId, tSeg, true}; }
                }
            };

            for (const auto& plane : m_document->referencePlanes()) {
                auto it = m_planeActors.constFind(plane.id);
                if (it == m_planeActors.cend() || !it.value() ||
                    it.value()->GetVisibility() == 0 || it.value()->GetPickable() == 0) continue;

                double po[3], xa[3], ya[3];
                ReferencePlaneActorBuilder::computePlaneFrame(plane.plane, po, xa, ya);
                const auto nv = plane.plane.normal().normalized();
                const double sz = effectivePlaneSize(plane), half = sz * 0.5, lblHalf = sz * 0.52;
                const double backdropPenalty = (plane.isDefault && m_planeSize > 500.0) ? m_planeSize : 0.0;

                const double lwx = po[0] + lblHalf * (xa[0] + ya[0]);
                const double lwy = po[1] + lblHalf * (xa[1] + ya[1]);
                const double lwz = po[2] + lblHalf * (xa[2] + ya[2]);
                const double zLbl = (lwx - camPos[0]) * camDop[0] + (lwy - camPos[1]) * camDop[1] + (lwz - camPos[2]) * camDop[2];
                const double tLbl = (lwx - ox) * dx + (lwy - oy) * dy + (lwz - oz) * dz;
                double ld[3] = {0.0, 0.0, 0.0};
                if (zLbl >= nearDist && tLbl > 1e-4 && proj(lwx, lwy, lwz, ld) && ld[2] >= 0.0 && ld[2] <= 1.0) {
                    const double wPx = std::clamp(double(plane.name.size()) * 9.0 + 16.0, 46.0, 220.0) * pxScale;
                    if (screenX >= ld[0] - 4.0 * pxScale && screenX <= ld[0] + 6.0 * pxScale + wPx &&
                        screenY >= ld[1] - 4.0 * pxScale && screenY <= ld[1] + 28.0 * pxScale && tLbl < bestLabelT) {
                        bestLabelT = tLbl; bestLabel = {plane.id, tLbl, true};
                    }
                }

                const double sgnX[4] = {-1.0, 1.0, 1.0, -1.0}, sgnY[4] = {-1.0, -1.0, 1.0, 1.0};
                double cw[4][3];
                for (int i = 0; i < 4; ++i) {
                    for (int k = 0; k < 3; ++k) cw[i][k] = po[k] + half * (sgnX[i] * xa[k] + sgnY[i] * ya[k]);
                }
                const double denom = dx * nv.x() + dy * nv.y() + dz * nv.z();
                const bool edgeOn = (std::abs(denom) < 0.12);
                const double segBias = edgeOn ? -std::max(80.0, sz * 0.25) : (-12.0 + backdropPenalty * 0.5);
                const int edges[6][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {0, 2}, {1, 3}};
                for (int e = 0; e < (edgeOn ? 6 : 4); ++e) {
                    testClippedSeg(plane.id, cw[edges[e][0]], cw[edges[e][1]], ((e < 4) ? 8.0 : 6.0) * pxScale, segBias);
                }
                if (edgeOn) {
                    const double m0[3] = {po[0] - half * xa[0], po[1] - half * xa[1], po[2] - half * xa[2]};
                    const double m1[3] = {po[0] + half * xa[0], po[1] + half * xa[1], po[2] + half * xa[2]};
                    const double m2[3] = {po[0] - half * ya[0], po[1] - half * ya[1], po[2] - half * ya[2]};
                    const double m3[3] = {po[0] + half * ya[0], po[1] + half * ya[1], po[2] + half * ya[2]};
                    testClippedSeg(plane.id, m0, m1, 7.0 * pxScale, segBias);
                    testClippedSeg(plane.id, m2, m3, 7.0 * pxScale, segBias);
                }

                if (std::abs(denom) > 1e-5) {
                    const double tQuad = ((po[0] - ox) * nv.x() + (po[1] - oy) * nv.y() + (po[2] - oz) * nv.z()) / denom;
                    if (tQuad > 1e-4) {
                        const double rx = ox + tQuad * dx - po[0], ry = oy + tQuad * dy - po[1], rz = oz + tQuad * dz - po[2];
                        const double u = rx * xa[0] + ry * xa[1] + rz * xa[2];
                        const double v = rx * ya[0] + ry * ya[1] + rz * ya[2];
                        const double quadScore = tQuad + backdropPenalty;
                        if (std::abs(u) <= half && std::abs(v) <= half && quadScore < bestGeomScore) {
                            bestGeomScore = quadScore; bestGeom = {plane.id, tQuad, false};
                        }
                    }
                }
            }
            if (bestLabel.planeId != 0) return bestLabel;
            if (bestGeom.planeId != 0) return bestGeom;
            return {};
        }
    }

    auto picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.01);
    picker->PickFromListOn();
    int added = 0;
    for (auto it = m_planeActors.cbegin(); it != m_planeActors.cend(); ++it) {
        if (vtkActor* a = it.value().GetPointer(); a && a->GetVisibility() != 0 && a->GetPickable() != 0) {
            picker->AddPickList(a); ++added;
        }
    }
    if (added > 0 && picker->Pick(screenX, screenY, 0, m_renderer)) {
        return {findPlaneByActor(picker->GetActor()), 0.0, false};
    }
    return {};
}

void ReferencePlaneVisualizer::setPlaneSize(double size)
{
    m_planeSize = std::clamp(size, 40.0, 12000.0);
    updateAll();
}

double ReferencePlaneVisualizer::effectivePlaneSize(const TubeCAD::Model::ReferencePlane& plane) const
{
    if (plane.isDefault || plane.name.contains(QLatin1String("Symmetry"), Qt::CaseInsensitive)) return m_planeSize;
    return (m_planeSize > 280.0) ? std::clamp(m_planeSize * 0.26, 220.0, 650.0) : std::max(200.0, m_planeSize * 0.85);
}

void ReferencePlaneVisualizer::adaptPlaneSizeToSceneSpan(double maxBoundingSpanMm)
{
    if (!std::isfinite(maxBoundingSpanMm) || maxBoundingSpanMm <= 1.0) setPlaneSize(240.0);
    else setPlaneSize(std::clamp(maxBoundingSpanMm * 1.24, 240.0, 10000.0));
}

void ReferencePlaneVisualizer::adaptPlaneSizeToWorldBounds(
    double minX, double minY, double minZ, double maxX, double maxY, double maxZ)
{
    const double span = std::max({maxX - minX, maxY - minY, maxZ - minZ});
    if (!std::isfinite(span) || span <= 1.0) { setPlaneSize(240.0); return; }
    const double maxAbs = std::max({std::abs(minX), std::abs(maxX), std::abs(minY), std::abs(maxY), std::abs(minZ), std::abs(maxZ)});
    const double halfTarget = (std::isfinite(maxAbs) && maxAbs <= span * 1.75) ? std::max(span * 0.62, maxAbs * 1.12) : (span * 0.62);
    setPlaneSize(std::clamp(halfTarget * 2.0, 240.0, 10000.0));
}

void ReferencePlaneVisualizer::updatePlaneVisibility(int planeId)
{
    const bool baseVis = m_planeBaseVisible.value(planeId, true);
    const bool activeGlow = (planeId == m_selectedPlaneId || planeId == m_hoveredPlaneId);
    const bool isSketchCtx = (m_sketchContextPlaneId != 0 && planeId == m_sketchContextPlaneId);
    const bool inSketchCtxAny = (m_sketchContextPlaneId != 0 || m_sketchContextCustomBorder != nullptr);
    const int vis = (isSketchCtx || activeGlow || (m_visible && baseVis)) ? 1 : 0;
    const int pickable = inSketchCtxAny ? 0 : 1;

    if (m_planeActors.contains(planeId)) {
        m_planeActors[planeId]->SetVisibility(vis);
        m_planeActors[planeId]->SetPickable(pickable);
    }
    if (m_borderActors.contains(planeId)) m_borderActors[planeId]->SetVisibility(vis);
    if (m_labelActors.contains(planeId)) m_labelActors[planeId]->SetVisibility(vis);
}

void ReferencePlaneVisualizer::applyPlaneStyle(int planeId)
{
    if (!m_planeActors.contains(planeId)) return;
    vtkActor* fillActor = m_planeActors[planeId];
    double fillR = 0.0, fillG = 0.0, fillB = 0.0, edgeR = 0.0, edgeG = 0.0, edgeB = 0.0;
    double fillOpacity = m_planeOpacity, borderOpacity = 0.90;
    float lineWidth = 1.6f;

    const bool isSelected = (planeId == m_selectedPlaneId);
    const bool isHovered = (planeId == m_hoveredPlaneId);
    const bool isSketchCtx = (m_sketchContextPlaneId != 0 && planeId == m_sketchContextPlaneId);
    if (isSelected) {
        fillR = kSwSelectedRgb[0]; fillG = kSwSelectedRgb[1]; fillB = kSwSelectedRgb[2];
        edgeR = kSwSelectedEdgeRgb[0]; edgeG = kSwSelectedEdgeRgb[1]; edgeB = kSwSelectedEdgeRgb[2];
        fillOpacity = m_selectedOpacity; borderOpacity = 0.98; lineWidth = 3.6f;
    } else if (isHovered) {
        fillR = kSwHoverRgb[0]; fillG = kSwHoverRgb[1]; fillB = kSwHoverRgb[2];
        edgeR = kSwHoverEdgeRgb[0]; edgeG = kSwHoverEdgeRgb[1]; edgeB = kSwHoverEdgeRgb[2];
        fillOpacity = m_hoverOpacity; borderOpacity = 0.95; lineWidth = 2.8f;
    } else {
        getPlaneColor(planeId, fillR, fillG, fillB);
        edgeR = std::min(1.0, fillR * 0.92 + 0.06); edgeG = std::min(1.0, fillG * 0.92 + 0.06); edgeB = std::min(1.0, fillB * 0.92 + 0.06);
        if (isSketchCtx && !m_visible) { fillOpacity = 0.035; borderOpacity = 0.92; lineWidth = 2.0f; }
    }
    auto applyFillProp = [&](vtkProperty* p) { if (p) { p->SetColor(fillR, fillG, fillB); p->SetOpacity(fillOpacity); } };
    applyFillProp(fillActor->GetProperty()); applyFillProp(fillActor->GetBackfaceProperty());
    if (m_borderActors.contains(planeId) && m_borderActors[planeId]) {
        if (vtkProperty* bp = m_borderActors[planeId]->GetProperty()) { bp->SetColor(edgeR, edgeG, edgeB); bp->SetOpacity(borderOpacity); bp->SetLineWidth(lineWidth); }
    }
    if (m_labelActors.contains(planeId) && m_labelActors[planeId]) {
        if (auto* tp = m_labelActors[planeId]->GetTextProperty()) { tp->SetColor(edgeR, edgeG, edgeB); tp->SetFontSize(isSelected ? 14 : ((isHovered || isSketchCtx) ? 13 : 12)); }
    }
}

void ReferencePlaneVisualizer::getPlaneColor(int planeId, double& r, double& g, double& b) const
{
    switch (planeId) {
    case -1: r = 0.22; g = 0.48; b = 0.88; break; // Front (XY)
    case -2: r = 0.18; g = 0.68; b = 0.36; break; // Top (XZ)
    case -3: r = 0.84; g = 0.32; b = 0.24; break; // Right (YZ)
    default: r = 0.94; g = 0.56; b = 0.16; break; // Fitted / Constructed
    }
}

void ReferencePlaneVisualizer::render()
{
    if (m_renderer && m_renderer->GetRenderWindow() && !m_renderer->GetRenderWindow()->GetNeverRendered()) {
        m_renderer->GetRenderWindow()->Render();
    }
}

#endif // TUBECAD_NEW_MODEL
