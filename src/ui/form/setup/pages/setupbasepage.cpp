#include "setupbasepage.h"

#include <QEvent>
#include <QLabel>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>
#include <util/guiutil.h>

namespace {

inline constexpr int hintIndent = 20; // under the text of a check box or a radio button

}

SetupBasePage::SetupBasePage(OptionsController *ctrl, QWidget *parent) : OptBasePage(ctrl, parent)
{
}

void SetupBasePage::setupPageLayout(QLayout *content)
{
    m_labelSummary = ControlUtil::createWordWrapLabel();
    m_labelSummary->setFont(GuiUtil::fontBold());

    m_labelDescription = ControlUtil::createWordWrapLabel();

    updateHintFonts();

    auto layout = new QVBoxLayout();
    layout->setSpacing(10);
    layout->addWidget(m_labelSummary);
    layout->addWidget(m_labelDescription);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(content);
    layout->addStretch();

    this->setLayout(layout);
}

void SetupBasePage::changeEvent(QEvent *event)
{
    OptBasePage::changeEvent(event);

    if (event->type() == QEvent::FontChange) {
        updateHintFonts();
    }
}

QLabel *SetupBasePage::createHintLabel()
{
    auto c = ControlUtil::createWordWrapLabel();
    c->setIndent(hintIndent);

    m_hintLabels.append(c);

    return c;
}

void SetupBasePage::updateHintFonts()
{
    // Only the size is set, the rest is inherited
    QFont font;
    font.setPointSize(this->font().pointSize() - 1);

    for (QLabel *label : std::as_const(m_hintLabels)) {
        label->setFont(font);
    }
}

void SetupBasePage::addWidgetWithHint(QBoxLayout *layout, QWidget *widget, QWidget *title)
{
    // The default Tahoma has no Medium weight
    (title ? title : widget)->setFont(GuiUtil::fontBold(QFont::DemiBold));

    auto pairLayout = new QVBoxLayout();
    pairLayout->setSpacing(2);
    pairLayout->addWidget(widget);
    pairLayout->addWidget(createHintLabel());

    layout->addLayout(pairLayout);
}

QWidget *SetupBasePage::addRowWithHint(QBoxLayout *layout, QLabel *label, QWidget *control)
{
    auto row = ControlUtil::wrapToWidget(ControlUtil::createRowLayout(label, control));

    addWidgetWithHint(layout, row, label);

    return row;
}

void SetupBasePage::onRetranslateUi()
{
    m_labelSummary->setText(summaryText());
    m_labelDescription->setText(descriptionText());

    const QStringList hints = hintTexts();

    for (int i = 0; i < m_hintLabels.size(); ++i) {
        m_hintLabels.at(i)->setText(hints.at(i));
    }
}
