// libs/TubeCAD.Model/src/Documents/AssemblyDocument.cpp
#include <TubeCAD/Model/Documents/AssemblyDocument.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

#include <BRepBuilderAPI_Transform.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <STEPControl_Writer.hxx>
#include <StlAPI_Writer.hxx>

namespace TubeCAD::Model {

AssemblyDocument::AssemblyDocument(QObject* parent)
    : IDocument(parent)
{
}

AssemblyDocument::~AssemblyDocument() = default;

void AssemblyDocument::setName(const QString& name) {
    if (m_name != name) {
        m_name = name;
        emit nameChanged(name);
        setModified(true);
    }
}

void AssemblyDocument::setModified(bool modified) {
    if (m_isModified != modified) {
        m_isModified = modified;
        if (modified) {
            emit this->modified();
        }
    }
}

bool AssemblyDocument::save() {
    if (m_filePath.isEmpty()) {
        return false;
    }
    return saveAs(m_filePath);
}

bool AssemblyDocument::saveAs(const QString& path) {
    QJsonObject root;
    root["name"] = m_name;
    root["type"] = "assembly";

    // Save components
    QJsonArray componentsArray;
    for (const auto& comp : m_components) {
        QJsonObject compObj;
        compObj["id"] = comp.id;
        compObj["name"] = comp.name;
        compObj["partPath"] = comp.partPath;
        compObj["isFixed"] = comp.isFixed;
        compObj["isSuppressed"] = comp.isSuppressed;

        // Save transform (translation part)
        auto trans = comp.transform.getTranslation();
        QJsonArray transArray;
        transArray.append(trans.x());
        transArray.append(trans.y());
        transArray.append(trans.z());
        compObj["translation"] = transArray;

        componentsArray.append(compObj);
    }
    root["components"] = componentsArray;

    // Save constraints
    QJsonArray constraintsArray;
    for (const auto& constraint : m_constraints) {
        QJsonObject cObj;
        cObj["id"] = constraint->id();
        cObj["name"] = constraint->name();
        cObj["type"] = constraint->typeName();

        QJsonObject e1;
        e1["componentId"] = constraint->entity1().componentId;
        e1["entityType"] = constraint->entity1().entityType;
        e1["entityIndex"] = constraint->entity1().entityIndex;
        cObj["entity1"] = e1;

        QJsonObject e2;
        e2["componentId"] = constraint->entity2().componentId;
        e2["entityType"] = constraint->entity2().entityType;
        e2["entityIndex"] = constraint->entity2().entityIndex;
        cObj["entity2"] = e2;

        constraintsArray.append(cObj);
    }
    root["constraints"] = constraintsArray;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }

    file.write(QJsonDocument(root).toJson());
    file.close();

    m_filePath = path;
    setModified(false);
    emit saved();
    return true;
}

bool AssemblyDocument::load(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (!doc.isObject()) {
        return false;
    }

    QJsonObject root = doc.object();
    m_name = root["name"].toString("Untitled Assembly");

    // Load components
    m_components.clear();
    QJsonArray componentsArray = root["components"].toArray();
    for (const auto& compVal : componentsArray) {
        QJsonObject compObj = compVal.toObject();
        AssemblyComponent comp;
        comp.id = compObj["id"].toInt();
        comp.name = compObj["name"].toString();
        comp.partPath = compObj["partPath"].toString();
        comp.isFixed = compObj["isFixed"].toBool();
        comp.isSuppressed = compObj["isSuppressed"].toBool();

        QJsonArray transArray = compObj["translation"].toArray();
        if (transArray.size() == 3) {
            comp.transform = Geometry::Matrix4::translation(
                transArray[0].toDouble(),
                transArray[1].toDouble(),
                transArray[2].toDouble()
            );
        }

        m_components.push_back(comp);
        if (comp.id >= m_nextComponentId) {
            m_nextComponentId = comp.id + 1;
        }
    }

    m_filePath = path;
    setModified(false);
    emit loaded();
    return true;
}

bool AssemblyDocument::exportSTEP(const QString& path) const {
    // Rebuild shape before export
    const_cast<AssemblyDocument*>(this)->rebuildShape();
    if (m_combinedShape.IsNull()) {
        return false;
    }

    STEPControl_Writer writer;
    writer.Transfer(m_combinedShape, STEPControl_AsIs);
    return writer.Write(path.toStdString().c_str()) == IFSelect_RetDone;
}

bool AssemblyDocument::exportSTL(const QString& path) const {
    // Rebuild shape before export
    const_cast<AssemblyDocument*>(this)->rebuildShape();
    if (m_combinedShape.IsNull()) {
        return false;
    }

    StlAPI_Writer writer;
    return writer.Write(m_combinedShape, path.toStdString().c_str());
}

int AssemblyDocument::insertPart(const QString& partPath, const Geometry::Matrix4& transform) {
    AssemblyComponent comp;
    comp.id = m_nextComponentId++;
    comp.name = QString("Component %1").arg(comp.id);
    comp.partPath = partPath;
    comp.transform = transform;

    m_components.push_back(comp);
    setModified(true);
    emit componentAdded(comp.id);
    return comp.id;
}

int AssemblyDocument::insertPart(PartDocument* part, const Geometry::Matrix4& transform) {
    AssemblyComponent comp;
    comp.id = m_nextComponentId++;
    comp.name = part->name();
    comp.partPath = part->filePath();
    comp.partDocument = part;
    comp.transform = transform;

    m_components.push_back(comp);
    setModified(true);
    emit componentAdded(comp.id);
    return comp.id;
}

bool AssemblyDocument::removeComponent(int componentId) {
    for (auto it = m_components.begin(); it != m_components.end(); ++it) {
        if (it->id == componentId) {
            m_components.erase(it);
            setModified(true);
            emit componentRemoved(componentId);
            return true;
        }
    }
    return false;
}

AssemblyComponent* AssemblyDocument::component(int id) {
    for (auto& comp : m_components) {
        if (comp.id == id) {
            return &comp;
        }
    }
    return nullptr;
}

const AssemblyComponent* AssemblyDocument::component(int id) const {
    for (const auto& comp : m_components) {
        if (comp.id == id) {
            return &comp;
        }
    }
    return nullptr;
}

void AssemblyDocument::moveComponent(int componentId, const Geometry::Matrix4& transform) {
    if (auto* comp = component(componentId)) {
        comp->transform = transform;
        setModified(true);
        emit componentMoved(componentId);
    }
}

void AssemblyDocument::setComponentFixed(int componentId, bool fixed) {
    if (auto* comp = component(componentId)) {
        comp->isFixed = fixed;
        setModified(true);
    }
}

int AssemblyDocument::addConstraint(std::unique_ptr<AssemblyConstraint> constraint) {
    constraint->setId(m_nextConstraintId++);
    int id = constraint->id();
    m_constraints.push_back(std::move(constraint));
    setModified(true);
    emit constraintAdded(id);
    return id;
}

bool AssemblyDocument::removeConstraint(int constraintId) {
    for (auto it = m_constraints.begin(); it != m_constraints.end(); ++it) {
        if ((*it)->id() == constraintId) {
            m_constraints.erase(it);
            setModified(true);
            emit constraintRemoved(constraintId);
            return true;
        }
    }
    return false;
}

AssemblyConstraint* AssemblyDocument::constraint(int id) {
    for (auto& c : m_constraints) {
        if (c->id() == id) {
            return c.get();
        }
    }
    return nullptr;
}

bool AssemblyDocument::solveConstraints() {
    // TODO: Implement constraint solver
    // For now, just check if all constraints are satisfied
    bool allSatisfied = true;
    for (const auto& c : m_constraints) {
        if (!c->isSuppressed() && !c->isSatisfied()) {
            allSatisfied = false;
            break;
        }
    }

    emit solveCompleted(allSatisfied);
    return allSatisfied;
}

void AssemblyDocument::rebuildShape() {
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);

    for (const auto& comp : m_components) {
        if (comp.isSuppressed) continue;
        if (!comp.partDocument) continue;

        const TopoDS_Shape& partShape = comp.partDocument->shape();
        if (partShape.IsNull()) continue;

        // Transform the part shape
        BRepBuilderAPI_Transform transform(partShape, comp.transform.toOcct(), true);
        if (transform.IsDone()) {
            builder.Add(compound, transform.Shape());
        }
    }

    m_combinedShape = compound;
}

} // namespace TubeCAD::Model
