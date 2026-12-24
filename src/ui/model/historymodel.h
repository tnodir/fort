#ifndef HISTORYMODEL_H
#define HISTORYMODEL_H

#include <QStringList>
#include <QVariantHash>
#include <QVector>

#include <common/common_types.h>
#include <stat/trafbytes.h>
#include <util/model/tablesqlmodel.h>

#include "connhistoryfilter.h"
#include "trafunittype.h"

class ConnTrafManager;

// The connections' history: the first rows by the sort, read at once by each reset.
// An inactive model (of a hidden tab) reads nothing till its activation
class HistoryModel : public TableSqlModel
{
    Q_OBJECT

public:
    static constexpr int maxRowCount = 5000;

    explicit HistoryModel(QObject *parent = nullptr);

    SqliteDb *sqliteDb() const override;

    void initialize();

    // The client has no DB till the history is enabled in the service
    bool isDbOpened() const;

    bool isActive() const { return m_isActive; }
    void setActive(bool v);

    const ConnHistoryFilter &filter() const { return m_filter; }
    void setFilter(const ConnHistoryFilter &filter);

    TrafUnitType::TrafUnit unit() const { return m_unitType.unit(); }
    void setUnit(TrafUnitType::TrafUnit v);

    // Of all the rows, the not shown ones too. The count is -1, when it isn't known
    int totalCount() const { return m_totalCount; }
    const TrafBytes &totalBytes() const { return m_totalBytes; }

public slots:
    void reset() override;

    // The same rows with the new ones
    void reload();

signals:
    void rowsAboutToBeReloaded();
    void rowsReloaded();

protected:
    // The program's text to sort by
    enum AppText : qint8 {
        AppTextNone = 0,
        AppTextName,
        AppTextFileName,
        AppTextFilePath,
    };

    // The WHERE's conditions with their variables
    struct SqlConds
    {
        void add(const QString &cond) { conds << cond; }
        void add(const QString &cond, const QString &varName, const QVariant &var);

        QString sqlWhere() const;

        QStringList conds;
        QVariantHash vars;
    };

    // A word of the search text, or its regular expression
    struct SearchTerm
    {
        bool isIp = false;
        bool isIPv6 = false;
        bool isRegexp = false;
        ip_addr_t ip = {};
        QString varName; // of the host name's pattern
    };

    const TrafUnitType &unitType() const { return m_unitType; }

    // Whether the rows are reloaded by the history's change
    virtual bool isAutoReloaded() const { return true; }

    virtual int loadedRowCount() const = 0;
    virtual const TrafBytes &loadedRowBytes(int row) const = 0;
    virtual void clearRows() = 0;
    virtual void appendRow(const SqliteStmt &stmt) = 0;

    // Unlike the DB's ids, not reused after the history's clearing
    virtual qint64 rowIdAt(int row) const = 0;

    virtual void fillConds(SqlConds &sqlConds) const;
    virtual void fillHostCond(SqlConds &sqlConds) const = 0;
    virtual QString sqlTermHostCond(const SearchTerm &term, SqlConds &sqlConds) const = 0;

    QString sqlConds() const { return m_sqlConds.sqlWhere(); }
    const QVariantHash &sqlVars() const { return m_sqlConds.vars; }

    // The count (-1, when it isn't known) and the bytes of all the found rows, without the WHERE
    virtual QString sqlTotals() const = 0;

    // The host name's match with the term's pattern
    static QString sqlTermNameCond(const QString &column, const SearchTerm &term);

    virtual AppText sortAppText() const { return AppTextNone; }

    // The place of the row's program by its sorted text
    static QString sqlAppOrder();

    void walkIds(const std::function<bool(int row, qint64 id)> &visit) const override;

    int doSqlCount() const override { return loadedRowCount(); }

private:
    void onHistoryChanged();
    void onAppInfosChanged();

    void loadRows();
    void loadTotals();
    void setTotals(int count, const TrafBytes &bytes);

    void fillAppCond(SqlConds &sqlConds) const;
    void fillTextConds(SqlConds &sqlConds) const;
    void addTermCond(const QString &word, bool isRegexp, SqlConds &sqlConds) const;
    QString sqlTermAppIds(const QString &word, bool isRegexp) const;

    void walkApps(const std::function<void(qint64 appId, const QString &appPath)> &visit) const;

    QVector<qint64> sortedAppIds() const;
    QString appText(const QString &appPath) const;
    void updateAppOrder();

private:
    bool m_isActive = false;
    bool m_isLoaded = false; // else to load by the activation

    int m_totalCount = 0;
    TrafBytes m_totalBytes;

    TrafUnitType m_unitType;

    ConnHistoryFilter m_filter;

    SqlConds m_sqlConds; // of the loaded rows

    QVector<qint64> m_sortedAppIds; // by the program's text
};

#endif // HISTORYMODEL_H
