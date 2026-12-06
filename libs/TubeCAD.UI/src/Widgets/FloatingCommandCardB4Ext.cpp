// libs/TubeCAD.UI/src/Widgets/FloatingCommandCardB4Ext.cpp
// Stage B-4 (F4): Contextual secondary action button on FloatingCommandCard (keeps FloatingCommandCard.cpp untouched).
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>

#include <QEvent>
#include <QHBoxLayout>
#include <QLayout>
#include <QObject>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

namespace TubeCAD::UI {

namespace {

class CommitEnabledSyncFilter : public QObject {
public:
    CommitEnabledSyncFilter(std::function<void()> onChanged, QObject* parent)
        : QObject(parent), m_onChanged(std::move(onChanged)) {}

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event && event->type() == QEvent::EnabledChange && m_onChanged) {
            m_onChanged();
        }
        return QObject::eventFilter(watched, event);
    }

private:
    std::function<void()> m_onChanged;
};

} // namespace

void FloatingCommandCard::ensureSecondaryActionButton()
{
    if (m_secondaryActionBtn) return;
    auto* rootLay = qobject_cast<QVBoxLayout*>(layout());
    if (!rootLay) return;

    auto* syncFilter = new CommitEnabledSyncFilter([this]() { syncSecondaryActionState(); }, this);
    if (m_okButton) m_okButton->installEventFilter(syncFilter);
    if (m_compactOkBtn) m_compactOkBtn->installEventFilter(syncFilter);

    m_secondaryActionBtn = new QPushButton(this);
    m_secondaryActionBtn->setObjectName(QStringLiteral("FloatingCommandCardSecondaryAction"));
    m_secondaryActionBtn->setCursor(Qt::PointingHandCursor);
    m_secondaryActionBtn->setMinimumHeight(26);
    m_secondaryActionBtn->setStyleSheet(QStringLiteral(
        "QPushButton#FloatingCommandCardSecondaryAction {"
        " background-color: #0284C7; color: #FFFFFF; border: 1px solid #0369A1;"
        " border-radius: 5px; padding: 3px 10px; font-weight: 600; font-size: 11px; }"
        "QPushButton#FloatingCommandCardSecondaryAction:hover { background-color: #0369A1; }"
        "QPushButton#FloatingCommandCardSecondaryAction:disabled {"
        " background-color: #64748B; border-color: #475569; color: #CBD5E1; }"));
    m_secondaryActionBtn->hide();

    connect(m_secondaryActionBtn, &QPushButton::clicked, this, [this]() {
        if (!m_commandId.isEmpty() && m_commandId == m_secondaryActionCmdId) {
            emit secondaryActionClicked(m_commandId);
        }
    });

    // Place right above footer host (or at bottom of card layout in compact mode)
    const int footerIdx = m_footerHost ? rootLay->indexOf(m_footerHost) : -1;
    if (footerIdx >= 0) rootLay->insertWidget(footerIdx, m_secondaryActionBtn);
    else rootLay->addWidget(m_secondaryActionBtn);
}

void FloatingCommandCard::setSecondaryAction(
    const QString& label,
    const QString& tooltip,
    bool requiresValidCommit)
{
    if (label.trimmed().isEmpty() || m_commandId.isEmpty()) {
        clearSecondaryAction();
        return;
    }
    ensureSecondaryActionButton();
    if (!m_secondaryActionBtn) return;

    // Escape literal & -> && (F3) so Qt never turns "& Sketch" into mnemonic "_Sketch"
    QString escaped = label;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&&"));
    m_secondaryActionBtn->setText(escaped);
    m_secondaryActionBtn->setToolTip(tooltip);
    m_secondaryActionCmdId = m_commandId;
    m_secondaryRequiresValid = requiresValidCommit;
    syncSecondaryActionState();
}

void FloatingCommandCard::clearSecondaryAction()
{
    m_secondaryActionCmdId.clear();
    m_secondaryRequiresValid = true;
    if (m_secondaryActionBtn) {
        m_secondaryActionBtn->hide();
        m_secondaryActionBtn->setText(QString());
    }
}

bool FloatingCommandCard::isSecondaryActionVisible() const
{
    return m_secondaryActionBtn != nullptr && m_secondaryActionBtn->isVisible();
}

void FloatingCommandCard::syncSecondaryActionState()
{
    if (!m_secondaryActionBtn) return;
    if (m_secondaryActionCmdId.isEmpty() || m_commandId.isEmpty() ||
        m_commandId != m_secondaryActionCmdId) {
        m_secondaryActionCmdId.clear();
        m_secondaryActionBtn->hide();
        return;
    }
    m_secondaryActionBtn->setVisible(!m_collapsed);
    m_secondaryActionBtn->setEnabled(!m_secondaryRequiresValid || isCommitEnabled());
}

} // namespace TubeCAD::UI
