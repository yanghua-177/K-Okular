/*
    SPDX-FileCopyrightText: 2006 Pino Toscano <toscano.pino@tiscali.it>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "dlgannotations.h"

#include "widgetannottools.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSlider>
#include <QSpinBox>
#include <QHBoxLayout>
#include <QLocale>

DlgAnnotations::DlgAnnotations(QWidget *parent)
    : QWidget(parent)
{
    QFormLayout *layout = new QFormLayout(this);

    // BEGIN Annotation toolbar: Combo box to set the annotation toolbar associated to annotation action in tool menu
    QComboBox *primaryAnnotationToolBar = new QComboBox(this);
    primaryAnnotationToolBar->addItem(i18nc("item:inlistbox Config dialog, general page", "Full Annotation Toolbar"));
    primaryAnnotationToolBar->addItem(i18nc("item:inlistbox Config dialog, general page", "Quick Annotation Toolbar"));
    primaryAnnotationToolBar->setObjectName(QStringLiteral("kcfg_PrimaryAnnotationToolBar"));
    layout->addRow(i18nc("label:listbox Config dialog, general page", "Annotation toolbar:"), primaryAnnotationToolBar);
    // END Annotation toolbar

    const bool zh = QLocale().language() == QLocale::Chinese;
    const auto addPenSetting = [&](const QString &key, const QString &label, int maximum, int initial) {
        auto *row = new QHBoxLayout;
        auto *slider = new QSlider(Qt::Horizontal, this);
        auto *value = new QSpinBox(this);
        value->setObjectName(QStringLiteral("kcfg_") + key);
        value->setRange(0, maximum);
        value->setSingleStep(5);
        value->setSuffix(QStringLiteral("%"));
        slider->setAccessibleName(label);
        value->setAccessibleName(label);
        slider->setRange(0, maximum);
        connect(slider, &QSlider::valueChanged, value, &QSpinBox::setValue);
        connect(value, &QSpinBox::valueChanged, slider, &QSlider::setValue);
        value->setValue(initial);
        row->addWidget(slider, 1);
        row->addWidget(value);
        layout->addRow(label, row);
    };
    addPenSetting(QStringLiteral("PenSensitivity"), zh ? QStringLiteral("压感灵敏度") : i18n("Pen sensitivity"), 200, 135);
    addPenSetting(QStringLiteral("PenRoundness"), zh ? QStringLiteral("转角圆润度") : i18n("Corner rounding"), 100, 65);
    auto *hint = new QLabel(zh ? QStringLiteral("压感为 0% 时线宽固定。数值越大，轻重笔差异越明显。圆润度越高，转角越柔和。")
                              : i18n("Set sensitivity to 0% for constant width. Higher sensitivity increases width variation. Higher rounding softens turns."), this);
    hint->setWordWrap(true);
    layout->addRow(hint);
    auto *hover = new QCheckBox(zh ? QStringLiteral("手写笔悬停时屏蔽页面触控") : i18n("Block page touches while the pen hovers"), this);
    hover->setObjectName(QStringLiteral("kcfg_PenHoverProtection"));
    layout->addRow(hover);

    // BEGIN Author row: Line edit to set the annotation’s default author value.
    QLineEdit *authorLineEdit = new QLineEdit(this);
    authorLineEdit->setObjectName(QStringLiteral("kcfg_IdentityAuthor"));
    layout->addRow(i18nc("@label:textbox Config dialog, annotations page", "Author:"), authorLineEdit);

    QLabel *authorInfoLabel = new QLabel(this);
    authorInfoLabel->setText(
        i18nc("@info Config dialog, annotations page", "<b>Note:</b> the information here is used only for annotations. The information is saved in annotated documents, and so will be transmitted together with the document."));
    authorInfoLabel->setWordWrap(true);
    layout->addRow(authorInfoLabel);
    // END Author row

    // BEGIN Annotation prefill with text: Check box to choose if annotations shall be prefilled with selected text
    QCheckBox *prefillAnnotations = new QCheckBox(this);
    prefillAnnotations->setText(i18nc("@option:check Config dialog, annotations page", "Prefill new annotations with the selected text."));
    prefillAnnotations->setObjectName(QStringLiteral("kcfg_PrefillAnnotations"));
    layout->addRow(QString(), prefillAnnotations);
    // END Annotation prefill

    // Silly 1Em spacer:
    layout->addRow(new QLabel(this));

    // BEGIN Quick annotation tools section: WidgetAnnotTools manages tools.
    QLabel *toolsLabel = new QLabel(this);
    toolsLabel->setText(i18nc("@label Config dialog, annotations page, heading line for Quick Annotations tool manager", "<h3>Quick Annotation Tools</h3>"));
    layout->addRow(toolsLabel);

    WidgetAnnotTools *kcfg_QuickAnnotationTools = new WidgetAnnotTools(this);
    kcfg_QuickAnnotationTools->setObjectName(QStringLiteral("kcfg_QuickAnnotationTools"));
    layout->addRow(kcfg_QuickAnnotationTools);
    // END Quick annotation tools section
}

#include "moc_dlgannotations.cpp"
