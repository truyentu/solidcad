// libs/TubeCAD.UI/src/Shell/ThemeManager.cpp
#include <TubeCAD/UI/Shell/ThemeManager.h>

#include "FusionSvgRenderer.h"

#include <QApplication>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QPair>
#include <QPixmap>
#include <QWidget>

#include <algorithm>
#include <mutex>

static void tubecadEnsureFusionResourcesInitialized() {
    static std::once_flag initFlag;
    std::call_once(initFlag, []() {
        Q_INIT_RESOURCE(tubecad_fusion);
    });
}

namespace {

QString normalizeIconResourcePath(const QString& iconName) {
    QString trimmed = iconName.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QStringLiteral(":/"))) {
        return trimmed;
    }
    if (!trimmed.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)) {
        trimmed.append(QStringLiteral(".svg"));
    }
    return QStringLiteral(":/icons/fusion/") + trimmed;
}

} // namespace

namespace TubeCAD::UI {

ThemeManager::ThemeManager(QObject* parent)
    : QObject(parent)
{
    tubecadEnsureFusionResourcesInitialized();
}

QString ThemeManager::stylesheetFor(FusionTheme theme) const {
    tubecadEnsureFusionResourcesInitialized();
    const QString resourcePath = (theme == FusionTheme::DarkSky)
        ? QStringLiteral(":/themes/fusion_dark_sky.qss")
        : QStringLiteral(":/themes/fusion_photo_booth.qss");

    QFile qssFile(resourcePath);
    if (!qssFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(qssFile.readAll());
}

bool ThemeManager::applyTheme(QWidget* rootWidget, FusionTheme theme) {
    if (rootWidget == nullptr) {
        return false;
    }
    const QString qss = stylesheetFor(theme);
    if (qss.isEmpty()) {
        return false;
    }
    rootWidget->setStyleSheet(qss);
    const bool changed = (m_currentTheme != theme);
    m_currentTheme = theme;
    if (changed) {
        emit themeChanged(m_currentTheme);
    }
    return true;
}

bool ThemeManager::applyThemeToApp(QApplication* app, FusionTheme theme) {
    if (app == nullptr) {
        return false;
    }
    const QString qss = stylesheetFor(theme);
    if (qss.isEmpty()) {
        return false;
    }
    app->setStyleSheet(qss);
    const bool changed = (m_currentTheme != theme);
    m_currentTheme = theme;
    if (changed) {
        emit themeChanged(m_currentTheme);
    }
    return true;
}

void ThemeManager::toggleTheme(QWidget* rootWidget) {
    const FusionTheme next = (m_currentTheme == FusionTheme::PhotoBoothLight)
        ? FusionTheme::DarkSky
        : FusionTheme::PhotoBoothLight;
    if (rootWidget != nullptr) {
        applyTheme(rootWidget, next);
        return;
    }
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        applyThemeToApp(app, next);
        return;
    }
    m_currentTheme = next;
    emit themeChanged(m_currentTheme);
}

void ThemeManager::toggleThemeForApp(QApplication* app) {
    const FusionTheme next = (m_currentTheme == FusionTheme::PhotoBoothLight)
        ? FusionTheme::DarkSky
        : FusionTheme::PhotoBoothLight;
    applyThemeToApp(app, next);
}

QString ThemeManager::themeDisplayName(FusionTheme theme) {
    return (theme == FusionTheme::DarkSky)
        ? QStringLiteral("Dark Sky")
        : QStringLiteral("Photo Booth");
}

QIcon ThemeManager::fusionIcon(const QString& iconName, int sizePx) {
    tubecadEnsureFusionResourcesInitialized();
    const int clampedSize = std::clamp(sizePx, 8, 512);
    const QString resourcePath = normalizeIconResourcePath(iconName);

    // Cache CPU-side 2x QImages (thread-safe and safe across QGuiApplication teardown).
    static std::mutex cacheMutex;
    static QHash<QPair<QString, int>, QImage> imageCache;
    const QPair<QString, int> cacheKey(resourcePath, clampedSize);
    QImage img2x;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        img2x = imageCache.value(cacheKey);
    }

    if (img2x.isNull() && !resourcePath.isEmpty() && QFile::exists(resourcePath)) {
        if (QImageReader::supportedImageFormats().contains("svg")) {
            QIcon nativeIcon(resourcePath);
            if (!nativeIcon.pixmap(clampedSize, clampedSize).isNull()) {
                return nativeIcon;
            }
        }
        img2x = Detail::renderSvgResourceToImage(resourcePath, clampedSize * 2);
        if (!img2x.isNull()) {
            std::lock_guard<std::mutex> lock(cacheMutex);
            imageCache.insert(cacheKey, img2x);
        }
    }

    if (!img2x.isNull()) {
        return Detail::makeHiDpiIconFrom2xImage(img2x, clampedSize);
    }

    return Detail::buildFallbackFusionIcon(clampedSize);
}

QStringList ThemeManager::availableFusionIconNames() {
    return {
        QStringLiteral("import_stl"),
        QStringLiteral("import_step"),
        QStringLiteral("crop_box"),
        QStringLiteral("align_321"),
        QStringLiteral("fit_plane"),
        QStringLiteral("fit_cylinder"),
        QStringLiteral("live_slice"),
        QStringLiteral("sketch_new"),
        QStringLiteral("sketch_finish"),
        QStringLiteral("extrude"),
        QStringLiteral("cut_extrude"),
        QStringLiteral("revolve"),
        QStringLiteral("fillet"),
        QStringLiteral("chamfer"),
        QStringLiteral("tube_route"),
        QStringLiteral("tube_notch"),
        QStringLiteral("measure"),
        QStringLiteral("export_pack"),
        QStringLiteral("theme_toggle")
    };
}

} // namespace TubeCAD::UI
