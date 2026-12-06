// src/app/RepeatLastCommandTracker.cpp
// Implements context-separated 2D/3D Enter = Repeat Last Command with strict QLineEdit/IME/dialog/active-op guards.
#include "RepeatLastCommandTracker.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QWidget>

RepeatLastCommandTracker::RepeatLastCommandTracker(Hooks hooks, QObject* parent)
    : QObject(parent)
    , m_hooks(std::move(hooks))
{
    if (qApp) qApp->installEventFilter(this);
}

RepeatLastCommandTracker::~RepeatLastCommandTracker()
{
    if (qApp) qApp->removeEventFilter(this);
}

bool RepeatLastCommandTracker::isRepeatableCommand(const QString& commandId)
{
    if (commandId.isEmpty()) return false;
    static const QStringList kNonRepeatable = {
        QStringLiteral("part.undo"), QStringLiteral("part.redo"), QStringLiteral("part.rebuild"),
        QStringLiteral("export.undo"), QStringLiteral("export.redo"),
        QStringLiteral("file.open"), QStringLiteral("file.save"), QStringLiteral("file.save_as"),
        QStringLiteral("sketch.exit_or_new"), QStringLiteral("sketch.toggle_construction"),
        QStringLiteral("sketch.normal_to"), QStringLiteral("sketch.check_gaps"),
        QStringLiteral("part.instant3d"), QStringLiteral("part.select_other"), QStringLiteral("eval.section_3d")
    };
    return !kNonRepeatable.contains(commandId);
}

bool RepeatLastCommandTracker::isFocusInTextInputWidget()
{
    if (!qApp) return false;
    if (qApp->activeModalWidget() != nullptr || qApp->activePopupWidget() != nullptr) return true;
    QWidget* fw = qApp->focusWidget();
    if (!fw || !fw->isVisible()) return false;
    if (qobject_cast<QLineEdit*>(fw) || qobject_cast<QAbstractSpinBox*>(fw) ||
        qobject_cast<QComboBox*>(fw) || qobject_cast<QTextEdit*>(fw) ||
        qobject_cast<QPlainTextEdit*>(fw)) {
        return true;
    }
    if (fw->window() && qobject_cast<QDialog*>(fw->window())) return true;
    return false;
}

void RepeatLastCommandTracker::recordCommand(const QString& commandId, bool inSketchMode)
{
    if (!isRepeatableCommand(commandId)) return;
    if (inSketchMode || commandId.startsWith(QLatin1String("sketch."))) {
        m_lastCmd2D = commandId;
    } else {
        m_lastCmd3D = commandId;
    }
}

QString RepeatLastCommandTracker::lastCommand(bool inSketchMode) const
{
    return inSketchMode ? m_lastCmd2D : m_lastCmd3D;
}

bool RepeatLastCommandTracker::tryRepeatNow()
{
    if (isFocusInTextInputWidget()) return false;
    if (m_hooks.isIdleForRepeat && !m_hooks.isIdleForRepeat()) return false;
    const bool inSketch = m_hooks.isInSketchMode && m_hooks.isInSketchMode();
    const QString cmd = lastCommand(inSketch);
    if (cmd.isEmpty() || !m_hooks.triggerCommand) return false;
    if (m_hooks.triggerCommand(cmd)) {
        emit commandRepeated(cmd);
        emit statusMessage(QStringLiteral("Repeated command: %1").arg(cmd));
        return true;
    }
    return false;
}

bool RepeatLastCommandTracker::eventFilter(QObject* watched, QEvent* event)
{
    if (event && (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)) {
        auto* ke = static_cast<QKeyEvent*>(event);
        const bool plainEnter = ((ke->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier);
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && plainEnter && !ke->isAutoRepeat()) {
            if (event->type() == QEvent::ShortcutOverride) {
                const bool inSketch = m_hooks.isInSketchMode && m_hooks.isInSketchMode();
                if (!isFocusInTextInputWidget() &&
                    (!m_hooks.isIdleForRepeat || m_hooks.isIdleForRepeat()) &&
                    !lastCommand(inSketch).isEmpty()) {
                    event->accept();
                    return true;
                }
                return false;
            }
            if (tryRepeatNow()) return true;
        }
    }
    return QObject::eventFilter(watched, event);
}
