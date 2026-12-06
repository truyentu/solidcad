// src/app/RepeatLastCommandTracker.h
// Layer 4 SOLIDWORKS Enter = Repeat Last Command (context-separated 2D vs 3D, safe for QLineEdit/IME/cards/active ops).
#pragma once

#include <QObject>
#include <QString>

#include <functional>

class RepeatLastCommandTracker : public QObject
{
    Q_OBJECT

public:
    struct Hooks {
        std::function<bool()> isInSketchMode;
        std::function<bool()> isIdleForRepeat;
        std::function<bool(const QString& cmdId)> triggerCommand;
    };

    explicit RepeatLastCommandTracker(Hooks hooks, QObject* parent = nullptr);
    ~RepeatLastCommandTracker() override;

    void recordCommand(const QString& commandId, bool inSketchMode);
    QString lastCommand(bool inSketchMode) const;
    bool tryRepeatNow();

    static bool isRepeatableCommand(const QString& commandId);
    static bool isFocusInTextInputWidget();

signals:
    void commandRepeated(const QString& commandId);
    void statusMessage(const QString& message);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    Hooks m_hooks;
    QString m_lastCmd2D;
    QString m_lastCmd3D;
};
