#include "conntextmatcher.h"

#include <QStringList>

#include <appinfo/appinfocache.h>
#include <fortglobal.h>
#include <util/conf/conn.h>
#include <util/fileutil.h>
#include <util/net/countryrange.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>
#include <util/textmatcher.h>

#include "connlistmodel.h"

using namespace Fort;

namespace {

QString connSearchText(const Conn &conn, const QString &appText, const QString &procText)
{
    const bool isIPv6 = conn.isIPv6;

    const QStringList list = {
        appText,
        QString::number(conn.pid),
        procText,
        NetUtil::protocolName(conn.ipProto),
        NetFormatUtil::ipToText(conn.localIp, isIPv6),
        NetUtil::serviceName(conn.localPort),
        QString::number(conn.localPort),
        NetFormatUtil::ipToText(conn.remoteIp, isIPv6),
        conn.remoteHost,
        NetUtil::serviceName(conn.remotePort),
        QString::number(conn.remotePort),
        CountryRange::codeText(conn.country),
        ConnListModel::directionText(conn.inbound),
        ConnListModel::actionText(conn.blocked),
        ConnListModel::reasonDetailsText(conn),
    };

    return list.join('\n');
}

}

bool ConnTextMatcher::isConnMatched(const Conn &conn, const QString &procText)
{
    if (m_textMatcher.isEmpty())
        return true;

    return m_textMatcher.isMatched(connSearchText(conn, appText(conn.appPath), procText));
}

bool ConnTextMatcher::isProcMatched(const QString &appPath, quint32 pid, const QString &procText)
{
    if (m_textMatcher.isEmpty())
        return true;

    return m_textMatcher.isMatched(
            appText(appPath) + '\n' + QString::number(pid) + '\n' + procText);
}

const QString &ConnTextMatcher::appText(const QString &appPath)
{
    QString &text = m_appTexts[appPath];

    if (text.isEmpty()) {
        // The file name apart from the path: for a regular expression's "^"
        text = FileUtil::fileName(appPath) + '\n' + appPath + '\n'
                + appInfoCache()->appName(appPath);
    }

    return text;
}
