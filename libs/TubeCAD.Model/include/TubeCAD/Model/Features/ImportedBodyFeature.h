// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ImportedBodyFeature.h
#pragma once

#include "IFeature.h"

#include <QByteArray>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

/**
 * @brief Layer-2 headless STEP solid importer with RAII mm unit normalization (M3-05 / Web-P2).
 */
class StepHardwareImporter {
public:
    static bool importStepFile(const QString& path,
                               TopoDS_Shape& outShape,
                               QString& errorMessage);

    static bool importStepBytes(const QByteArray& stepBytes,
                                TopoDS_Shape& outShape,
                                QString& errorMessage);

    static bool encodeShapeInlineBrepZ(const TopoDS_Shape& shape,
                                       QString& outBase64);
};

/**
 * @brief Feature representing an external STEP hardware solid imported into PartDocument.
 *
 * Persists sourceStepPath in .tcproj v2 so reopening automatically reloads the solid
 * when available and degrades cleanly with a warning if the external STEP file is missing.
 */
class ImportedBodyFeature : public IFeature {
public:
    explicit ImportedBodyFeature(int id);
    ~ImportedBodyFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("ImportedBodyFeature"); }
    std::vector<int> dependencies() const override { return {}; }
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

    // === Parameters ===
    void setSourceStepPath(const QString& path);
    QString sourceStepPath() const { return m_sourceStepPath; }

    void setImportedShape(const TopoDS_Shape& shape);
    const TopoDS_Shape& importedShape() const { return m_importedShape; }

    QString warningMessage() const { return m_warningMessage; }

private:
    int m_id = 0;
    QString m_name;
    QString m_errorMessage;
    QString m_warningMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    QString m_sourceStepPath;
    QString m_loadedStepPath;
    TopoDS_Shape m_importedShape;
    TopoDS_Shape m_shape;
};

} // namespace TubeCAD::Model
