// libs/TubeCAD.Model/include/TubeCAD/Model/Features/SketchBasedFeature.h
#pragma once

#include "IFeature.h"
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <QString>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Base class for features that operate on a sketch profile
 *
 * SketchBasedFeature provides common functionality for features
 * that use a 2D sketch as input (Extrude, Revolve, Cut, etc.)
 */
class SketchBasedFeature : public IFeature {
public:
    SketchBasedFeature(int id);
    ~SketchBasedFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    std::vector<int> dependencies() const override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_shape; }
    bool hasShape() const override { return !m_shape.IsNull(); }
    const FeatureShapeHistory* shapeHistory() const override { return &m_shapeHistory; }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    // === Sketch Input ===

    /**
     * @brief Set the source sketch
     */
    void setSketch(Sketch* sketch);
    Sketch* sketch() const { return m_sketch; }

protected:
    /**
     * @brief Get face from sketch (for extrusion/revolution)
     * @return Face or null if sketch is not closed
     */
    TopoDS_Shape getSketchFace() const;

    /**
     * @brief Set error message
     */
    void setError(const QString& message);

    /**
     * @brief Clear error message
     */
    void clearError();

    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    Sketch* m_sketch = nullptr;
    TopoDS_Shape m_shape;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
