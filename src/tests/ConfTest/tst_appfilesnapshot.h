#pragma once

#include <googletest.h>

#include <conf/app.h>

// The file's change against the snapshot by the mode of asking again
TEST(AppFileSnapshotTest, isChanged)
{
    const AppFileSnapshot snapshot = {
        .version = "2.10.0.5", .signer = "CN=Test", .signerRoot = "A", .hash = "a"
    };

    AppFileSnapshot file = snapshot;
    file.hash = "b";

    // The same publisher's update
    file.version = "3.0.0.0";
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));

    // The same version
    file.version = snapshot.version;
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));

    // The downgrade
    file.version = "2.9.0.0";
    ASSERT_TRUE(file.isDowngrade(snapshot));
    ASSERT_FALSE(snapshot.isDowngrade(file));
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskNever));

    // An unparsable version
    file.version = "";
    ASSERT_FALSE(file.isDowngrade(snapshot));
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));

    // Another root's certificate of the publisher's signer
    file.signerRoot = "B";
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));

    // Another publisher
    file.signerRoot = snapshot.signerRoot;
    file.signer = "CN=Other";
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskNever));

    // The same content
    file = snapshot;
    ASSERT_FALSE(file.isChanged(snapshot, IniOptions::FileChangeAskAny));
}

// A file whose hash can't be calculated is neither accepted nor taken as an update
TEST(AppFileSnapshotTest, emptyHash)
{
    const AppFileSnapshot unsignedFile = { .version = "1.0" };
    ASSERT_TRUE(unsignedFile.isChanged(unsignedFile, IniOptions::FileChangeAskPublisher));
    ASSERT_FALSE(unsignedFile.isChanged(unsignedFile, IniOptions::FileChangeAskNever));

    const AppFileSnapshot snapshot = {
        .version = "2.0", .signer = "CN=Test", .signerRoot = "A", .hash = "a"
    };

    AppFileSnapshot file = snapshot;
    file.version = "3.0";
    file.hash.clear();
    ASSERT_FALSE(file.isUpdate(snapshot));

    file.hash = "b";
    ASSERT_TRUE(file.isUpdate(snapshot));
}

// The same valid publisher's update, the snapshot updated by it
TEST(AppFileSnapshotTest, isUpdate)
{
    const AppFileSnapshot snapshot = {
        .version = "2.10.0.5", .signer = "CN=Test", .signerRoot = "A", .hash = "a"
    };

    AppFileSnapshot file = {
        .version = "3.0", .signer = "CN=Test", .signerRoot = "A", .hash = "b"
    };
    ASSERT_TRUE(file.isUpdate(snapshot));

    const AppFileSnapshot updated = snapshot.updatedBy(file);
    ASSERT_EQ(updated.version, file.version);
    ASSERT_EQ(updated.hash, file.hash);
    ASSERT_EQ(updated.prevVersion, snapshot.version);
    ASSERT_FALSE(updated.updateTime.isNull());

    // The replaced file isn't accepted anymore
    ASSERT_FALSE(snapshot.isUpdate(updated));
    ASSERT_TRUE(snapshot.isChanged(updated, IniOptions::FileChangeAskPublisher));

    // The same version
    file.version = snapshot.version;
    ASSERT_FALSE(file.isUpdate(snapshot));

    // Another root's certificate of the publisher's signer
    file.version = "3.0";
    file.signerRoot = "B";
    ASSERT_FALSE(file.isUpdate(snapshot));

    // Another publisher
    file.signerRoot = snapshot.signerRoot;
    file.signer = "CN=Other";
    ASSERT_FALSE(file.isUpdate(snapshot));

    // Unsigned
    file.signer.clear();
    ASSERT_FALSE(file.isUpdate(snapshot));

    // Without a hash
    file.hash.clear();
    ASSERT_TRUE(file.isChanged(snapshot, IniOptions::FileChangeAskPublisher));
}
