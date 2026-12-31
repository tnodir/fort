#include "apppathchecker.h"

#include <QMutex>

#include <thread>

#include <util/osutil.h>

#include "appinfoutil.h"

// Shared with the check's thread, which may outlive the checker
struct AppPathCheckReceiver
{
    QMutex mutex;
    AppPathChecker *checker = nullptr;
};

AppPathChecker::AppPathChecker(QObject *parent) :
    AppPathChecker(&AppInfoUtil::realFilePath, TypingInterval, parent)
{
}

AppPathChecker::AppPathChecker(const CheckFunc &checkFunc, int typingInterval, QObject *parent) :
    QObject(parent), m_receiver(new AppPathCheckReceiver()), m_checkFunc(checkFunc)
{
    m_receiver->checker = this;

    m_typingTimer.setSingleShot(true);
    m_typingTimer.setInterval(typingInterval);

    connect(&m_typingTimer, &QTimer::timeout, this, &AppPathChecker::startCheck);
}

AppPathChecker::~AppPathChecker()
{
    QMutexLocker locker(&m_receiver->mutex);

    m_receiver->checker = nullptr;
}

void AppPathChecker::setPath(const QString &path)
{
    if (path == m_path)
        return;

    resetPath(path);

    m_typingTimer.start(); // restarts the pause
}

void AppPathChecker::checkPath(const QString &path)
{
    resetPath(path);

    startCheck();
}

void AppPathChecker::resetPath(const QString &path)
{
    m_typingTimer.stop();

    m_path = path;
    m_realPath.clear();
    m_isChecked = false;
}

void AppPathChecker::startCheck()
{
    // The path typed again takes the answer of its running check
    if (m_path.isEmpty() || m_checkingPaths.contains(m_path))
        return;

    m_checkingPaths.insert(m_path);

    runCheckThread();
}

void AppPathChecker::finishCheck(const QString &path, const QString &realPath)
{
    m_checkingPaths.remove(path);

    if (path != m_path)
        return;

    m_typingTimer.stop();

    m_isChecked = true;
    m_realPath = realPath;

    emit pathChecked();
}

// The file system's call can't be interrupted: neither the checker's destruction nor the
// application's exit waits for the detached thread, unlike the thread pool's one
void AppPathChecker::runCheckThread()
{
    std::thread([receiver = m_receiver, checkFunc = m_checkFunc, path = m_path] {
        OsUtil::setCurrentThreadName("AppPathChecker");

        const QString realPath = checkFunc(path);

        QMutexLocker locker(&receiver->mutex);

        AppPathChecker *checker = receiver->checker;
        if (!checker)
            return;

        QMetaObject::invokeMethod(
                checker, [=] { checker->finishCheck(path, realPath); }, Qt::QueuedConnection);
    }).detach();
}
