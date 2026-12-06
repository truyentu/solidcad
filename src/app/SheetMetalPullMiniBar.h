// src/app/SheetMetalPullMiniBar.h
// Q2 (DEC-SC-036): Default-on On-Canvas Sheet-Metal Direct Pull Mini-Bar (UP-04)
// [Pull Flange | Add Hem | Break Corner | Flip], toggleable in Workspace Panels menu.
#pragma once

#include <QFrame>
#include <QPoint>

class QPushButton;

namespace TubeCAD::AppShell {

class SheetMetalPullMiniBar final : public QFrame {
    Q_OBJECT

public:
    explicit SheetMetalPullMiniBar(QWidget* parent = nullptr);

    void setEnabledByPreference(bool enabled);
    bool isEnabledByPreference() const noexcept { return m_enabledByPreference; }
    void setDarkTheme(bool dark);

    void showNearViewportCenter(const QRect& parentRect);
    void showAtViewportPoint(const QPoint& pos, const QRect& parentRect);

signals:
    void pullFlangeRequested();
    void addHemRequested();
    void breakCornerRequested();
    void flipDirectionRequested();

private:
    void applyThemeStyle();

    QPushButton* m_pullBtn = nullptr;
    QPushButton* m_hemBtn = nullptr;
    QPushButton* m_breakBtn = nullptr;
    QPushButton* m_flipBtn = nullptr;
    bool m_enabledByPreference = true; // Q2: enabled by default
    bool m_darkTheme = false;
};

} // namespace TubeCAD::AppShell
