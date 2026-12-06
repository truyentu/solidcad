// libs/TubeCAD.App/tools/solid/SolidToolHelpers.h
#pragma once

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <QPointer>
#include <QString>
#include <QUndoCommand>

#include <cmath>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

namespace TubeCAD::App {

class ISolidToolMetrics {
public:
    virtual ~ISolidToolMetrics() = default;
    virtual QString liveMetricText() const = 0;
    virtual DiagnosticSeverity liveMetricSeverity() const = 0;
    virtual std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const { return {}; }
    virtual TopoDS_Shape buildPreviewShape(bool& outIsCut) const { outIsCut = false; return TopoDS_Shape(); }
    virtual bool replacesTargetBodyInPreview(int* outTargetFeatureId = nullptr) const
    {
        if (outTargetFeatureId) *outTargetFeatureId = -1;
        return false;
    }
    virtual TopoDS_Shape buildHighlightedFacesShape() const { return TopoDS_Shape(); }
};

inline Model::Sketch* findTargetSketch(
    Model::PartDocument* doc,
    int preferredSketchId = -1)
{
    if (!doc) {
        return nullptr;
    }
    const auto allSketches = doc->sketches();
    if (preferredSketchId >= 0) {
        for (auto* sketch : allSketches) {
            if (sketch && sketch->id() == preferredSketchId && sketch->isClosed()) {
                return sketch;
            }
        }
    }
    // Prefer the most recent closed sketch that is not yet referenced by a feature.
    for (auto it = allSketches.rbegin(); it != allSketches.rend(); ++it) {
        Model::Sketch* sketch = *it;
        if (sketch && sketch->isClosed() && !doc->isSketchUsedByFeature(sketch)) {
            return sketch;
        }
    }
    // Fallback to the most recent closed sketch in the document.
    for (auto it = allSketches.rbegin(); it != allSketches.rend(); ++it) {
        Model::Sketch* sketch = *it;
        if (sketch && sketch->isClosed()) {
            return sketch;
        }
    }
    return nullptr;
}

inline Model::Sketch* findTargetSketchAllowOpen(
    Model::PartDocument* doc,
    int preferredSketchId = -1)
{
    if (!doc) return nullptr;
    const auto allSketches = doc->sketches();
    if (preferredSketchId >= 0) {
        for (auto* sk : allSketches) {
            if (sk && sk->id() == preferredSketchId) return sk;
        }
    }
    if (auto* closed = findTargetSketch(doc, preferredSketchId)) return closed;
    for (auto it = allSketches.rbegin(); it != allSketches.rend(); ++it) {
        Model::Sketch* sk = *it;
        if (sk && (!sk->lines().empty() || !sk->arcs().empty())) return sk;
    }
    return nullptr;
}

inline Model::IFeature* findTargetActiveFeature(
    Model::PartDocument* doc,
    int preferredFeatureId = -1)
{
    if (!doc) {
        return nullptr;
    }
    if (preferredFeatureId >= 0) {
        if (auto* feat = doc->feature(preferredFeatureId)) {
            if (!feat->isSuppressed() && feat->hasShape()) {
                return feat;
            }
        }
    }
    const auto activeBodies = doc->bodyRegistry().activeBodies();
    for (auto it = activeBodies.rbegin(); it != activeBodies.rend(); ++it) {
        if (auto* feat = doc->feature(it->sourceFeatureId)) {
            if (!feat->isSuppressed() && feat->hasShape()) {
                return feat;
            }
        }
    }
    const auto allFeatures = doc->features();
    for (auto it = allFeatures.rbegin(); it != allFeatures.rend(); ++it) {
        Model::IFeature* feat = *it;
        if (feat && !feat->isSuppressed() && feat->hasShape()) {
            return feat;
        }
    }
    return nullptr;
}

inline double parseNumericProperty(
    const PropertyValue& value,
    const QString& unit,
    bool& ok)
{
    ok = false;
    if (const auto* d = std::get_if<double>(&value)) {
        if (std::isfinite(*d)) {
            ok = true;
            return *d;
        }
        return 0.0;
    }
    if (const auto* i = std::get_if<int>(&value)) {
        ok = true;
        return static_cast<double>(*i);
    }
    if (const auto* s = std::get_if<QString>(&value)) {
        const auto parsed = NumericExprParser::evaluateInUnit(*s, unit);
        if (parsed.has_value() && std::isfinite(*parsed)) {
            ok = true;
            return *parsed;
        }
    }
    return 0.0;
}

inline double computeShapeVolumeMm3(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    try {
        GProp_GProps props;
        BRepGProp::VolumeProperties(shape, props);
        const double vol = std::abs(props.Mass());
        return std::isfinite(vol) ? vol : 0.0;
    } catch (const Standard_Failure&) {
        return 0.0;
    } catch (...) {
        return 0.0;
    }
}

inline double computeSketchAreaMm2(const Model::Sketch* sketch)
{
    if (!sketch || !sketch->isClosed()) return 0.0;
    try {
        const TopoDS_Face face = sketch->toFace();
        if (face.IsNull()) return 0.0;
        GProp_GProps props;
        BRepGProp::SurfaceProperties(face, props);
        const double area = std::abs(props.Mass());
        return std::isfinite(area) ? area : 0.0;
    } catch (const Standard_Failure&) {
        return 0.0;
    } catch (...) {
        return 0.0;
    }
}

class AddSolidFeatureCommand : public QUndoCommand {
public:
    AddSolidFeatureCommand(
        Model::PartDocument* doc,
        std::unique_ptr<Model::IFeature> feature,
        const QString& text)
        : QUndoCommand(text)
        , m_doc(doc)
        , m_initialFeature(std::move(feature))
        , m_featureId(m_initialFeature ? m_initialFeature->id() : -1)
    {}

    void redo() override {
        if (!m_doc) return;
        if (m_initialFeature) {
            m_featureId = m_initialFeature->id();
            m_doc->addFeature(std::move(m_initialFeature));
            m_doc->recompute();
        } else if (m_detached.feature) {
            m_doc->restoreDetachedFeature(std::move(m_detached));
        }
    }

    void undo() override {
        if (!m_doc || m_featureId < 0) return;
        m_detached = m_doc->detachFeatureForUndo(m_featureId);
    }

private:
    QPointer<Model::PartDocument> m_doc;
    std::unique_ptr<Model::IFeature> m_initialFeature;
    Model::DetachedFeatureRecord m_detached;
    int m_featureId = -1;
};

} // namespace TubeCAD::App
