// libs/TubeCAD.Model/src/Documents/PartDocumentDatumOps.cpp
// Layer 2 PartDocument helpers for parametric ReferencePlane/Axis/Point features (0% VTK/QtGui).
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ReferenceDatumFeatures.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

namespace TubeCAD::Model {

int PartDocument::findReferencePlaneFeatureId(int planeId) const
{
    if (planeId <= 0) return -1;
    for (const auto& f : m_features) {
        if (const auto* rp = dynamic_cast<const ReferencePlaneFeature*>(f.get())) {
            if (rp->linkedPlaneId() == planeId) return rp->id();
        }
    }
    return -1;
}

bool PartDocument::updateReferencePlaneGeometry(int planeId, const Geometry::Plane& newPlane)
{
    if (planeId <= 0) return false;
    for (auto& rp : m_referencePlanes) {
        if (rp.id == planeId) {
            rp.plane = newPlane;
            for (const auto& s : m_sketches) {
                if (s && s->hostSupport().kind == SketchHostKind::ReferencePlane &&
                    s->hostSupport().referencePlaneId == planeId) {
                    s->setDirty(true);
                    if (m_dependencyGraph) m_dependencyGraph->markDirty(s->id());
                }
            }
            return true;
        }
    }
    return false;
}

void PartDocument::bindDatumFeatureOwner(IFeature* feat)
{
    if (!feat) return;
    if (auto* rp = dynamic_cast<ReferencePlaneFeature*>(feat)) {
        rp->setOwnerDocument(this);
        if (rp->linkedPlaneId() <= 0) {
            const int pid = addReferencePlane(rp->name(), rp->resolvedPlane());
            rp->setLinkedPlaneId(pid);
        }
    } else if (auto* ra = dynamic_cast<ReferenceAxisFeature*>(feat)) {
        ra->setOwnerDocument(this);
    } else if (auto* rpt = dynamic_cast<ReferencePointFeature*>(feat)) {
        rpt->setOwnerDocument(this);
    }
}

} // namespace TubeCAD::Model
