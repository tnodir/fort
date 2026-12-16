#ifndef CONNTEXTMATCHER_H
#define CONNTEXTMATCHER_H

#include <QHash>
#include <QString>

class Conn;
class TextMatcher;

// Matches the connections and the processes by the search text; the programs' texts are cached
class ConnTextMatcher
{
public:
    explicit ConnTextMatcher(const TextMatcher &textMatcher) : m_textMatcher(textMatcher) { }

    /* procText: the process's texts besides its PID */
    bool isConnMatched(const Conn &conn, const QString &procText = {});
    bool isProcMatched(const QString &appPath, quint32 pid, const QString &procText = {});

private:
    const QString &appText(const QString &appPath);

private:
    const TextMatcher &m_textMatcher;

    QHash<QString, QString> m_appTexts; // by app path
};

#endif // CONNTEXTMATCHER_H
