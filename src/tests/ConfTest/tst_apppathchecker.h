#pragma once

#include <QEventLoop>
#include <QMutex>
#include <QScopedPointer>
#include <QSemaphore>
#include <QSharedPointer>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <googletest.h>

#include <appinfo/apppathchecker.h>
#include <util/fileutil.h>

class AppPathCheckerTest : public Test
{
    // Test interface
protected:
    void SetUp();

    // Each check waits for its answer
    struct Checks
    {
        QStringList paths() const
        {
            QMutexLocker locker(&mutex);
            return startedPaths;
        }

        mutable QMutex mutex;
        QStringList startedPaths;
        QStringList existingPaths; // in the actual case
        QString hiddenPath;
        QString hungPath; // waits for its own answer

        QSemaphore started;
        QSemaphore answers;
        QSemaphore hungAnswer;
        QSemaphore finished;
        QSemaphore released; // the check's function by the checker and its threads
    };

    void waitPathChecked();

protected:
    const QSharedPointer<Checks> m_checks { new Checks() };

    QScopedPointer<AppPathChecker> m_checker;
};

void AppPathCheckerTest::SetUp()
{
    const QSharedPointer<Checks> releaser(
            m_checks.data(), [checks = m_checks](Checks *) { checks->released.release(); });

    const auto checkFunc = [checks = releaser](const QString &path) {
        {
            QMutexLocker locker(&checks->mutex);
            checks->startedPaths.append(path);
        }
        checks->started.release();
        (path == checks->hungPath ? checks->hungAnswer : checks->answers).acquire();

        const auto index = checks->existingPaths.indexOf(path, 0, Qt::CaseInsensitive);
        const AppPathInfo pathInfo = {
            .isHidden = (path == checks->hiddenPath),
            .realPath = checks->existingPaths.value(index),
        };
        checks->finished.release();

        return pathInfo;
    };

    m_checker.reset(new AppPathChecker(checkFunc, /*typingInterval=*/0));
}

void AppPathCheckerTest::waitPathChecked()
{
    QEventLoop loop;
    QObject::connect(m_checker.data(), &AppPathChecker::pathChecked, &loop, &QEventLoop::quit);
    loop.exec();
}

TEST_F(AppPathCheckerTest, checkPath)
{
    m_checks->existingPaths = { "C:\\a.exe" };
    m_checks->answers.release(3);

    m_checker->checkPath("C:\\a.exe");
    ASSERT_TRUE(m_checker->filePath().isEmpty()); // till the answer
    ASSERT_FALSE(m_checker->isFileMissing());

    waitPathChecked();
    ASSERT_EQ(m_checker->filePath(), "C:\\a.exe");
    ASSERT_FALSE(m_checker->isFileMissing());

    // The unchanged path is checked again by the explicit call only
    m_checker->setPath("C:\\a.exe");
    ASSERT_EQ(m_checker->filePath(), "C:\\a.exe");

    m_checker->checkPath("C:\\a.exe");
    ASSERT_TRUE(m_checker->filePath().isEmpty());

    waitPathChecked();
    ASSERT_EQ(m_checker->filePath(), "C:\\a.exe");

    m_checker->checkPath("C:\\b.exe");
    ASSERT_FALSE(m_checker->isFileMissing());

    waitPathChecked();
    ASSERT_TRUE(m_checker->filePath().isEmpty());
    ASSERT_TRUE(m_checker->isFileMissing());

    m_checker->setPath({});
    ASSERT_FALSE(m_checker->isFileMissing());

    ASSERT_EQ(m_checks->paths(), QStringList({ "C:\\a.exe", "C:\\a.exe", "C:\\b.exe" }));
}

// The path's actual case doesn't replace the checked path
TEST_F(AppPathCheckerTest, realFilePath)
{
    m_checks->existingPaths = { "C:\\Dir\\A.exe" };
    m_checks->answers.release(2);

    m_checker->checkPath("C:\\dir\\a.exe");
    ASSERT_TRUE(m_checker->realFilePath().isEmpty()); // till the answer

    waitPathChecked();
    ASSERT_EQ(m_checker->filePath(), "C:\\dir\\a.exe");
    ASSERT_EQ(m_checker->realFilePath(), "C:\\Dir\\A.exe");

    m_checker->checkPath("C:\\dir\\b.exe");
    ASSERT_TRUE(m_checker->realFilePath().isEmpty());

    waitPathChecked();
    ASSERT_TRUE(m_checker->realFilePath().isEmpty()); // missing
    ASSERT_TRUE(m_checker->isFileMissing());
}

TEST_F(AppPathCheckerTest, hiddenFile)
{
    m_checks->existingPaths = { "C:\\a.exe", "C:\\b.exe" };
    m_checks->hiddenPath = "C:\\a.exe";
    m_checks->answers.release(2);

    m_checker->checkPath("C:\\a.exe");
    ASSERT_FALSE(m_checker->isFileHidden()); // till the answer

    waitPathChecked();
    ASSERT_TRUE(m_checker->isFileHidden());

    m_checker->checkPath("C:\\b.exe");
    ASSERT_FALSE(m_checker->isFileHidden());

    waitPathChecked();
    ASSERT_FALSE(m_checker->isFileHidden());
}

TEST_F(AppPathCheckerTest, pathInfo)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());

    const QString filePath = FileUtil::toNativeSeparators(dir.filePath("A.exe"));
    ASSERT_TRUE(AppInfoUtil::pathInfo(filePath).realPath.isEmpty());

    ASSERT_TRUE(FileUtil::writeFile(filePath, "a"));
    ASSERT_TRUE(AppInfoUtil::pathInfo(filePath.toLower()).realPath.endsWith("\\A.exe"));
    ASSERT_FALSE(AppInfoUtil::pathInfo(filePath).isHidden);

    ASSERT_TRUE(SetFileAttributesW((LPCWSTR) filePath.utf16(), FILE_ATTRIBUTE_HIDDEN));
    ASSERT_TRUE(AppInfoUtil::pathInfo(filePath).isHidden);
}

// Only the last path is checked after the pause
TEST_F(AppPathCheckerTest, checkTypedPath)
{
    m_checks->existingPaths = { "C:\\a", "C:\\a.exe" };
    m_checks->answers.release(2);

    m_checker->setPath("C:\\a");
    m_checker->setPath("C:\\a.ex");
    m_checker->setPath("C:\\a.exe");

    waitPathChecked();
    ASSERT_EQ(m_checker->filePath(), "C:\\a.exe");
    ASSERT_EQ(m_checks->paths(), QStringList({ "C:\\a.exe" }));

    // The changed path has no answer yet
    m_checker->setPath("C:\\a");
    ASSERT_TRUE(m_checker->filePath().isEmpty());

    waitPathChecked();
    ASSERT_EQ(m_checker->filePath(), "C:\\a");
}

// The path doesn't wait for the former one's hung check, whose later answer is dropped
TEST_F(AppPathCheckerTest, dropOutdatedAnswer)
{
    m_checks->existingPaths = { "C:\\a.exe" };
    m_checks->hungPath = "C:\\a.exe";

    QSignalSpy spy(m_checker.data(), &AppPathChecker::pathChecked);

    m_checker->checkPath("C:\\a.exe");
    m_checks->started.acquire();

    m_checks->answers.release();
    m_checker->checkPath("C:\\b.exe");

    waitPathChecked();
    ASSERT_EQ(spy.count(), 1);
    ASSERT_TRUE(m_checker->filePath().isEmpty()); // missing
    ASSERT_EQ(m_checks->paths(), QStringList({ "C:\\a.exe", "C:\\b.exe" }));

    m_checks->hungAnswer.release();
    ASSERT_FALSE(spy.wait(100));
    ASSERT_TRUE(m_checker->filePath().isEmpty());

    // The dropped answer doesn't stop the path's next check
    m_checks->hungAnswer.release();
    m_checker->checkPath("C:\\a.exe");

    waitPathChecked();
    ASSERT_EQ(m_checker->filePath(), "C:\\a.exe");
}

// The answer is of the path typed again meanwhile
TEST_F(AppPathCheckerTest, checkPathTypedAgain)
{
    m_checks->existingPaths = { "C:\\a.exe" };

    m_checker->checkPath("C:\\a.exe");
    m_checks->started.acquire();

    m_checker->setPath("C:\\a.ex");
    m_checker->setPath("C:\\a.exe");

    m_checks->answers.release();

    waitPathChecked();
    ASSERT_EQ(m_checker->filePath(), "C:\\a.exe");
    ASSERT_EQ(m_checks->paths(), QStringList({ "C:\\a.exe" }));
}

// The cleared path isn't checked, the next one is
TEST_F(AppPathCheckerTest, clearPath)
{
    m_checks->existingPaths = { "C:\\a.exe", "C:\\b.exe" };

    QSignalSpy spy(m_checker.data(), &AppPathChecker::pathChecked);

    m_checker->checkPath("C:\\a.exe");
    m_checks->started.acquire();

    m_checker->setPath({});
    m_checks->answers.release(2);
    m_checks->finished.acquire();

    m_checker->setPath("C:\\b.exe");

    waitPathChecked();
    ASSERT_EQ(spy.count(), 1);
    ASSERT_EQ(m_checker->filePath(), "C:\\b.exe");
    ASSERT_EQ(m_checks->paths(), QStringList({ "C:\\a.exe", "C:\\b.exe" }));
}

// The hung check isn't waited for, its later answer has no receiver
TEST_F(AppPathCheckerTest, destroyWhileChecking)
{
    m_checker->checkPath("C:\\a.exe");
    m_checks->started.acquire();

    m_checker.reset();

    m_checks->answers.release();
    m_checks->released.acquire(); // the thread ends
}
