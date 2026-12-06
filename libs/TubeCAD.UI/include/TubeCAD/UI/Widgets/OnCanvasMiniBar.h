// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/OnCanvasMiniBar.h
#pragma once

#include <QFrame>
#include <QHash>
#include <QPoint>
#include <QRect>
#include <QString>

#include <vector>

class QHBoxLayout;
class QPushButton;

namespace TubeCAD::UI {

struct MiniBarAction {
    QString id;
    QString label;
    QString tooltip;
    bool checkable = false;
    bool checked = false;
};

class OnCanvasMiniBar : public QFrame {
    Q_OBJECT

public:
    explicit OnCanvasMiniBar(QWidget* parent = nullptr);
    ~OnCanvasMiniBar() override = default;

    void setActions(const std::vector<MiniBarAction>& actions);
    void clearActions();
    int actionCount() const { return static_cast<int>(m_buttons.size()); }

    void setActionChecked(const QString& id, bool checked);
    QPushButton* actionButton(const QString& id) const;

    void showNear(const QPoint& localPos, const QRect& viewportBounds);

signals:
    void actionTriggered(const QString& id, bool checked);

private:
    QHBoxLayout* m_layout = nullptr;
    std::vector<QPushButton*> m_buttons;
    QHash<QString, QPushButton*> m_buttonById;
};

} // namespace TubeCAD::UI
