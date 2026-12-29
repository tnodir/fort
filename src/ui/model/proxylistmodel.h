#ifndef PROXYLISTMODEL_H
#define PROXYLISTMODEL_H

#include <functional>

#include <sqlite/sqlite_types.h>

#include <conf/proxy.h>
#include <util/ioc/iocservice.h>
#include <util/model/tablesqlmodel.h>

enum class ProxyListColumn : qint8 {
    Name = 0,
    Type,
    Address,
    State,
    ModTime,
    Count,
};

// The password isn't read: ConfProxyManager::proxyPasswordById() reads it on edit
struct ProxyRow : TableRow, public Proxy
{
};

struct ProxyRelayProxyState;

class ProxyListModel : public TableSqlModel, public IocService
{
    Q_OBJECT

public:
    explicit ProxyListModel(QObject *parent = nullptr);

    SqliteDb *sqliteDb() const override;

    void setUp() override;

    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant headerData(
            int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    const ProxyRow &proxyRowAt(int row) const;

    // Adds the proxies' items to a combo box or a menu
    void addProxyItems(const std::function<void(const QString &name, int proxyId)> &addItem) const;

    static QString noProxyText();
    static QString unsetProxyText();
    static QString defaultProxyText();

    // The default Proxy's name or Off
    static QString defaultProxyName(quint8 proxyId);

    // The default Proxy of all programs
    static QString allProgramsText();
    static QString allProgramsToolTip();

    static QString unsupportedText();

    static QString errorText(const QString &errorMessage);

    // The proxy's refusal of UDP ASSOCIATE
    static QString udpRefusedText();
    static QString udpRefusedHint();

    static QString columnName(const ProxyListColumn column);

protected:
    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_proxyRow; }

    bool updateProxyRow(const QString &sql, const QVariantHash &vars, ProxyRow &proxyRow) const;

    QString sqlBase() const override;

private:
    void refreshDefaultProxy();
    void refreshStatus();

    QVariant dataDisplay(const QModelIndex &index) const;
    QVariant dataToolTip(const QModelIndex &index) const;
    QVariant dataDecoration(const QModelIndex &index) const;

    // Of the relay's connections through the proxy
    QVariant dataState(const QModelIndex &index, int role) const;

    bool isDefaultProxy(const QModelIndex &index) const;
    bool isHostUnresolved(const QModelIndex &index) const;

    static QString countsText(const ProxyRelayProxyState &state);
    static QString stateText(const ProxyRelayProxyState &state);
    static QString stateToolTip(const ProxyRelayProxyState &state);

private:
    mutable ProxyRow m_proxyRow;
};

#endif // PROXYLISTMODEL_H
