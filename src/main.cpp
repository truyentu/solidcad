/**
 * @file main.cpp
 * @brief TubeCAD - Phần Mềm Kỹ Thuật Ngược Ống Dẫn
 *
 * Entry point cho ứng dụng Qt + VTK
 */

#include <QApplication>
#include <QFileInfo>
#include <QStringList>
#include <QSurfaceFormat>
#include <QTimer>
#include <QVTKOpenGLNativeWidget.h>

#include "app/MainWindow.h"

int main(int argc, char* argv[])
{
    // QUAN TRỌNG: Thiết lập Surface Format TRƯỚC khi tạo QApplication
    // Điều này cần thiết cho VTK OpenGL rendering và Depth Peeling
    QSurfaceFormat::setDefaultFormat(QVTKOpenGLNativeWidget::defaultFormat());

    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("Fusion"));

    app.setApplicationName("TubeCAD");
    app.setApplicationVersion("1.0.0");
    app.setOrganizationName("TubeCAD");
    app.setOrganizationDomain("tubecad.local");

    MainWindow window;
    window.show();

    const QStringList args = app.arguments();
    if (args.size() > 1) {
        const QString candidate = args.at(1);
        const QFileInfo info(candidate);
        if (info.exists() && info.isFile()) {
            const QString absPath = info.absoluteFilePath();
            if (candidate.endsWith(QStringLiteral(".stl"), Qt::CaseInsensitive)) {
                QTimer::singleShot(250, &window, [&window, absPath]() {
                    window.loadStlFile(absPath);
                });
            } else if (candidate.endsWith(QStringLiteral(".tcproj"), Qt::CaseInsensitive) ||
                       candidate.endsWith(QStringLiteral(".tubeproj"), Qt::CaseInsensitive)) {
                QTimer::singleShot(250, &window, [&window, absPath]() {
                    window.openProjectFile(absPath);
                });
            }
        }
    }

    return app.exec();
}
