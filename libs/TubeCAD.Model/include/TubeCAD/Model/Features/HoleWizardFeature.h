// libs/TubeCAD.Model/include/TubeCAD/Model/Features/HoleWizardFeature.h
#pragma once

#include "ExtrudeUpToStl.h"
#include "HoleWizardHostOps.h"
#include "IFeature.h"
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <optional>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

enum class HoleType {
    Simple,
    Counterbore,
    Countersink,
    Tapped
};

/**
 * @brief Standard metric fastener hole and DIN 3124 socket wrench clearance parameters.
 */
struct MetricBoltSpec {
    const char* name;
    double nominalDiaMm;
    double clearanceDiaMm;
    double tapDrillDiaMm;
    double cboreDiaMm;
    double cboreDepthMm;
    double csinkDiaMm;
    double csinkAngleDeg;
    double din3124SocketOdMm;
};

const std::vector<MetricBoltSpec>& metricBoltCatalog();
const MetricBoltSpec* lookupMetricBoltSpec(const QString& sizeName);

/**
 * @brief Result of virtual DIN 3124 socket wrench clearance analysis (Spec 10 §3.3).
 */
struct WrenchClearanceReport {
    bool clear = true;
    bool stlCollision = false;
    bool bodyCollision = false;
    double socketRadiusMm = 0.0;
    double socketLengthMm = 50.0;
    double minStlClearanceMm = 1e9;
    double minBodyClearanceMm = 1e9;
    QString diagnosticMessage;
};

class VirtualWrenchClearanceChecker {
public:
    static WrenchClearanceReport check(
        const Eigen::Vector3d& entryPointWorld,
        const Eigen::Vector3d& outwardAxisWorld,
        double socketRadiusMm,
        double socketLengthMm = 50.0,
        const StlExtrudeTarget* stlTarget = nullptr,
        const std::vector<TopoDS_Shape>& otherBodies = {});
};

/**
 * @brief Parametric Hole Wizard feature (Simple, Counterbore, Countersink, Tapped, Face-Hosted TopoRef v2).
 */
class HoleWizardFeature : public IFeature {
public:
    explicit HoleWizardFeature(int id);
    ~HoleWizardFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("HoleWizardFeature"); }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_shape; }
    bool hasShape() const override { return !m_shape.IsNull(); }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }
    const FeatureShapeHistory* shapeHistory() const override { return &m_shapeHistory; }

    // === Hole Parameters ===
    void setTargetBody(IFeature* targetBody);
    IFeature* targetBody() const { return m_targetBody; }

    void setHoleType(HoleType type);
    HoleType holeType() const { return m_holeType; }

    void setBoltSize(const QString& sizeName);
    QString boltSize() const { return m_boltSize; }

    void setClearanceFit(HoleClearanceFit fit);
    HoleClearanceFit clearanceFit() const { return m_clearanceFit; }

    void setPositionMode(HolePositionMode mode);
    HolePositionMode positionMode() const { return m_positionMode; }

    void setHostSupport(const HoleHostSupport& support);
    const HoleHostSupport& hostSupport() const { return m_hostSupport; }

    void setLocalUVPositions(const std::vector<Eigen::Vector2d>& uvPositions);
    const std::vector<Eigen::Vector2d>& localUVPositions() const { return m_localUVPositions; }

    void setTwoEdgeOffset(const std::optional<HoleEdgeOffsetConstraint>& constraint);
    const std::optional<HoleEdgeOffsetConstraint>& twoEdgeOffset() const { return m_twoEdgeOffset; }

    void setPositionSketch(Sketch* sketch);
    Sketch* positionSketch() const { return m_positionSketch; }

    void setEntryPoint(const Eigen::Vector3d& entryPointWorld);
    Eigen::Vector3d entryPoint() const { return m_entryPointWorld; }

    void setEntryPoints(const std::vector<Eigen::Vector3d>& pointsWorld);
    void addEntryPoint(const Eigen::Vector3d& pointWorld);
    std::vector<Eigen::Vector3d> entryPoints() const;

    void setHoleAxis(const Eigen::Vector3d& axisIntoBody);
    Eigen::Vector3d holeAxis() const { return m_holeAxisIntoBody; }

    void setDepth(double depthMm);
    double depth() const { return m_depthMm; }

    void setThroughAll(bool throughAll);
    bool isThroughAll() const { return m_throughAll; }

    void setCustomDiameter(double diameterMm);
    double customDiameter() const { return m_customDiameterMm; }

    void setSocketLength(double socketLengthMm);
    double socketLength() const { return m_socketLengthMm; }

    // === Standard Sizing & Virtual Socket Helpers ===
    double effectiveHoleDiameterMm() const;
    double socketClearanceRadiusMm() const;
    TopoDS_Shape buildVirtualSocketSolid(double socketLengthMm = 50.0) const;

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_targetBody = nullptr;
    HoleType m_holeType = HoleType::Simple;
    QString m_boltSize = QStringLiteral("M10");
    HoleClearanceFit m_clearanceFit = HoleClearanceFit::Normal;
    HolePositionMode m_positionMode = HolePositionMode::LegacyWorldPoints;
    HoleHostSupport m_hostSupport{};
    std::vector<Eigen::Vector2d> m_localUVPositions;
    std::optional<HoleEdgeOffsetConstraint> m_twoEdgeOffset;
    Sketch* m_positionSketch = nullptr;
    Eigen::Vector3d m_entryPointWorld = Eigen::Vector3d::Zero();
    std::vector<Eigen::Vector3d> m_extraEntryPointsWorld;
    Eigen::Vector3d m_holeAxisIntoBody = Eigen::Vector3d(0.0, 0.0, -1.0);
    double m_depthMm = 20.0;
    bool m_throughAll = false;
    double m_customDiameterMm = 0.0;
    double m_socketLengthMm = 50.0;

    TopoDS_Shape m_shape;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
