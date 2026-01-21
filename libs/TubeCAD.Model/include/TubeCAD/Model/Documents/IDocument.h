// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/IDocument.h
#pragma once

#include <QString>
#include <QObject>

namespace TubeCAD::Model {

/**
 * @brief Document type enumeration
 */
enum class DocumentType {
    Part,
    Assembly,
    Drawing
};

/**
 * @brief Base interface for all documents
 */
class IDocument : public QObject {
    Q_OBJECT

public:
    explicit IDocument(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~IDocument() = default;

    virtual DocumentType type() const = 0;
    virtual QString typeName() const = 0;

    virtual QString name() const = 0;
    virtual void setName(const QString& name) = 0;

    virtual QString filePath() const = 0;
    virtual void setFilePath(const QString& path) = 0;

    virtual bool isModified() const = 0;
    virtual void setModified(bool modified) = 0;

    virtual bool save() = 0;
    virtual bool saveAs(const QString& path) = 0;
    virtual bool load(const QString& path) = 0;

    virtual bool exportSTEP(const QString& path) const = 0;
    virtual bool exportSTL(const QString& path) const = 0;

signals:
    void modified();
    void saved();
    void loaded();
    void nameChanged(const QString& name);
};

} // namespace TubeCAD::Model
