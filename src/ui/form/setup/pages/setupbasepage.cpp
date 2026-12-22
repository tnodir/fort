#include "setupbasepage.h"

#include <QLabel>
#include <QVBoxLayout>

#include <form/controls/controlutil.h>

namespace {

inline constexpr int hintIndent = 20; // under the text of a check box or a radio button

}

SetupBasePage::SetupBasePage(OptionsController *ctrl, QWidget *parent) : OptBasePage(ctrl, parent)
{
}

void SetupBasePage::setupPageLayout(QLayout *content)
{
    m_labelDescription = ControlUtil::createLabel();
    m_labelDescription->setWordWrap(true);

    auto layout = new QVBoxLayout();
    layout->setSpacing(10);
    layout->addWidget(m_labelDescription);
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(content);
    layout->addStretch();

    this->setLayout(layout);
}

QLabel *SetupBasePage::createHintLabel()
{
    auto c = ControlUtil::createLabel();
    c->setWordWrap(true);
    c->setIndent(hintIndent);

    m_hintLabels.append(c);

    return c;
}

void SetupBasePage::addWidgetWithHint(QBoxLayout *layout, QWidget *widget)
{
    auto pairLayout = new QVBoxLayout();
    pairLayout->setSpacing(2);
    pairLayout->addWidget(widget);
    pairLayout->addWidget(createHintLabel());

    layout->addLayout(pairLayout);
}

void SetupBasePage::onRetranslateUi()
{
    m_labelDescription->setText(descriptionText());

    const QStringList hints = hintTexts();

    for (int i = 0; i < m_hintLabels.size(); ++i) {
        m_hintLabels.at(i)->setText(hints.at(i));
    }
}
