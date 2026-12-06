// src/app/SketchInlineDimModifyPill.cpp
// Non-blocking inline floating pill for Smart Dimension math expressions & over-defined choice.
#include "SketchInlineDimModifyPill.h"

#include <TubeCAD/App/Commands/PropertySchema.h>

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

SketchInlineDimModifyPill::SketchInlineDimModifyPill(QWidget* parentViewport)
    : QFrame(parentViewport)
{
    setObjectName(QStringLiteral("SketchInlineDimModifyPill"));
    setFrameShape(QFrame::StyledPanel);
    setAttribute(Qt::WA_StyledBackground, true);
    hide();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 8);
    root->setSpacing(6);

    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(6);

    m_titleLabel = new QLabel(QStringLiteral("Dimension (mm)"), this);
    m_titleLabel->setObjectName(QStringLiteral("DimPillTitle"));
    topRow->addWidget(m_titleLabel);
    topRow->addStretch(1);

    m_okBtn = new QPushButton(QStringLiteral("\u2713"), this);
    m_okBtn->setObjectName(QStringLiteral("DimPillOkBtn"));
    m_okBtn->setFixedSize(26, 24);
    m_okBtn->setToolTip(QStringLiteral("Apply (Enter)"));

    m_cancelBtn = new QPushButton(QStringLiteral("\u00D7"), this);
    m_cancelBtn->setObjectName(QStringLiteral("DimPillCancelBtn"));
    m_cancelBtn->setFixedSize(26, 24);
    m_cancelBtn->setToolTip(QStringLiteral("Cancel (Esc)"));

    topRow->addWidget(m_okBtn);
    topRow->addWidget(m_cancelBtn);
    root->addLayout(topRow);

    m_exprEdit = new QLineEdit(this);
    m_exprEdit->setObjectName(QStringLiteral("DimPillEdit"));
    m_exprEdit->setMinimumWidth(168);
    m_exprEdit->setPlaceholderText(QStringLiteral("e.g. 120/2, 45+12.5, 1 in"));
    m_exprEdit->installEventFilter(this);
    root->addWidget(m_exprEdit);

    m_evalPreviewLabel = new QLabel(this);
    m_evalPreviewLabel->setObjectName(QStringLiteral("DimPillPreview"));
    root->addWidget(m_evalPreviewLabel);

    // Inline Over-Defined Choice Bar (hidden by default)
    m_conflictRow = new QWidget(this);
    auto* cLay = new QVBoxLayout(m_conflictRow);
    cLay->setContentsMargins(0, 4, 0, 0);
    cLay->setSpacing(5);

    m_conflictLabel = new QLabel(QStringLiteral("Over-defined sketch!"), m_conflictRow);
    m_conflictLabel->setObjectName(QStringLiteral("DimPillConflictLbl"));
    m_conflictLabel->setWordWrap(true);
    cLay->addWidget(m_conflictLabel);

    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(5);
    m_makeDrivenBtn = new QPushButton(QStringLiteral("Make Driven (Ref)"), m_conflictRow);
    m_makeDrivenBtn->setObjectName(QStringLiteral("DimPillMakeDrivenBtn"));
    m_undoBtn = new QPushButton(QStringLiteral("Undo"), m_conflictRow);
    m_undoBtn->setObjectName(QStringLiteral("DimPillSecondaryBtn"));
    m_keepBtn = new QPushButton(QStringLiteral("Keep"), m_conflictRow);
    m_keepBtn->setObjectName(QStringLiteral("DimPillSecondaryBtn"));
    btnRow->addWidget(m_makeDrivenBtn);
    btnRow->addWidget(m_undoBtn);
    btnRow->addWidget(m_keepBtn);
    cLay->addLayout(btnRow);
    m_conflictRow->hide();
    root->addWidget(m_conflictRow);

    connect(m_exprEdit, &QLineEdit::textChanged, this, [this]() { updateLiveEvaluation(); });
    connect(m_exprEdit, &QLineEdit::returnPressed, this, [this]() { submitExpression(m_exprEdit->text()); });
    connect(m_okBtn, &QPushButton::clicked, this, [this]() { submitExpression(m_exprEdit->text()); });
    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
        dismiss();
        emit cancelled();
    });
    connect(m_makeDrivenBtn, &QPushButton::clicked, this, [this]() {
        dismiss();
        emit overDefinedActionChosen(OverDefinedAction::MakeDriven);
    });
    connect(m_undoBtn, &QPushButton::clicked, this, [this]() {
        dismiss();
        emit overDefinedActionChosen(OverDefinedAction::Undo);
    });
    connect(m_keepBtn, &QPushButton::clicked, this, [this]() {
        dismiss();
        emit overDefinedActionChosen(OverDefinedAction::Keep);
    });

    applyTheme(false);
}

void SketchInlineDimModifyPill::applyTheme(bool dark)
{
    m_darkTheme = dark;
    const QString bg = dark ? QStringLiteral("rgba(22, 30, 46, 240)") : QStringLiteral("rgba(255, 255, 255, 245)");
    const QString border = dark ? QStringLiteral("#3B82F6") : QStringLiteral("#2563EB");
    const QString fg = dark ? QStringLiteral("#F1F5F9") : QStringLiteral("#0F172A");
    const QString subFg = dark ? QStringLiteral("#94A3B8") : QStringLiteral("#475569");
    const QString editBg = dark ? QStringLiteral("#0F172A") : QStringLiteral("#F8FAFC");
    const QString editBorder = dark ? QStringLiteral("#334155") : QStringLiteral("#CBD5E1");
    const QString secBg = dark ? QStringLiteral("#1E293B") : QStringLiteral("#F1F5F9");

    setStyleSheet(QStringLiteral(
        "#SketchInlineDimModifyPill { background: %1; border: 1.5px solid %2; border-radius: 10px; }"
        "#DimPillTitle { color: %3; font-weight: 700; font-size: 11px; }"
        "#DimPillEdit { background: %4; color: %3; border: 1px solid %5; border-radius: 6px; padding: 4px 8px; font-size: 13px; font-weight: 600; }"
        "#DimPillEdit:focus { border: 1.5px solid %2; }"
        "#DimPillPreview { color: %6; font-size: 11px; }"
        "#DimPillOkBtn { background: #2563EB; color: #FFFFFF; border: none; border-radius: 6px; padding: 0px; font-size: 13px; font-weight: 700; }"
        "#DimPillOkBtn:hover { background: #1D4ED8; }"
        "#DimPillCancelBtn { background: %7; color: %3; border: 1px solid %5; border-radius: 6px; padding: 0px; font-size: 14px; font-weight: 700; }"
        "#DimPillConflictLbl { color: #EF4444; font-size: 11px; font-weight: 600; }"
        "#DimPillMakeDrivenBtn { background: #2563EB; color: #FFFFFF; border: none; border-radius: 6px; padding: 4px 8px; font-size: 11px; font-weight: 600; }"
        "#DimPillSecondaryBtn { background: %7; color: %3; border: 1px solid %5; border-radius: 6px; padding: 4px 8px; font-size: 11px; }")
        .arg(bg, border, fg, editBg, editBorder, subFg, secBg));
}

QString SketchInlineDimModifyPill::titleForType(TubeCAD::Model::DimensionType type) const
{
    switch (type) {
        case TubeCAD::Model::DimensionType::Length:             return QStringLiteral("Length (mm)");
        case TubeCAD::Model::DimensionType::Distance:           return QStringLiteral("Distance (mm)");
        case TubeCAD::Model::DimensionType::HorizontalDistance: return QStringLiteral("\u0394X Horizontal (mm)");
        case TubeCAD::Model::DimensionType::VerticalDistance:   return QStringLiteral("\u0394Y Vertical (mm)");
        case TubeCAD::Model::DimensionType::Radius:             return QStringLiteral("Radius R (mm)");
        case TubeCAD::Model::DimensionType::Diameter:           return QStringLiteral("\u00D8 Diameter (mm)");
        case TubeCAD::Model::DimensionType::Diametral:          return QStringLiteral("\u00D8 2\u00D7 Revolve (mm)");
        case TubeCAD::Model::DimensionType::Angle:              return QStringLiteral("Angle (\u00B0)");
    }
    return QStringLiteral("Dimension (mm)");
}

void SketchInlineDimModifyPill::openForDimension(TubeCAD::Model::DimensionType type,
                                                 double initialValue,
                                                 const QString& initialExpression,
                                                 const QPoint& anchorLocalPos,
                                                 bool isEditingExisting)
{
    m_dimType = type;
    m_isEditingExisting = isEditingExisting;
    m_conflictRow->hide();
    m_titleLabel->setText(titleForType(type));

    const QString text = !initialExpression.trimmed().isEmpty()
        ? initialExpression.trimmed()
        : QString::number(initialValue, 'f', (type == TubeCAD::Model::DimensionType::Angle) ? 1 : 2);
    m_exprEdit->setText(text);
    m_exprEdit->selectAll();
    updateLiveEvaluation();

    adjustSize();
    clampToParentBounds(anchorLocalPos);
    show();
    raise();
    m_exprEdit->setFocus(Qt::PopupFocusReason);
}

void SketchInlineDimModifyPill::showOverDefinedChoice(const QString& conflictSummary)
{
    m_conflictLabel->setText(conflictSummary.isEmpty()
        ? QStringLiteral("Over-defined sketch! Convert to Driven (Reference) or Undo?")
        : conflictSummary);
    m_conflictRow->show();
    adjustSize();
    clampToParentBounds(pos());
    show();
    raise();
    m_makeDrivenBtn->setFocus();
}

void SketchInlineDimModifyPill::dismiss()
{
    m_conflictRow->hide();
    hide();
}

bool SketchInlineDimModifyPill::isOverDefinedPromptVisible() const
{
    return isVisible() && m_conflictRow && m_conflictRow->isVisible();
}

QString SketchInlineDimModifyPill::currentInputText() const
{
    return m_exprEdit ? m_exprEdit->text() : QString();
}

bool SketchInlineDimModifyPill::evaluateText(const QString& text, double& outVal) const
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) return false;
    const bool isAngle = (m_dimType == TubeCAD::Model::DimensionType::Angle);
    const auto parsed = isAngle
        ? TubeCAD::App::NumericExprParser::evaluateDeg(trimmed, QStringLiteral("deg"))
        : TubeCAD::App::NumericExprParser::evaluateMm(trimmed, QStringLiteral("mm"));
    if (!parsed.has_value() || !std::isfinite(*parsed)) return false;
    if (isAngle && (*parsed < 0.5 || *parsed > 179.5)) return false;
    if (!isAngle && *parsed <= 1e-4) return false;
    outVal = *parsed;
    return true;
}

void SketchInlineDimModifyPill::updateLiveEvaluation()
{
    double val = 0.0;
    const QString raw = m_exprEdit->text().trimmed();
    const bool ok = evaluateText(raw, val);
    m_okBtn->setEnabled(ok);
    if (ok) {
        const bool isAngle = (m_dimType == TubeCAD::Model::DimensionType::Angle);
        const QString unit = isAngle ? QStringLiteral("\u00B0") : QStringLiteral(" mm");
        m_evalPreviewLabel->setText(QStringLiteral("= %1%2").arg(val, 0, 'f', isAngle ? 1 : 2).arg(unit));
        m_evalPreviewLabel->setStyleSheet(m_darkTheme ? QStringLiteral("color: #38BDF8; font-size: 11px;")
                                                      : QStringLiteral("color: #2563EB; font-size: 11px;"));
    } else {
        m_evalPreviewLabel->setText(m_dimType == TubeCAD::Model::DimensionType::Angle
            ? QStringLiteral("Invalid angle (0.5\u00B0 .. 179.5\u00B0)")
            : QStringLiteral("Invalid expression (must be > 0)"));
        m_evalPreviewLabel->setStyleSheet(QStringLiteral("color: #EF4444; font-size: 11px; font-weight: 600;"));
    }
}

bool SketchInlineDimModifyPill::submitExpression(const QString& exprText)
{
    if (m_exprEdit && m_exprEdit->text() != exprText) {
        m_exprEdit->setText(exprText);
    }
    double val = 0.0;
    if (!evaluateText(exprText, val)) {
        updateLiveEvaluation();
        return false;
    }
    const QString trimmed = exprText.trimmed();
    dismiss();
    emit valueConfirmed(val, trimmed);
    return true;
}

void SketchInlineDimModifyPill::clampToParentBounds(const QPoint& anchorLocalPos)
{
    QWidget* p = parentWidget();
    if (!p) { move(anchorLocalPos); return; }
    const int margin = 12;
    const int maxX = std::max(margin, p->width() - width() - margin);
    const int maxY = std::max(margin, p->height() - height() - margin);
    const int x = std::clamp(anchorLocalPos.x() + 14, margin, maxX);
    const int y = std::clamp(anchorLocalPos.y() - height() / 2, margin, maxY);
    move(x, y);
}

bool SketchInlineDimModifyPill::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_exprEdit && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            dismiss();
            emit cancelled();
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}
