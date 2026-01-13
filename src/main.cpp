/**
 * @file main.cpp
 * @brief TubeCAD - Phần Mềm Kỹ Thuật Ngược Ống Dẫn
 *
 * Entry point cho ứng dụng Qt + VTK
 */

#include <QApplication>
#include <QSurfaceFormat>
#include <QVTKOpenGLNativeWidget.h>

#include "app/MainWindow.h"

int main(int argc, char* argv[])
{
    // QUAN TRỌNG: Thiết lập Surface Format TRƯỚC khi tạo QApplication
    // Điều này cần thiết cho VTK OpenGL rendering và Depth Peeling
    QSurfaceFormat::setDefaultFormat(QVTKOpenGLNativeWidget::defaultFormat());

    // Tạo Qt Application
    QApplication app(argc, argv);

    // Application metadata
    app.setApplicationName("TubeCAD");
    app.setApplicationVersion("1.0.0");
    app.setOrganizationName("TubeCAD");
    app.setOrganizationDomain("tubecad.local");

    // Tạo và hiển thị Main Window
    MainWindow window;
    window.setWindowTitle("TubeCAD - Phần Mềm Kỹ Thuật Ngược Ống Dẫn");
    window.resize(1400, 900);
    window.show();

    // Event loop
    return app.exec();
}
