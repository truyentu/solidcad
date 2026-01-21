// libs/TubeCAD.Model/src/Features/TubeFeature.cpp
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

namespace TubeCAD::Model {

TubeFeature::TubeFeature(int id)
    : m_id(id)
{
    m_name = QString("Tube%1").arg(id);
}

TubeFeature::~TubeFeature() = default;

std::vector<int> TubeFeature::dependencies() const {
    std::vector<int> deps;

    if (m_creationMode == CreationMode::FromSketch) {
        if (m_profileSketch) deps.push_back(m_profileSketch->id());
        if (m_pathSketch) deps.push_back(m_pathSketch->id());
    }
    // FromCenterline mode has no parametric dependencies
    // (centerline is managed externally)

    return deps;
}

bool TubeFeature::recompute() {
    if (!m_isDirty) return true;
    if (m_isSuppressed) {
        m_isDirty = false;
        return true;
    }

    bool result = false;

    switch (m_creationMode) {
        case CreationMode::FromSketch:
            result = executeFromSketch();
            break;
        case CreationMode::FromCenterline:
            result = executeFromCenterline();
            break;
    }

    m_isDirty = false;
    return result;
}

bool TubeFeature::isValid() const {
    return m_errorMessage.isEmpty() && !m_solidShape.IsNull();
}

void TubeFeature::setOuterDiameter(double od) {
    if (m_outerDiameter != od) {
        m_outerDiameter = od;
        m_isDirty = true;
    }
}

void TubeFeature::setWallThickness(double wt) {
    if (m_wallThickness != wt) {
        m_wallThickness = wt;
        m_isDirty = true;
    }
}

void TubeFeature::setBendRadius(double br) {
    if (m_bendRadius != br) {
        m_bendRadius = br;
        m_isDirty = true;
    }
}

void TubeFeature::setProfileSketch(Sketch* profile) {
    m_profileSketch = profile;
    m_creationMode = CreationMode::FromSketch;
    m_isDirty = true;
}

void TubeFeature::setPathSketch(Sketch* path) {
    m_pathSketch = path;
    m_creationMode = CreationMode::FromSketch;
    m_isDirty = true;
}

void TubeFeature::setCenterline(TubeCenterline* centerline) {
    m_centerline = centerline;
    m_creationMode = CreationMode::FromCenterline;
    m_isDirty = true;
}

void TubeFeature::setState(TubeState state) {
    m_state = state;
}

void TubeFeature::setTrimmedShape(const TopoDS_Shape& shape) {
    m_trimmedShape = shape;
    m_state = TubeState::TRIMMED;
}

bool TubeFeature::executeFromSketch() {
    // TODO: Implement sweep from profile + path sketches
    m_errorMessage = "FromSketch mode not yet implemented";
    return false;
}

bool TubeFeature::executeFromCenterline() {
    // This will call existing TubeBuilder logic
    // For now, just return true if centerline exists
    if (!m_centerline) {
        m_errorMessage = "No centerline set";
        return false;
    }

    // TODO: Call TubeBuilder to generate solid
    // The actual implementation will delegate to existing
    // TubeBuilder::build() function

    m_errorMessage.clear();
    m_state = TubeState::BUILT;
    return true;
}

} // namespace TubeCAD::Model
