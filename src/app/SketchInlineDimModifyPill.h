// src/app/SketchInlineDimModifyPill.h
// Non-blocking inline floating pill for Smart Dimension numeric expressions & over-defined recovery.
#pragma once

#include <TubeCAD/Model/Sketch/DimensionInfo.h>

#include <QFrame>
#include <QPoint>
#include <QString>

class QLabel;
class QLineEdit;
class QPushButton;
class QWidget;

class SketchInlineDimModifyPill : public QFrame
{
    Q_OBJECT

public:
    enum class OverDefinedAction {
        MakeDriven,
        Undo,
        Keep
    };

    explicit SketchInlineDimModifyPill(QWidget* parentViewport);
    ~SketchInlineDimModifyPill() override = default;

    void applyTheme(bool dark);

    void openForDimension(TubeCAD::Model::DimensionType type,
                          double initialValue,
                          const QString& initialExpression,
                          const QPoint& anchorLocalPos,
                          bool isEditingExisting);

    void showOverDefinedChoice(const QString& conflictSummary);
    void dismiss();

    bool isOverDefinedPromptVisible() const;
    QString currentInputText() const;
    bool submitExpression(const QString& exprText);

signals:
    void valueConfirmed(double evaluatedValue, const QString& rawExpression);
    void cancelled();
    void overDefinedActionChosen(OverDefinedAction action);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void updateLiveEvaluation();
    void clampToParentBounds(const QPoint& anchorLocalPos);
    bool evaluateText(const QString& text, double& outVal) const;
    QString titleForType(TubeCAD::Model::DimensionType type) const;

    TubeCAD::Model::DimensionType m_dimType = TubeCAD::Model::DimensionType::Distance;
    bool m_darkTheme = false;
    bool m_isEditingExisting = false;

    QLabel* m_titleLabel = nullptr;
    QLineEdit* m_exprEdit = nullptr;
    QLabel* m_evalPreviewLabel = nullptr;
    QPushButton* m_okBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;

    QWidget* m_conflictRow = nullptr;
    QLabel* m_conflictLabel = nullptr;
    QPushButton* m_makeDrivenBtn = nullptr;
    QPushButton* m_undoBtn = nullptr;
    QPushButton* m_keepBtn = nullptr;
};
