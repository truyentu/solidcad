// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/BodyRegistry.h
#pragma once

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

enum class BodyStatus {
    Active,
    Consumed,
    Suppressed
};

enum class BodyKind {
    Solid = 0,
    SurfaceShell = 1
};

struct SolidBodyRecord {
    int bodyId = 0;
    QString name;
    BodyStatus status = BodyStatus::Active;
    BodyKind kind = BodyKind::Solid;
    int panelUid = -1;
    TopoDS_Shape shape;
    int sourceFeatureId = -1;
    int lastFeatureId = -1;
};

/**
 * @brief Tracks explicit solid body ownership and consumption across a PartDocument.
 *
 * Consumed parent bodies are retained in the registry for traceability and history,
 * while buildActiveCompound() exports and renders ONLY BodyStatus::Active bodies.
 */
class BodyRegistry {
public:
    BodyRegistry() = default;
    ~BodyRegistry() = default;

    void clear();

    int registerBody(const QString& name, const TopoDS_Shape& shape, int sourceFeatureId);
    int registerBody(const QString& name,
                     const TopoDS_Shape& shape,
                     int sourceFeatureId,
                     BodyKind kind,
                     int panelUid = -1);
    bool consumeBody(int bodyId, int consumerFeatureId);
    bool consumeBodyByFeature(int featureId, int consumerFeatureId);
    bool setBodyStatus(int bodyId, BodyStatus status, int modifierFeatureId = -1);
    bool renameBodyByPanelUid(int sourceFeatureId, int panelUid, const QString& newName);

    std::vector<SolidBodyRecord> activeBodies() const;
    std::vector<SolidBodyRecord> consumedBodies() const;
    const std::vector<SolidBodyRecord>& allBodies() const { return m_bodies; }

    int activeCount() const;
    int consumedCount() const;

    const SolidBodyRecord* findBody(int bodyId) const;
    const SolidBodyRecord* findActiveBodyByFeature(int featureId) const;

    TopoDS_Shape buildActiveCompound() const;

private:
    std::vector<SolidBodyRecord> m_bodies;
    int m_nextBodyId = 1;
};

} // namespace TubeCAD::Model
