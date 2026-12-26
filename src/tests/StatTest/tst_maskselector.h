#pragma once

#include <QCoreApplication>
#include <QMenu>
#include <QStringListModel>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <form/controls/pushbutton.h>
#include <form/controls/selector/maskselector.h>

class TestMaskSelector : public MaskSelector
{
public:
    explicit TestMaskSelector(QStringListModel *listModel, bool zeroItemEnabled) :
        MaskSelector(listModel, WindowGroups, ":/icons/application_double.png"),
        m_listModel(listModel)
    {
        setMaxCount(16);
        setZeroItemEnabled(zeroItemEnabled);
        retranslateUi();
    }

    // The height of the menu being opened
    int menuHeight() const
    {
        QMenu *menu = menuButton()->menu();

        emit menu->aboutToShow();

        return menu->sizeHint().height();
    }

protected:
    QString titleText() const override { return "Items"; }
    QString zeroItemText() const override { return "No Item"; }
    MaskSelectorItem itemAt(int row) const override
    {
        return { row + 1, m_listModel->stringList().at(row) };
    }

private:
    QStringListModel *m_listModel = nullptr;
};

class MaskSelectorTest : public testing::TestWithParam<bool>
{
protected:
    static int newMenuHeight(const QStringList &items)
    {
        QStringListModel listModel(items);
        TestMaskSelector selector(&listModel, GetParam());

        return selector.menuHeight();
    }

    static void processEvents()
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
    }
};

TEST_P(MaskSelectorTest, menuHeightFollowsList)
{
    const QStringList list1 = { "A" };
    const QStringList list2 = { "A", "B" };
    const QStringList list3 = { "A", "B", "C" };

    QStringListModel listModel(list2);
    TestMaskSelector selector(&listModel, GetParam());

    const int height2 = selector.menuHeight();
    ASSERT_EQ(height2, newMenuHeight(list2));

    // Removed
    listModel.setStringList(list1);
    processEvents();

    const int height1 = selector.menuHeight();
    ASSERT_LT(height1, height2);
    ASSERT_EQ(height1, newMenuHeight(list1));

    // Added
    listModel.setStringList(list3);
    processEvents();

    const int height3 = selector.menuHeight();
    ASSERT_GT(height3, height2);
    ASSERT_EQ(height3, newMenuHeight(list3));
}

INSTANTIATE_TEST_SUITE_P(ZeroItem, MaskSelectorTest, testing::Bool());
