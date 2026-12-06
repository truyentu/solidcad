// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SolidWorksHudWidgets.h
#pragma once

#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/ViewOrientationMath.h>

#include <QFrame>
#include <QPolygonF>
#include <QString>
#include <QStringList>
#include <utility>
#include <vector>

class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QHBoxLayout;
class QGridLayout;

namespace TubeCAD::UI {

struct BreadcrumbNodeItem {
    QString kind; // "body", "feature", "sketch", "plane"
    int id = -1;
    QString label;
    bool active = false;
};

struct ShortcutCommandEntry {
    QString id;
    QString label;
    QString iconName;
    QString keywords;
};

// INS-SW-01 F02 & F03: Top-Left Persistent 3D ViewCube + Normal To / Flip 180° Quick Pill
class ViewCubeOverlayWidget : public QFrame {
    Q_OBJECT
public:
    explicit ViewCubeOverlayWidget(QWidget* parent = nullptr);

    void setCameraOrientation(const Geometry::Vector3& eyeDir, const Geometry::Vector3& viewUp);
    void setNormalFlipSign(int flipSign);
    void setDarkTheme(bool dark);
    void setCompactTriadMode(bool compact);
    bool isCompactTriadMode() const { return m_compactTriad; }

signals:
    void viewSelected(const QString& viewId);
    void roll90Requested(bool clockwise);
    void normalToRequested();
    void spacebarPaletteRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct HitRegion {
        QString viewId;
        QString label;
        QPolygonF poly;
        double depth = 0.0;
        int kind = 0; // 0=face, 1=edge, 2=corner
    };
    void paintCompactTriad(QPainter& p);
    void rebuildHitRegions();
    Geometry::Vector3 m_eyeDir = Geometry::Vector3(1.0, 1.0, 1.0).normalized();
    Geometry::Vector3 m_viewUp = Geometry::Vector3::unitY();
    int m_flipSign = 1;
    bool m_dark = false;
    bool m_compactTriad = false;
    bool m_triadHovered = false;
    int m_hoverIdx = -1;
    std::vector<HitRegion> m_regions;
    QToolButton* m_ccwBtn = nullptr;
    QToolButton* m_isoBtn = nullptr;
    QToolButton* m_cwBtn = nullptr;
    QPushButton* m_normalBtn = nullptr;
};

class SelectionBreadcrumbBar : public QFrame {
    Q_OBJECT
public:
    explicit SelectionBreadcrumbBar(QWidget* parent = nullptr);
    void setChain(const std::vector<BreadcrumbNodeItem>& nodes);
    bool hasChain() const { return !m_nodes.empty(); }
    void moveNearPointClamped(const QPoint& pt, const QRect& bounds);
    void dockAtTopLeft();
    void setDarkTheme(bool dark);
signals:
    void breadcrumbActivated(const QString& kind, int id);
private:
    std::vector<BreadcrumbNodeItem> m_nodes;
    QHBoxLayout* m_layout = nullptr;
    bool m_dark = false;
};

// INS-SW-01 F04 & F05: Spacebar Orientation Palette + 26-Facet 3D View Selector Cube
class SpacebarOrientationOverlay : public QFrame {
    Q_OBJECT
public:
    explicit SpacebarOrientationOverlay(QWidget* parent = nullptr);

    void setAxonometricMode(Model::AxonometricMode mode);
    Model::AxonometricMode axonometricMode() const { return m_axoMode; }
    bool isPinned() const { return m_pinned; }
    void setSavedViewNames(const QStringList& names);

signals:
    void standardViewPicked(const QString& viewId);
    void axonometricModeChanged(Model::AxonometricMode mode);
    void normalToClicked();
    void prevViewClicked();
    void saveNamedViewRequested();
    void savedViewClicked(int index);
    void closeRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    struct CubeZone {
        QString viewId;
        QString title;
        QPolygonF poly;
        bool isPaddle = false;
        bool isCornerOrEdge = false;
    };
    void buildSelectorZones();
    void updateModeButtons();

    Model::AxonometricMode m_axoMode = Model::AxonometricMode::Isometric;
    bool m_pinned = false;
    int m_hoverZone = -1;
    std::vector<CubeZone> m_zones;

    QFrame* m_paletteCard = nullptr;
    QToolButton* m_pinBtn = nullptr;
    QPushButton* m_isoModeBtn = nullptr;
    QPushButton* m_dimModeBtn = nullptr;
    QPushButton* m_triModeBtn = nullptr;
    QHBoxLayout* m_savedRow = nullptr;
};

// INS-SW-01 F06 & F07: S-Key Cursor Shortcut Bar + Search All Commands
class ShortcutBarPopup : public QFrame {
    Q_OBJECT
public:
    explicit ShortcutBarPopup(QWidget* parent = nullptr);

    void openForMode(
        const QString& modeTitle,
        const std::vector<ShortcutCommandEntry>& modeShortcuts,
        const std::vector<ShortcutCommandEntry>& allCommands,
        const QPoint& cursorInParent,
        const QRect& parentBounds);
    void prependModeShortcut(const ShortcutCommandEntry& entry);
    void setDarkTheme(bool dark);
signals:
    void commandTriggered(const QString& commandId);
    void pinCommandRequested(const QString& commandId);
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
private:
    void rebuildGrid(const QString& filterText);
    void moveSelectionBy(int delta);
    QLabel* m_hdrLabel = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QToolButton* m_pinBtn = nullptr;
    QToolButton* m_closeBtn = nullptr;
    QGridLayout* m_grid = nullptr;
    std::vector<ShortcutCommandEntry> m_modeShortcuts;
    std::vector<ShortcutCommandEntry> m_allCommands;
    std::vector<ShortcutCommandEntry> m_shownEntries;
    int m_selectedIndex = 0;
    QString m_topFilteredCommandId;
    bool m_dark = false;
};

class PointerConfirmPill : public QFrame {
    Q_OBJECT
public:
    explicit PointerConfirmPill(QWidget* parent = nullptr);
    void configureAndShow(const QString& okText, bool canCommit, const QString& disabledReason,
                          const QPoint& cursorInParent, const QRect& parentBounds);
    void setDarkTheme(bool dark);
signals:
    void confirmClicked();
    void cancelClicked();
private:
    QPushButton* m_okBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    bool m_dark = false;
};

class ConfirmationCornerWidget : public QFrame {
    Q_OBJECT
public:
    explicit ConfirmationCornerWidget(QWidget* parent = nullptr);
    void updateState(bool visible, const QString& confirmLabel, bool canConfirm, const QString& disabledReason);
    void repositionInViewport(const QRect& viewportRect);
    void setDarkTheme(bool dark);
signals:
    void confirmClicked();
    void cancelClicked();
private:
    QPushButton* m_confirmBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    bool m_dark = false;
};

} // namespace TubeCAD::UI
