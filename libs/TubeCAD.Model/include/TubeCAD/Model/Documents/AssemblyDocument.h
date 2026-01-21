// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/AssemblyDocument.h
#pragma once

#include "IDocument.h"
#include <TubeCAD/Geometry/Math/Matrix4.h>
#include <TubeCAD/Model/Assembly/AssemblyConstraint.h>
#include <TopoDS_Shape.hxx>
#include <vector>
#include <memory>

namespace TubeCAD::Model {

class PartDocument;

/**
 * @brief Represents a component in an assembly
 */
struct AssemblyComponent {
    int id = 0;
    QString name;
    QString partPath;           // Path to PartDocument
    PartDocument* partDocument = nullptr; // Loaded document (may be null if not loaded)
    Geometry::Matrix4 transform; // Position/orientation in assembly
    bool isFixed = false;       // If true, component cannot be moved by solver
    bool isSuppressed = false;
};

/**
 * @brief Assembly document - contains positioned parts and constraints
 */
class AssemblyDocument : public IDocument {
    Q_OBJECT

public:
    explicit AssemblyDocument(QObject* parent = nullptr);
    ~AssemblyDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Assembly; }
    QString typeName() const override { return "Assembly"; }

    QString name() const override { return m_name; }
    void setName(const QString& name) override;

    QString filePath() const override { return m_filePath; }
    void setFilePath(const QString& path) override { m_filePath = path; }

    bool isModified() const override { return m_isModified; }
    void setModified(bool modified) override;

    bool save() override;
    bool saveAs(const QString& path) override;
    bool load(const QString& path) override;

    bool exportSTEP(const QString& path) const override;
    bool exportSTL(const QString& path) const override;

    // === Component Management ===
    int insertPart(const QString& partPath,
                   const Geometry::Matrix4& transform = Geometry::Matrix4::identity());
    int insertPart(PartDocument* part,
                   const Geometry::Matrix4& transform = Geometry::Matrix4::identity());
    bool removeComponent(int componentId);
    AssemblyComponent* component(int id);
    const AssemblyComponent* component(int id) const;
    std::vector<AssemblyComponent>& components() { return m_components; }
    const std::vector<AssemblyComponent>& components() const { return m_components; }
    void moveComponent(int componentId, const Geometry::Matrix4& transform);
    void setComponentFixed(int componentId, bool fixed);

    // === Constraints ===
    int addConstraint(std::unique_ptr<AssemblyConstraint> constraint);
    bool removeConstraint(int constraintId);
    AssemblyConstraint* constraint(int id);
    const std::vector<std::unique_ptr<AssemblyConstraint>>& constraints() const { return m_constraints; }
    bool solveConstraints();

    // === Combined Shape ===
    const TopoDS_Shape& shape() const { return m_combinedShape; }
    void rebuildShape();

signals:
    void componentAdded(int componentId);
    void componentRemoved(int componentId);
    void componentMoved(int componentId);
    void constraintAdded(int constraintId);
    void constraintRemoved(int constraintId);
    void solveCompleted(bool success);

private:
    QString m_name = "Untitled Assembly";
    QString m_filePath;
    bool m_isModified = false;

    std::vector<AssemblyComponent> m_components;
    std::vector<std::unique_ptr<AssemblyConstraint>> m_constraints;

    TopoDS_Shape m_combinedShape;

    int m_nextComponentId = 1;
    int m_nextConstraintId = 1;
};

} // namespace TubeCAD::Model
