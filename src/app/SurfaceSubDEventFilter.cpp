// src/app/SurfaceSubDEventFilter.cpp
#include "SurfaceSubDEventFilter.h"

#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QWheelEvent>
#include <QWidget>

#include <cmath>

namespace TubeCAD::AppShell {
namespace {

bool isFocusInsideSurfaceCard(const QWidget* w)
{
    for (const QWidget* cur = w; cur != nullptr; cur = cur->parentWidget()) {
        const QString nm = cur->objectName();
        if (nm == QLatin1String("SurfaceWorkflowCard") ||
            nm == QLatin1String("SurfaceModelingCard") ||
            nm == QLatin1String("SurfaceDiagnosticThickenCard") ||
            nm == QLatin1String("SurfacePanelSplitCard")) {
            return true;
        }
    }
    return false;
}

} // namespace

SurfaceSubDEventFilter::SurfaceSubDEventFilter(QWidget* mainWindow, QWidget* viewportWidget, QObject* parent)
    : QObject(parent)
    , m_mainWindow(mainWindow)
    , m_viewportWidget(viewportWidget)
{}

SurfaceSubDEventFilter::~SurfaceSubDEventFilter()
{
    uninstall();
}

void SurfaceSubDEventFilter::installLifo()
{
    if (m_installed) return;
    if (qApp) qApp->installEventFilter(this);
    if (m_viewportWidget) m_viewportWidget->installEventFilter(this);
    m_installed = true;
}

void SurfaceSubDEventFilter::uninstall()
{
    if (!m_installed) return;
    if (qApp) qApp->removeEventFilter(this);
    if (m_viewportWidget) m_viewportWidget->removeEventFilter(this);
    m_installed = false;
}

bool SurfaceSubDEventFilter::isShellOverlayVisible() const
{
    if (m_extraPopupVisibleCb && m_extraPopupVisibleCb()) return true;
    if (!m_mainWindow) return false;
    if (auto* finder = m_mainWindow->findChild<TubeCAD::UI::CommandFinderPopup*>()) {
        if (finder->isVisible()) return true;
    }
    if (auto* spacebar = m_mainWindow->findChild<TubeCAD::UI::SpacebarOrientationOverlay*>()) {
        if (spacebar->isVisible()) return true;
    }
    if (auto* confirm = m_mainWindow->findChild<TubeCAD::UI::ConfirmationCornerWidget*>()) {
        if (confirm->isVisible()) return true;
    }
    if (auto* ctrlK = m_mainWindow->findChild<QWidget*>(QStringLiteral("CopilotCtrlKPaletteWidget"))) {
        if (ctrlK->isVisible()) return true;
    }
    return false;
}

bool SurfaceSubDEventFilter::isTextInputOrPopupActive() const
{
    if (QApplication::activePopupWidget() != nullptr) return true;
    if (QApplication::activeModalWidget() != nullptr) return true;
    if (QWidget* fw = QApplication::focusWidget()) {
        if (qobject_cast<QLineEdit*>(fw) ||
            qobject_cast<QAbstractSpinBox*>(fw) ||
            qobject_cast<QPlainTextEdit*>(fw) ||
            qobject_cast<QTextEdit*>(fw) ||
            qobject_cast<QComboBox*>(fw) ||
            qobject_cast<QMenu*>(fw)) {
            return true;
        }
        // Also check parent spinbox when inner QLineEdit has focus
        if (fw->parentWidget() && qobject_cast<QAbstractSpinBox*>(fw->parentWidget())) {
            return true;
        }
    }
    return false;
}

bool SurfaceSubDEventFilter::handleKeyOrOverride(QKeyEvent* ke, bool isOverride)
{
    if (!ke) return false;
    const int key = ke->key();
    const Qt::KeyboardModifiers mods = ke->modifiers();
    const bool hasCtrlOrAlt = (mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != Qt::NoModifier;

    // 1. Absolute pass-through for text inputs, spinboxes, menus, modals & IME!
    // Exception: Escape with NO open popup/modal when focus sits inside a Surface card (e.g. closed QComboBox/SpinBox)
    // still triggers the Sub-D 4-step Esc cascade so the engineer can dismiss the card without clicking viewport first.
    const bool surfaceCardEsc = (key == Qt::Key_Escape) &&
        !hasCtrlOrAlt &&
        QApplication::activePopupWidget() == nullptr &&
        QApplication::activeModalWidget() == nullptr &&
        !isShellOverlayVisible() &&
        isFocusInsideSurfaceCard(QApplication::focusWidget());
    if (isTextInputOrPopupActive() && !surfaceCardEsc) return false;

    // 2. If a Shell popup ([S] CommandFinder, [Space] Orientation) is visible, let Esc close THAT popup first!
    if (isShellOverlayVisible()) {
        return false;
    }

    // 3. Pass-through 100% of TubeCAD global shortcuts (1/2/3/0/R/Space/S/D/X/P/F9/Ctrl+K/S/O/Shift+O/1..8)
    if ((mods & Qt::ControlModifier) != Qt::NoModifier) {
        if (key == Qt::Key_Z || key == Qt::Key_Y) {
            if (!isOverride && m_localUndoCb && m_localUndoCb(key == Qt::Key_Y)) {
                ++m_interceptedKeys;
                ke->accept();
                return true;
            }
            if (isOverride) { ke->accept(); return true; }
            return false;
        }
        if (key == Qt::Key_Delete) {
            ++m_interceptedKeys;
            ke->accept();
            if (!isOverride) emit deleteOrDissolveRequested(true); // Ctrl+Del = Dissolve
            return true;
        }
        // Ctrl+K, Ctrl+S, Ctrl+O, Ctrl+Shift+O, Ctrl+1..8, Ctrl+E -> 100% pass-through!
        return false;
    }

    if (hasCtrlOrAlt) return false;

    // Unmodified global pass-through keys (NEVER intercept!)
    switch (key) {
    case Qt::Key_1:
    case Qt::Key_2:
    case Qt::Key_3:
    case Qt::Key_0:
    case Qt::Key_R:
    case Qt::Key_Space:
    case Qt::Key_S:
    case Qt::Key_D:
    case Qt::Key_X:
    case Qt::Key_P:
    case Qt::Key_F9:
        return false;
    default:
        break;
    }

    // 4. Filter keys [4/5/6/7] -> Any / Vertex / Edge / Face (blocks Instant3DAndGestureEvents!)
    if (key >= Qt::Key_4 && key <= Qt::Key_7) {
        ++m_interceptedKeys;
        ke->accept();
        if (!isOverride) emit filterKeyTriggered(key - Qt::Key_4);
        return true;
    }

    // 5. Enter / Return -> consume in SubDEditMode so RepeatLastCommandTracker NEVER fires!
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        ++m_interceptedKeys;
        ke->accept();
        if (!isOverride) emit enterPressedInSubD();
        return true;
    }

    // 6. Tab -> respect active AI Ghost Preview first; otherwise Box <-> Smooth toggle!
    if (key == Qt::Key_Tab) {
        if (m_hasGhostCb && m_hasGhostCb()) return false; // Pass through to Co-Pilot Ghost Accept!
        ++m_interceptedKeys;
        ke->accept();
        if (!isOverride) emit tabDisplayToggleRequested();
        return true;
    }

    // 7. Escape -> 4-step cascade that NEVER exits SubDEditMode (blocks QShortcut(Esc) at L415!)
    if (key == Qt::Key_Escape) {
        ++m_interceptedKeys;
        ke->accept();
        if (!isOverride) {
            if (surfaceCardEsc && m_viewportWidget) {
                m_viewportWidget->setFocus(Qt::OtherFocusReason);
            }
            if (m_hasDragCb && m_hasDragCb()) {
                emit escapeCancelDragRequested();
            } else if (m_hasSubToolCb && m_hasSubToolCb()) {
                emit escapeCloseSubToolRequested();
            } else if (m_hasSelectionCb && m_hasSelectionCb()) {
                emit escapeClearSelectionRequested();
            } else {
                ++m_escapeLevel4Count;
                emit escapeIdleHintRequested();
            }
        }
        return true;
    }

    // 8. Delete -> delete selected elements
    if (key == Qt::Key_Delete) {
        ++m_interceptedKeys;
        ke->accept();
        if (!isOverride) emit deleteOrDissolveRequested(false);
        return true;
    }

    // 9. [A] Additive modifier
    if (key == Qt::Key_A) {
        ++m_interceptedKeys;
        ke->accept();
        if (!isOverride && !ke->isAutoRepeat()) emit additiveKeyChanged(true);
        return true;
    }

    // 10. Sub-D quick keys: W, G, C, B, M, K, H, Z, T
    if (key == Qt::Key_W || key == Qt::Key_G || key == Qt::Key_C ||
        key == Qt::Key_B || key == Qt::Key_M || key == Qt::Key_K ||
        key == Qt::Key_H || key == Qt::Key_Z || key == Qt::Key_T) {
        ++m_interceptedKeys;
        ke->accept();
        if (!isOverride) emit subDShortcutTriggered(key);
        return true;
    }

    // 11. Numeric entry ('8','9','-','.') when selection is active opens Triad numeric popup
    if ((key == Qt::Key_8 || key == Qt::Key_9 || key == Qt::Key_Minus || key == Qt::Key_Period) &&
        m_hasSelectionCb && m_hasSelectionCb()) {
        ++m_interceptedKeys;
        ke->accept();
        if (!isOverride) emit numericEntryDigitTyped(ke->text());
        return true;
    }

    return false;
}

bool SurfaceSubDEventFilter::handleViewportMouseOrWheel(QEvent* event)
{
    if (!event) return false;
    if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        // Pass through MMB orbit/pan completely!
        if ((me->buttons() & Qt::MiddleButton) != Qt::NoButton) return false;
        // Block RMB drag >= 8px so SelectOtherAndGestureController 8-Way Gesture NEVER activates!
        if (m_rmbDown && (me->buttons() & Qt::RightButton) != Qt::NoButton) {
            const QPoint d = me->position().toPoint() - m_rmbPressPos;
            if (d.manhattanLength() >= 8) {
                m_rmbDragged = true;
                ++m_interceptedRmbDrags;
            }
            me->accept();
            return true;
        }
        // Intercept plain MouseMove over viewport to stop SolidWorksViewportInteraction orange datum hover
        if (me->buttons() == Qt::NoButton) {
            ++m_interceptedMouseMoves;
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::RightButton) {
            m_rmbDown = true;
            m_rmbDragged = false;
            m_rmbPressPos = me->position().toPoint();
            me->accept();
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::RightButton && m_rmbDown) {
            const bool wasDrag = m_rmbDragged;
            m_rmbDown = false;
            m_rmbDragged = false;
            me->accept();
            if (!wasDrag) emit viewportRmbMenuRequested(me->globalPosition().toPoint());
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::Wheel) {
        auto* we = static_cast<QWheelEvent*>(event);
        if ((we->modifiers() & Qt::AltModifier) != Qt::NoModifier) {
            const int delta = we->angleDelta().y();
            if (delta != 0) {
                emit softSelectionWheelSteps(delta > 0 ? 1 : -1);
                we->accept();
                return true;
            }
        }
        return false;
    }

    return false;
}

bool SurfaceSubDEventFilter::eventFilter(QObject* watched, QEvent* event)
{
    if (!event || !m_inSubDEditCb || !m_inSubDEditCb()) return false;

    const QEvent::Type t = event->type();
    if (t == QEvent::InputMethod || t == QEvent::InputMethodQuery) {
        return false; // Always allow IME composition (Vietnamese, CJK, etc.)
    }

    if (t == QEvent::ShortcutOverride) {
        return handleKeyOrOverride(static_cast<QKeyEvent*>(event), true);
    }
    if (t == QEvent::KeyPress) {
        return handleKeyOrOverride(static_cast<QKeyEvent*>(event), false);
    }
    if (t == QEvent::KeyRelease) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_A && !ke->isAutoRepeat() && !isTextInputOrPopupActive()) {
            emit additiveKeyChanged(false);
            return true;
        }
        return false;
    }

    if (m_viewportWidget && watched == m_viewportWidget) {
        return handleViewportMouseOrWheel(event);
    }

    return false;
}

} // namespace TubeCAD::AppShell
