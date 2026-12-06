// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ThemeManager.h
#pragma once

#include <QIcon>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

class QApplication;
class QWidget;

namespace TubeCAD::UI {

enum class FusionTheme {
    PhotoBoothLight,
    DarkSky
};

class ThemeManager : public QObject {
    Q_OBJECT

public:
    explicit ThemeManager(QObject* parent = nullptr);
    ~ThemeManager() override = default;

    QString stylesheetFor(FusionTheme theme) const;
    bool applyTheme(QWidget* rootWidget, FusionTheme theme);
    bool applyThemeToApp(QApplication* app, FusionTheme theme);

    FusionTheme currentTheme() const { return m_currentTheme; }
    void toggleTheme(QWidget* rootWidget);
    void toggleThemeForApp(QApplication* app);

    static QString themeDisplayName(FusionTheme theme);
    static QIcon fusionIcon(const QString& iconName, int sizePx = 24);
    static QStringList availableFusionIconNames();

signals:
    void themeChanged(TubeCAD::UI::FusionTheme theme);

private:
    FusionTheme m_currentTheme = FusionTheme::PhotoBoothLight;
};

} // namespace TubeCAD::UI

Q_DECLARE_METATYPE(TubeCAD::UI::FusionTheme)
