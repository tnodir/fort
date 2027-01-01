#pragma once

#include <googletest.h>

#include <fortsettings.h>

class FortSettingsTest : public Test
{
};

TEST_F(FortSettingsTest, controlArguments)
{
    FortSettings settings;
    settings.processArguments({ "fort", "-c", "prog", "list", "--json", "-o", "a.txt" });

    ASSERT_TRUE(settings.hasControlCommand());
    ASSERT_TRUE(settings.argumentsError().isEmpty());
    ASSERT_EQ(settings.controlCommand(), "prog");
    ASSERT_EQ(settings.args(), QStringList({ "list" }));
    ASSERT_EQ(settings.outputPath(), "a.txt");
    ASSERT_TRUE(settings.isJson());
}

TEST_F(FortSettingsTest, controlArgumentsError)
{
    // Not exited and no message box
    for (const QStringList &args : { QStringList { "fort", "-c", "prog", "list", "--unknown" },
                 QStringList { "fort", "-c", "prog", "list", "-o" },
                 QStringList { "fort", "--json=1", "-c", "prog" }, QStringList { "fort", "-c" } }) {
        FortSettings settings;
        settings.processArguments(args);

        ASSERT_TRUE(settings.hasControlCommand()) << args.join(' ').toStdString();
        ASSERT_FALSE(settings.argumentsError().isEmpty()) << args.join(' ').toStdString();
    }
}

TEST_F(FortSettingsTest, controlCommandOption)
{
    FortSettings settings;
    settings.processArguments({ "fort", "-c", "--json", "prog", "list" });

    ASSERT_TRUE(settings.hasControlCommand());
    ASSERT_TRUE(settings.argumentsError().isEmpty());
    ASSERT_EQ(settings.controlCommand(), "--json");
    ASSERT_TRUE(settings.isJson());
}
