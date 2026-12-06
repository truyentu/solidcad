/**
 * @file ViewTogglePopup.h
 * @brief SolidWorks-style view visibility toggle popup
 *
 * Provides a grid popup with toggle buttons for controlling
 * visibility of planes, axes, origin, tubes, etc.
 */

#pragma once

#include <QWidget>
#include <QToolButton>
#include <QMap>

class QGridLayout;
class QLabel;

/**
 * @brief Individual toggle item in the popup
 */
struct ViewToggleItem {
    QString id;           // Unique identifier
    QString label;        // Display text
    QString tooltip;      // Tooltip text
    bool isVisible;       // Current visibility state
    QToolButton* button;  // Toggle button widget
};

/**
 * @brief SolidWorks-style view toggle popup widget
 *
 * Shows a grid of toggle buttons for controlling visibility
 * of various view elements (planes, axes, origin, tubes, etc.)
 */
class ViewTogglePopup : public QWidget
{
    Q_OBJECT

public:
    explicit ViewTogglePopup(QWidget* parent = nullptr);
    ~ViewTogglePopup() override;

    /**
     * @brief Add a toggle item to the popup
     * @param id Unique identifier
     * @param label Display text
     * @param tooltip Tooltip text
     * @param defaultVisible Initial visibility state
     */
    void addItem(const QString& id, const QString& label,
                 const QString& tooltip, bool defaultVisible = true);

    /**
     * @brief Set visibility state of an item
     */
    void setItemVisible(const QString& id, bool visible);

    /**
     * @brief Get visibility state of an item
     */
    bool isItemVisible(const QString& id) const;

    /**
     * @brief Show popup at specified position
     */
    void showAt(const QPoint& pos);

signals:
    /**
     * @brief Emitted when a toggle state changes
     * @param id Item identifier
     * @param visible New visibility state
     */
    void itemToggled(const QString& id, bool visible);

protected:
    void paintEvent(QPaintEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private slots:
    void onToggleClicked(const QString& id);

private:
    void setupUI();
    void updateButtonState(const QString& id);
    QString getIconForState(bool visible) const;

    QGridLayout* m_gridLayout = nullptr;
    QMap<QString, ViewToggleItem> m_items;
    int m_currentRow = 0;
    int m_currentCol = 0;
    static constexpr int COLUMNS = 2;  // 2 columns grid
};
