#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSurfaceFormat>
#include <QVTKOpenGLNativeWidget.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkNew.h>
#include <vtkVersion.h>
#include <Eigen/Core>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepGProp.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Version.hxx>
#include <windows.h>
#include <psapi.h>
#include <cmath>
#include <iostream>
#include <vector>

static QString canonical(const QString& path) {
    return QDir::fromNativeSeparators(QFileInfo(path).canonicalFilePath());
}
static bool within(const QString& path, const QString& root) {
    return !root.isEmpty() && path.startsWith(root + '/', Qt::CaseInsensitive);
}
int main(int argc, char** argv) {
    if (argc != 3) return 4;
    QSurfaceFormat::setDefaultFormat(QVTKOpenGLNativeWidget::defaultFormat());
    QApplication app(argc, argv);
    const QString root = canonical(QString::fromLocal8Bit(argv[1]));
    const QString windowsRoot = canonical(qEnvironmentVariable("SystemRoot"));
    const QString expected = QString::fromLocal8Bit(argv[2]);
    const QString vtkRuntime = QString::fromLatin1(vtkVersion::GetVTKVersion());
    vtkNew<vtkGenericOpenGLRenderWindow> renderWindow;
    QVTKOpenGLNativeWidget widget;
    widget.setRenderWindow(renderWindow);
    // No show(), Render() or event loop: rendering belongs to baseline GUI acceptance.
    const auto box = BRepPrimAPI_MakeBox(1.0, 2.0, 3.0).Shape();
    GProp_GProps props;
    BRepGProp::VolumeProperties(box, props);
    const double volume = props.Mass();
    const double dot = Eigen::Vector3d(1,2,3).dot(Eigen::Vector3d(4,5,6));
    const bool geometry = BRepCheck_Analyzer(box).IsValid() &&
        std::isfinite(volume) && std::abs(volume - 6.0) <= 1e-9 &&
        std::isfinite(dot) && std::abs(dot - 32.0) <= 1e-12;
    QJsonArray paths, foreign, missing;
    DWORD needed = 0;
    bool modulesOk = EnumProcessModules(GetCurrentProcess(), nullptr, 0, &needed) != 0;
    std::vector<HMODULE> modules(needed / sizeof(HMODULE) + 32);
    const DWORD capacity = static_cast<DWORD>(modules.size() * sizeof(HMODULE));
    modulesOk = modulesOk &&
        EnumProcessModules(GetCurrentProcess(), modules.data(), capacity, &needed) &&
        needed <= capacity;
    if (modulesOk) {
        for (size_t i = 0; i < needed / sizeof(HMODULE); ++i) {
            wchar_t buf[32768];
            const DWORD n = GetModuleFileNameW(modules[i], buf, 32768);
            if (n == 0 || n >= 32768) { modulesOk = false; break; }
            const QString path = canonical(QString::fromWCharArray(buf, static_cast<int>(n)));
            paths.append(path);
            if (path.isEmpty() || (!within(path, root) && !within(path, windowsRoot)))
                foreign.append(path);
        }
    }
    const QStringList required = {
        "Qt6Core.dll","Qt6Gui.dll","Qt6Widgets.dll","Qt6OpenGL.dll","Qt6OpenGLWidgets.dll",
        "vtkCommonCore-9.3.dll","vtkGUISupportQt-9.3.dll","vtkRenderingOpenGL2-9.3.dll",
        "TKernel.dll","TKMath.dll","TKPrim.dll","tbb12_debug.dll",
        "tbbmalloc_debug.dll","jemalloc.dll","qoffscreen.dll"
    };
    for (const QString& dll : required) {
        bool found = false;
        for (const auto& item : paths) {
            const auto path = item.toString();
            if (QFileInfo(path).fileName().compare(dll, Qt::CaseInsensitive) == 0 &&
                within(path, root)) found = true;
        }
        if (!found) missing.append(dll);
    }
    const bool fixedVersions = QString::fromLatin1(qVersion()) == "6.8.3" &&
        QString::fromLatin1(OCC_VERSION_COMPLETE) == "7.9.0" &&
        EIGEN_WORLD_VERSION == 3 && EIGEN_MAJOR_VERSION == 4 && EIGEN_MINOR_VERSION == 0;
    const bool baseOk = geometry && fixedVersions && modulesOk &&
        foreign.isEmpty() && missing.isEmpty() && vtkRuntime == "9.3.1" &&
        QApplication::platformName() == "offscreen";
    const bool versionOk = vtkRuntime == expected;
    const int code = !baseOk ? 2 : (!versionOk ? 3 : 0);
    QJsonObject report{{"result",code == 0 ? "PASS" : "FAIL"},
        {"reason",!baseOk ? "SDK_CONTRACT_FAILED" : (!versionOk ? "VERSION_MISMATCH" : "OK")},
        {"exit",code},{"sdkRoot",root},{"qtRuntime",QString::fromLatin1(qVersion())},
        {"vtkRuntime",vtkRuntime},{"occtHeaders",QString::fromLatin1(OCC_VERSION_COMPLETE)},
        {"volume",volume},{"eigenDot",dot},{"expectedVtk",expected},
        {"modulesOk",modulesOk},{"modules",paths},
        {"foreignModules",foreign},{"missingPrivateModules",missing}};
    std::cout << QJsonDocument(report).toJson(QJsonDocument::Compact).constData() << '\n';
    return code;
}
