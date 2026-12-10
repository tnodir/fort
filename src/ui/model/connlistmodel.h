#ifndef CONNLISTMODEL_H
#define CONNLISTMODEL_H

#include <common/fortdef.h>
#include <util/conf/conn.h>
#include <util/model/tablesqlmodel.h>

#include "connlistcolumn.h"

class StatConnManager;

// The connection with its ids in the databases
struct ConnRow : TableRow, Conn
{
    quint32 confAppId = 0;
    quint32 inheritConfAppId = 0;

    qint64 connId = 0;
    qint64 appId = 0;
};

class ConnListModel : public TableSqlModel
{
    Q_OBJECT

public:
    // The connection's way by its App's proxy
    enum ProxyRoute : qint8 {
        ProxyRouteProxied = 0,
        ProxyRouteDirect, // skipped by the proxy's networks or Zones
        ProxyRouteDirectDns, // the DNS Client's query, skipped by the proxy of all programs
    };

    explicit ConnListModel(QObject *parent = nullptr);

    SqliteDb *sqliteDb() const override;

    void initialize();

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    const ConnRow &connRowAt(int row) const;

    QString rowsAsFilter(const QVector<int> &rows) const;

    // The columns are of the sqlBase(), without the sqlExtraColumns()
    static constexpr int connRowColumnCount = 32;
    static void fillConnRow(ConnRow &connRow, const SqliteStmt &stmt);

    // The connection's text, tool tip, icon or font
    static QVariant connData(const ConnRow &connRow, ConnListColumn column, int role);

    // The recorded host's name, else the address; the tool tip shows both
    static QString recordedHostText(const Conn &conn, int role = Qt::DisplayRole);

    static QString reasonText(FortConnReason reason);
    static QString reasonIconPath(FortConnReason reason);
    static QString reasonDetailsText(const Conn &conn);
    // The reason with its cause on the next line
    static QString reasonCauseText(const Conn &conn);
    static QString terminatedText();
    static QString inheritedText(const Conn &conn);
    static QString injectedText();
    static QString proxyText(quint8 proxyId, ProxyRoute route, FortConnReason reason);
    static QString proxyBlockedText(
            FortConnReason reason, quint8 ipProto, quint16 remotePort, bool isIPv6);
    static QString appFileCauseText(FortConnReason reason, const QString &appPath);

    // Of a not proxied one; the DNS Client's query to a LAN's server is skipped by the networks
    static ProxyRoute directProxyRoute(
            const QString &appPath, quint8 ipProto, quint16 remotePort, bool localNet);

    // The country's flag; a local address without a country by its area's icon
    static QString countryIconPath(const Conn &conn);
    // The country's code is shown only for a country without an icon
    static QString countryText(const Conn &conn);
    static QString countryToolTip(const Conn &conn);

    /* The host's name or address with the port (by its service name, if known),
     * and the protocol if not TCP */
    static QString addressPortText(const QString &address, quint16 port, quint8 ipProto);

    static QString directionText(bool inbound);
    static QString directionIconPath(bool inbound);
    static QString trafficIconPath(bool inbound);
    static QString actionText(bool blocked, bool dropped = false);

    static QString columnName(const ConnListColumn column, int role = Qt::DisplayRole);
    static QString columnIconPath(const ConnListColumn column);

protected slots:
    virtual void updateConnIdRange();
    virtual void clearConnRows();
    virtual void reloadConnRows();
    virtual void updateConnHosts(qint64 connIdMin);

    /* The programs' and hosts' names are changed */
    virtual void refreshCachedTexts();

protected:
    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_connRow; }
    ConnRow &connRow() const { return m_connRow; }

    void fillQueryVarsForRow(QVariantHash & /*vars*/, int /*row*/) const override { }

    virtual StatConnManager *connManager() const;

    virtual void fillConnIdRange(qint64 &idMin, qint64 &idMax);

    /* The count of the last connections to show, 0: all */
    virtual int shownConnsLimit() const { return 0; }

    virtual bool isConnIdRangeOut(
            qint64 oldIdMin, qint64 oldIdMax, qint64 idMin, qint64 idMax) const;

    virtual qint64 connIdByIndex(int row) const;

    void walkIds(const std::function<bool(int row, qint64 id)> &visit) const override;

    int doSqlCount() const override;
    QString sqlBase() const override;

    /* The columns after the common ones, with the leading comma */
    virtual QString sqlExtraColumns() const { return {}; }

    virtual void loadConnRow(ConnRow &connRow, const SqliteStmt &stmt) const;

    QString sqlWhere() const override;
    QString sqlLimitOffset() const override;

    void resetConnRows(qint64 idMin, qint64 idMax);

private:
    qint64 connIdMin() const { return m_connIdMin; }
    void setConnIdMin(qint64 v) { m_connIdMin = v; }

    qint64 connIdMax() const { return m_connIdMax; }
    void setConnIdMax(qint64 v) { m_connIdMax = v; }

    void fillShownConnIdRange(qint64 &idMin, qint64 &idMax);

    int connIdCount() const;

    QVariant headerDataDisplay(int section, int role) const;
    QVariant headerDataDecoration(int section) const;

    void updateConnRows(qint64 oldIdMin, qint64 oldIdMax, qint64 idMin, qint64 idMax);
    void removeConnRows(qint64 idMin, int count);
    void insertConnRows(qint64 idMax, int count);

    static QString proxyBlockedIPv6Text(bool isIPv6);
    static QString bindBlockedText(bool inbound, quint8 ipProto);

private:
    qint64 m_connIdMin = 0;
    qint64 m_connIdMax = 0;

    mutable ConnRow m_connRow;
};

#endif // CONNLISTMODEL_H
