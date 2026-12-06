// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/FloatingCommandCard.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/PropertySchema.h>

#include <QFrame>
#include <QHash>
#include <QPoint>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <cstdint>
#include <vector>

class QEvent;
class QKeyEvent;
class QLabel;
class QPushButton;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

namespace TubeCAD::UI {

class FloatingCommandCard : public QFrame {
    Q_OBJECT

public:
    explicit FloatingCommandCard(QWidget* parent = nullptr);
    ~FloatingCommandCard() override = default;

    void bindSchema(
        const TubeCAD::App::CommandDescriptor& descriptor,
        const TubeCAD::App::PropertySchema& schema);
    void clearCard();

    int fieldWidgetCount() const { return m_fieldWidgetCount; }
    int activePickSlot() const { return m_activePickSlot; }
    QString commandId() const { return m_commandId; }
    QWidget* fieldWidget(const QString& key) const;
    QWidget* fieldRow(const QString& key) const;
    bool isCommitEnabled() const;

    // Desktop UI Shell v2.1 Compact Docked/Draggable Card API
    void setModernCompactMode(bool enabled);
    bool isModernCompactMode() const { return m_modernCompactMode; }
    void setCollapsed(bool collapsed);
    bool isCollapsed() const { return m_collapsed; }
    bool isUserDragged() const { return m_userDragged; }
    void resetUserDragged() { m_userDragged = false; }

    void setSelectionChips(int slotIndex, const QStringList& labels);
    void setSelectionIntentMode(int mode); // 0=Single, 1=Tangent, 2=Loop
    int selectionIntentMode() const { return m_selectionIntentMode; }
    bool isSelectionIntentVisible() const;
    int tabCount() const { return m_tabNames.size(); }
    int activeTabIndex() const { return m_activeTabIndex; }
    void setActiveTabIndex(int index);

    void setActivePickSlot(int index);
    void setPickSlotCount(int index, int count);
    void syncPropertyValue(const QString& key, const QVariant& value);
    void setSliderRange(const QString& key, double minVal, double maxVal, double currentVal);
    void setValidationSummary(const TubeCAD::App::ValidationSummary& summary);
    void setLiveMetric(
        const QString& key,
        const QString& text,
        TubeCAD::App::DiagnosticSeverity severity =
            TubeCAD::App::DiagnosticSeverity::Info);

    // Stage B-4 (F4): Contextual secondary action button (e.g. [✓ & Sketch Slice], [✓ & Build Tube], [⇄ Swap])
    void setSecondaryAction(const QString& label,
                            const QString& tooltip = QString(),
                            bool requiresValidCommit = true);
    void clearSecondaryAction();
    bool isSecondaryActionVisible() const;
    QPushButton* secondaryActionButton() const { return m_secondaryActionBtn; }

signals:
    void propertyChanged(const QString& key, const QVariant& value);
    void pickSlotSelected(int slotIndex);
    void commitRequested();
    void cancelRequested();
    void secondaryActionClicked(const QString& commandId);
    void collapsedChanged(bool collapsed);
    void selectionChipRemoved(int slotIndex, int chipIndex);
    void selectionIntentChanged(int mode);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setupChrome();
    void setupCompactChrome(QWidget* headerWidget);
    void attachPickSlotChipHost(QWidget* wrap, QVBoxLayout* wrapLay);
    void addPickSlotField(const TubeCAD::App::PickSlotField& field);
    void addNumericExprField(const TubeCAD::App::NumericExprField& field);
    void addSegmentedToggleField(const TubeCAD::App::SegmentedToggleField& field);
    void addCheckboxField(const TubeCAD::App::CheckboxField& field);
    void addSliderField(const TubeCAD::App::SliderField& field);
    void addLiveMetricBanner(const TubeCAD::App::LiveMetricBanner& field);

    void updatePickSlotStyles();
    void updateCommitEnabled();
    void clearLayoutWidgets(QVBoxLayout* targetLayout);
    void applyCompactChromeVisibility();
    void updateContextualSelectionIntent();
    void rebuildTabBarForSchema(const TubeCAD::App::PropertySchema& schema);
    void applyTabFiltering();
    void applyProgressiveDisclosure();
    void syncCompactMetricsVisibility();
    void ensureSecondaryActionButton();
    void syncSecondaryActionState();
    QString formatValidationLine(const QString& code, const QString& message) const;

    QString m_commandId;
    QWidget* m_headerHost = nullptr;
    QLabel* m_compactGrip = nullptr;
    QLabel* m_titleLabel = nullptr;
    QToolButton* m_compactCollapseBtn = nullptr;
    QToolButton* m_compactOkBtn = nullptr;
    QToolButton* m_compactCancelBtn = nullptr;
    QPushButton* m_closeButton = nullptr;
    QWidget* m_intentBar = nullptr;
    QToolButton* m_intentBtns[3] = {nullptr, nullptr, nullptr};
    QWidget* m_tabBarHost = nullptr;
    QStringList m_tabNames;
    QHash<QString, QString> m_fieldTabGroups;
    int m_activeTabIndex = 0;
    QScrollArea* m_fieldsScrollArea = nullptr;
    QWidget* m_fieldsContainer = nullptr;
    QVBoxLayout* m_fieldsLayout = nullptr;
    QWidget* m_liveMetricsContainer = nullptr;
    QVBoxLayout* m_liveMetricsLayout = nullptr;
    QLabel* m_validationBanner = nullptr;
    QWidget* m_footerHost = nullptr;
    QPushButton* m_okButton = nullptr;
    QPushButton* m_cancelButton = nullptr;
    QPushButton* m_secondaryActionBtn = nullptr;
    QString m_secondaryActionCmdId;
    bool m_secondaryRequiresValid = true;

    std::vector<QPushButton*> m_pickSlotButtons;
    std::vector<int> m_pickSlotCounts;
    std::vector<uint32_t> m_pickSlotMasks;
    std::vector<QString> m_pickSlotKeys;
    std::vector<QString> m_pickSlotLabels;
    std::vector<QWidget*> m_chipRowHosts;
    QHash<QString, QWidget*> m_fieldWidgets;
    QHash<QString, QWidget*> m_fieldRows;
    QHash<QString, QLabel*> m_liveMetricLabels;
    QHash<QString, QString> m_liveMetricPrefixes;
    QSet<QString> m_invalidNumericKeys;

    int m_fieldWidgetCount = 0;
    int m_activePickSlot = -1;
    int m_selectionIntentMode = 0;
    bool m_validationValid = true;
    bool m_modernCompactMode = false;
    bool m_collapsed = false;
    bool m_userDragged = false;
    bool m_draggingCard = false;
    QPoint m_dragOffset;
};

} // namespace TubeCAD::UI
