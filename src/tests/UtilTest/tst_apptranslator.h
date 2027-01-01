#pragma once

#include <googletest.h>

#include <util/apptranslator.h>

class AppTranslatorTest : public Test
{
};

TEST_F(AppTranslatorTest, sourceTextScope)
{
    const AppTranslator translator;

    // No translations are loaded
    ASSERT_TRUE(translator.translate("Context", "Text").isNull());

    {
        const AppTranslator::SourceTextScope scope;
        {
            const AppTranslator::SourceTextScope innerScope;
        }

        ASSERT_EQ(translator.translate("Context", "Text"), "Text");
    }

    ASSERT_TRUE(translator.translate("Context", "Text").isNull());
}
