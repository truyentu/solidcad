// libs/TubeCAD.Model/src/Documents/BodyRegistry.cpp
#include <TubeCAD/Model/Documents/BodyRegistry.h>

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>

namespace TubeCAD::Model {

void BodyRegistry::clear()
{
    m_bodies.clear();
    m_nextBodyId = 1;
}

int BodyRegistry::registerBody(
    const QString& name,
    const TopoDS_Shape& shape,
    int sourceFeatureId)
{
    return registerBody(name, shape, sourceFeatureId, BodyKind::Solid, -1);
}

int BodyRegistry::registerBody(
    const QString& name,
    const TopoDS_Shape& shape,
    int sourceFeatureId,
    BodyKind kind,
    int panelUid)
{
    if (shape.IsNull()) {
        return 0;
    }

    SolidBodyRecord record;
    record.bodyId = m_nextBodyId++;
    record.name = name.isEmpty() ? QStringLiteral("Body%1").arg(record.bodyId) : name;
    record.status = BodyStatus::Active;
    record.kind = kind;
    record.panelUid = panelUid;
    record.shape = shape;
    record.sourceFeatureId = sourceFeatureId;
    record.lastFeatureId = sourceFeatureId;
    m_bodies.push_back(record);
    return record.bodyId;
}

bool BodyRegistry::consumeBody(int bodyId, int consumerFeatureId)
{
    for (auto& record : m_bodies) {
        if (record.bodyId == bodyId && record.status == BodyStatus::Active) {
            record.status = BodyStatus::Consumed;
            if (consumerFeatureId >= 0) {
                record.lastFeatureId = consumerFeatureId;
            }
            return true;
        }
    }
    return false;
}

bool BodyRegistry::consumeBodyByFeature(int featureId, int consumerFeatureId)
{
    bool consumed = false;
    for (auto& record : m_bodies) {
        if (record.status == BodyStatus::Active &&
            (record.sourceFeatureId == featureId || record.lastFeatureId == featureId)) {
            record.status = BodyStatus::Consumed;
            if (consumerFeatureId >= 0) {
                record.lastFeatureId = consumerFeatureId;
            }
            consumed = true;
        }
    }
    return consumed;
}

bool BodyRegistry::setBodyStatus(int bodyId, BodyStatus status, int modifierFeatureId)
{
    for (auto& record : m_bodies) {
        if (record.bodyId == bodyId) {
            record.status = status;
            if (modifierFeatureId >= 0) {
                record.lastFeatureId = modifierFeatureId;
            }
            return true;
        }
    }
    return false;
}

bool BodyRegistry::renameBodyByPanelUid(int sourceFeatureId, int panelUid, const QString& newName)
{
    const QString trimmed = newName.trimmed();
    if (panelUid <= 0 || trimmed.isEmpty()) return false;
    for (auto& record : m_bodies) {
        if (record.status == BodyStatus::Active &&
            record.panelUid == panelUid &&
            (sourceFeatureId <= 0 || record.sourceFeatureId == sourceFeatureId)) {
            record.name = trimmed;
            return true;
        }
    }
    return false;
}

std::vector<SolidBodyRecord> BodyRegistry::activeBodies() const
{
    std::vector<SolidBodyRecord> result;
    for (const auto& record : m_bodies) {
        if (record.status == BodyStatus::Active && !record.shape.IsNull()) {
            result.push_back(record);
        }
    }
    return result;
}

std::vector<SolidBodyRecord> BodyRegistry::consumedBodies() const
{
    std::vector<SolidBodyRecord> result;
    for (const auto& record : m_bodies) {
        if (record.status == BodyStatus::Consumed) {
            result.push_back(record);
        }
    }
    return result;
}

int BodyRegistry::activeCount() const
{
    int count = 0;
    for (const auto& record : m_bodies) {
        if (record.status == BodyStatus::Active && !record.shape.IsNull()) {
            ++count;
        }
    }
    return count;
}

int BodyRegistry::consumedCount() const
{
    int count = 0;
    for (const auto& record : m_bodies) {
        if (record.status == BodyStatus::Consumed) {
            ++count;
        }
    }
    return count;
}

const SolidBodyRecord* BodyRegistry::findBody(int bodyId) const
{
    for (const auto& record : m_bodies) {
        if (record.bodyId == bodyId) {
            return &record;
        }
    }
    return nullptr;
}

const SolidBodyRecord* BodyRegistry::findActiveBodyByFeature(int featureId) const
{
    for (auto it = m_bodies.rbegin(); it != m_bodies.rend(); ++it) {
        if (it->status == BodyStatus::Active &&
            (it->sourceFeatureId == featureId || it->lastFeatureId == featureId)) {
            return &(*it);
        }
    }
    return nullptr;
}

TopoDS_Shape BodyRegistry::buildActiveCompound() const
{
    const auto active = activeBodies();
    if (active.empty()) {
        return TopoDS_Shape();
    }
    if (active.size() == 1) {
        return active.front().shape;
    }

    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    for (const auto& record : active) {
        builder.Add(compound, record.shape);
    }
    return compound;
}

} // namespace TubeCAD::Model
