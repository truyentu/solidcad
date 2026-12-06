// libs/TubeCAD.Model/src/Features/ImportedBodyFeature.cpp
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include "Core/StepStaticMutex.h"
#include "Persistence/ProjectSerializerV2Codec.h"

#include <BRepBuilderAPI_Copy.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Controller.hxx>
#include <STEPControl_Reader.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

#include <QByteArray>
#include <QFile>
#include <QFileInfo>

#include <cmath>
#include <exception>
#include <sstream>
#include <string>

namespace TubeCAD::Model {

namespace {

struct ScopedXStepUnitGuard {
    QByteArray previous;
    bool valid = false;

    ScopedXStepUnitGuard()
    {
        if (const char* cur = Interface_Static::CVal("xstep.cascade.unit"); cur && cur[0] != '\0') {
            previous = QByteArray(cur);
            valid = true;
        }
    }

    ~ScopedXStepUnitGuard()
    {
        if (valid) {
            Interface_Static::SetCVal("xstep.cascade.unit", previous.constData());
        }
    }

    ScopedXStepUnitGuard(const ScopedXStepUnitGuard&) = delete;
    ScopedXStepUnitGuard& operator=(const ScopedXStepUnitGuard&) = delete;
};

double solidVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double v = std::abs(props.Mass());
    return std::isfinite(v) ? v : 0.0;
}

bool validateSolidShape(TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    if (!TopExp_Explorer(shape, TopAbs_SOLID).More()) return false;
    if (BRepCheck_Analyzer(shape).IsValid() == Standard_True && solidVolume(shape) > 1e-9) {
        return true;
    }
    ShapeFix_Shape fixer(shape);
    fixer.SetPrecision(1e-4);
    fixer.Perform();
    const TopoDS_Shape fixed = fixer.Shape();
    if (!fixed.IsNull() && TopExp_Explorer(fixed, TopAbs_SOLID).More() &&
        BRepCheck_Analyzer(fixed).IsValid() == Standard_True && solidVolume(fixed) > 1e-9) {
        shape = fixed;
        return true;
    }
    return false;
}

} // namespace

bool StepHardwareImporter::importStepFile(const QString& path,
                                          TopoDS_Shape& outShape,
                                          QString& errorMessage)
{
    outShape = TopoDS_Shape();
    errorMessage.clear();

    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        errorMessage = QStringLiteral("STEP input path is empty.");
        return false;
    }
    const QFileInfo info(trimmed);
    if (!info.exists() || info.isDir()) {
        errorMessage = QStringLiteral("STEP file does not exist or is a directory: '%1'.").arg(trimmed);
        return false;
    }

    try {
        std::lock_guard<std::mutex> stepStaticLock(occtStepInterfaceStaticMutex());
        STEPControl_Controller::Init();
        ScopedXStepUnitGuard restoreUnit;
        if (!Interface_Static::SetCVal("xstep.cascade.unit", "MM")) {
            errorMessage = QStringLiteral("Failed to set OCCT xstep.cascade.unit to MM.");
            return false;
        }

        STEPControl_Reader reader;
        const QByteArray encoded = QFile::encodeName(trimmed);
        if (reader.ReadFile(encoded.constData()) != IFSelect_RetDone) {
            errorMessage = QStringLiteral("OCCT STEP reader failed to read file '%1'.").arg(trimmed);
            return false;
        }

        const Standard_Integer transferred = reader.TransferRoots();
        if (transferred <= 0) {
            errorMessage = QStringLiteral("STEP file '%1' contains no transferable root entities.").arg(trimmed);
            return false;
        }

        TopoDS_Shape loaded = reader.OneShape();
        if (loaded.IsNull()) {
            errorMessage = QStringLiteral("STEP file '%1' produced a null shape.").arg(trimmed);
            return false;
        }
        if (!TopExp_Explorer(loaded, TopAbs_SOLID).More()) {
            errorMessage = QStringLiteral("STEP file '%1' contains no valid B-Rep solid.").arg(trimmed);
            return false;
        }
        if (!validateSolidShape(loaded)) {
            errorMessage = QStringLiteral("STEP solid from '%1' failed B-Rep validity check.").arg(trimmed);
            return false;
        }

        outShape = loaded;
        return true;
    } catch (const Standard_Failure& ex) {
        errorMessage = QStringLiteral("OCCT STEP import error: %1")
            .arg(QString::fromLatin1(ex.GetMessageString()));
        return false;
    } catch (const std::exception& ex) {
        errorMessage = QStringLiteral("STEP import error: %1").arg(QString::fromUtf8(ex.what()));
        return false;
    }
}

bool StepHardwareImporter::importStepBytes(const QByteArray& stepBytes,
                                           TopoDS_Shape& outShape,
                                           QString& errorMessage)
{
    outShape = TopoDS_Shape();
    errorMessage.clear();

    if (stepBytes.trimmed().isEmpty()) {
        errorMessage = QStringLiteral("STEP byte buffer is empty.");
        return false;
    }

    try {
        std::lock_guard<std::mutex> stepStaticLock(occtStepInterfaceStaticMutex());
        STEPControl_Controller::Init();
        ScopedXStepUnitGuard restoreUnit;
        if (!Interface_Static::SetCVal("xstep.cascade.unit", "MM")) {
            errorMessage = QStringLiteral("Failed to set OCCT xstep.cascade.unit to MM.");
            return false;
        }

        STEPControl_Reader reader;
        std::istringstream iss(
            std::string(stepBytes.constData(), static_cast<std::size_t>(stepBytes.size())),
            std::ios::binary);
        if (reader.ReadStream("inline_memory.step", iss) != IFSelect_RetDone) {
            errorMessage = QStringLiteral("OCCT STEP stream reader failed to parse STEP bytes.");
            return false;
        }

        const Standard_Integer transferred = reader.TransferRoots();
        if (transferred <= 0) {
            errorMessage = QStringLiteral("STEP stream contains no transferable root entities.");
            return false;
        }

        TopoDS_Shape loaded = reader.OneShape();
        if (loaded.IsNull()) {
            errorMessage = QStringLiteral("STEP stream produced a null shape.");
            return false;
        }
        if (!TopExp_Explorer(loaded, TopAbs_SOLID).More()) {
            errorMessage = QStringLiteral("STEP stream contains no valid B-Rep solid.");
            return false;
        }
        if (!validateSolidShape(loaded)) {
            errorMessage = QStringLiteral("STEP solid from stream failed B-Rep validity check.");
            return false;
        }

        outShape = loaded;
        return true;
    } catch (const Standard_Failure& ex) {
        errorMessage = QStringLiteral("OCCT STEP stream import error: %1")
            .arg(QString::fromLatin1(ex.GetMessageString()));
        return false;
    } catch (const std::exception& ex) {
        errorMessage = QStringLiteral("STEP stream import error: %1").arg(QString::fromUtf8(ex.what()));
        return false;
    }
}

bool StepHardwareImporter::encodeShapeInlineBrepZ(const TopoDS_Shape& shape, QString& outBase64)
{
    return detail::encodeInlineBrepSolid(shape, outBase64);
}

ImportedBodyFeature::ImportedBodyFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("ImportedBody%1").arg(id))
{
}

ImportedBodyFeature::~ImportedBodyFeature() = default;

bool ImportedBodyFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void ImportedBodyFeature::setSourceStepPath(const QString& path)
{
    if (m_sourceStepPath != path) {
        m_sourceStepPath = path;
        m_isDirty = true;
    }
}

void ImportedBodyFeature::setImportedShape(const TopoDS_Shape& shape)
{
    m_importedShape = shape;
    m_loadedStepPath = m_sourceStepPath;
    m_isDirty = true;
}

bool ImportedBodyFeature::recompute()
{
    m_errorMessage.clear();
    m_warningMessage.clear();
    m_shape = TopoDS_Shape();

    auto fail = [this](const QString& msg) {
        m_shape = TopoDS_Shape();
        m_errorMessage = msg;
        m_isDirty = false;
        return false;
    };

    try {
        if (!m_sourceStepPath.trimmed().isEmpty()) {
            if (QFileInfo::exists(m_sourceStepPath)) {
                if (!m_importedShape.IsNull() && m_loadedStepPath == m_sourceStepPath) {
                    BRepBuilderAPI_Copy copyMaker(m_importedShape, Standard_True);
                    if (copyMaker.IsDone() && !copyMaker.Shape().IsNull()) {
                        TopoDS_Shape copy = copyMaker.Shape();
                        if (validateSolidShape(copy)) {
                            m_shape = copy;
                            m_isDirty = false;
                            return true;
                        }
                    }
                }
                TopoDS_Shape loaded;
                QString err;
                if (!StepHardwareImporter::importStepFile(m_sourceStepPath, loaded, err)) {
                    return fail(err);
                }
                m_importedShape = loaded;
                m_loadedStepPath = m_sourceStepPath;
                m_shape = loaded;
                m_isDirty = false;
                return true;
            }
            if (!m_importedShape.IsNull()) {
                BRepBuilderAPI_Copy copyMaker(m_importedShape, Standard_True);
                if (copyMaker.IsDone() && !copyMaker.Shape().IsNull()) {
                    m_warningMessage = QStringLiteral("WARN_STEP_SOURCE_MISSING: Using cached solid for '%1'")
                        .arg(m_sourceStepPath);
                    m_shape = copyMaker.Shape();
                    m_isDirty = false;
                    return true;
                }
            }
            m_warningMessage = QStringLiteral("WARN_STEP_SOURCE_MISSING: '%1'").arg(m_sourceStepPath);
            return fail(QStringLiteral("Source STEP file not found: '%1'").arg(m_sourceStepPath));
        }

        if (m_importedShape.IsNull()) {
            return fail(QStringLiteral("ImportedBody requires either a source STEP path or imported shape"));
        }

        BRepBuilderAPI_Copy copyMaker(m_importedShape, Standard_True);
        if (!copyMaker.IsDone() || copyMaker.Shape().IsNull()) {
            return fail(QStringLiteral("Failed to copy imported solid shape"));
        }
        TopoDS_Shape copy = copyMaker.Shape();
        if (!validateSolidShape(copy)) {
            return fail(QStringLiteral("Imported shape contains no valid B-Rep solid"));
        }
        m_shape = copy;
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("OCCT ImportedBody error: %1").arg(ex.GetMessageString()));
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
