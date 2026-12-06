// libs/TubeCAD.Model/include/TubeCAD/Model/Features/IFeature.h
#pragma once

#include <TubeCAD/Parametric/IParametricObject.h>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <map>
#include <optional>

namespace TubeCAD::Model {

class FeatureShapeHistory;

/**
 * @brief Base interface for all features
 *
 * Features are parametric objects that produce geometry.
 */
class IFeature : public Parametric::IParametricObject {
public:
    virtual ~IFeature() = default;

    /**
     * @brief Get the output shape
     */
    virtual const TopoDS_Shape& shape() const = 0;

    /**
     * @brief Check if feature has valid output geometry
     */
    virtual bool hasShape() const = 0;

    /**
     * @brief True for parametric Reference Geometry features (Plane / Axis / Point) that do not emit a solid body.
     */
    virtual bool isDatumFeature() const { return false; }

    /**
     * @brief Optional TopoRef v2 shape provenance & OCCT BRepTools_History
     */
    virtual const FeatureShapeHistory* shapeHistory() const { return nullptr; }

    /**
     * @brief Feature is suppressed (excluded from model)
     */
    virtual bool isSuppressed() const = 0;
    virtual void setSuppressed(bool suppressed) = 0;

    // === Canonical Dual IEEE-754 + Expression Metadata (Stage 2B — G-06 / AD-02) ===
    void setParamExpression(const QString& key, std::optional<QString> expr)
    {
        if (expr.has_value() && !expr->trimmed().isEmpty()) {
            m_paramExpressions[key] = expr->trimmed();
        } else {
            m_paramExpressions.erase(key);
        }
    }

    std::optional<QString> paramExpression(const QString& key) const
    {
        const auto it = m_paramExpressions.find(key);
        return (it != m_paramExpressions.end()) ? std::optional<QString>(it->second) : std::nullopt;
    }

    const std::map<QString, QString>& paramExpressions() const noexcept { return m_paramExpressions; }
    void clearParamExpressions() noexcept { m_paramExpressions.clear(); }

private:
    std::map<QString, QString> m_paramExpressions;
};

} // namespace TubeCAD::Model
