#ifndef APPPATHCHECKER_H
#define APPPATHCHECKER_H

#include <QObject>
#include <QSet>
#include <QSharedPointer>
#include <QTimer>

#include <functional>

#include <util/classhelpers.h>

#include "appinfoutil.h"

struct AppPathCheckReceiver;

// Checks in the background, whether the edited path's file exists: an unavailable server's path
// takes many seconds. The former paths' checks aren't waited for, their answers are dropped.
class AppPathChecker : public QObject
{
    Q_OBJECT

public:
    using CheckFunc = std::function<AppPathInfo(const QString &path)>;

    constexpr static int TypingInterval = 300; // to check a path being typed

    explicit AppPathChecker(QObject *parent = nullptr);
    // The function is called by the check's thread, also after the checker is destroyed
    explicit AppPathChecker(
            const CheckFunc &checkFunc, int typingInterval, QObject *parent = nullptr);
    ~AppPathChecker() override;
    CLASS_DELETE_COPY_MOVE(AppPathChecker)

    const QString &path() const { return m_path; }

    // The current path, if its file exists: empty till the check's end
    QString filePath() const { return m_pathInfo.realPath.isEmpty() ? QString() : m_path; }

    // The same in the file's actual case: to show it only, as the stored paths are normalized
    QString realFilePath() const { return m_pathInfo.realPath; }

    // The file's attribute: false till the check's end
    bool isFileHidden() const { return m_pathInfo.isHidden; }

    // The current path's check is ended: its file doesn't exist or isn't accessible
    bool isFileMissing() const { return m_isChecked && m_pathInfo.realPath.isEmpty(); }

    // Checks the changed path after a pause in its typing
    void setPath(const QString &path);

    // Checks the path at once, the unchanged one again
    void checkPath(const QString &path);

signals:
    void pathChecked();

private:
    void resetPath(const QString &path);

    void startCheck();
    void finishCheck(const QString &path, const AppPathInfo &pathInfo);

    void runCheckThread();

private:
    bool m_isChecked = false;

    const QSharedPointer<AppPathCheckReceiver> m_receiver;

    QTimer m_typingTimer;

    QString m_path;
    QSet<QString> m_checkingPaths; // by the running threads

    AppPathInfo m_pathInfo;

    const CheckFunc m_checkFunc;
};

#endif // APPPATHCHECKER_H
