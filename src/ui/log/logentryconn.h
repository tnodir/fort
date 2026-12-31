#ifndef LOGENTRYCONN_H
#define LOGENTRYCONN_H

#include <common/common_types.h>

#include <util/net/processipkey.h>

#include "logentryapp.h"

class LogEntryConn : public LogEntryApp
{
public:
    FortLogType type() const override { return FORT_LOG_TYPE_CONN; }

    bool dropped() const { return m_dropped; }
    void setDropped(bool v) { m_dropped = v; }

    // By the Terminating Rule
    bool terminated() const { return m_terminated; }
    void setTerminated(bool v) { m_terminated = v; }

    bool isIPv6() const { return m_isIPv6; }
    void setIsIPv6(bool isIPv6) { m_isIPv6 = isIPv6; }

    bool inbound() const { return m_inbound; }
    void setInbound(bool inbound) { m_inbound = inbound; }

    bool loopback() const { return m_loopback; }
    void setLoopback(bool loopback) { m_loopback = loopback; }

    bool localNet() const { return m_localNet; }
    void setLocalNet(bool v) { m_localNet = v; }

    bool inherited() const { return m_inherited; }
    void setInherited(bool inherited) { m_inherited = inherited; }

    bool injected() const { return m_injected; }
    void setInjected(bool v) { m_injected = v; }

    bool proxied() const { return m_proxied; }
    void setProxied(bool v) { m_proxied = v; }

    bool proxyRelay() const { return m_proxyRelay; }
    void setProxyRelay(bool v) { m_proxyRelay = v; }

    bool appAsked() const { return m_appAsked; }
    void setAppAsked(bool v) { m_appAsked = v; }

    // The program itself is alerted, unlike alerted(): by the Rule's Alert action
    bool appAlerted() const { return m_appAlerted; }
    void setAppAlerted(bool v) { m_appAlerted = v; }

    // The process is logged: the paths are of its Process New entry
    bool procLogged() const { return m_procLogged; }
    void setProcLogged(bool v) { m_procLogged = v; }

    // The connection logs its flow: the flow's bytes and closing follow
    bool flowLogging() const { return m_flowLogging; }
    void setFlowLogging(bool v) { m_flowLogging = v; }

    // The allowed flow's connection isn't logged by the flags: for the Activity only
    bool activityOnly() const { return m_activityOnly; }
    void setActivityOnly(bool v) { m_activityOnly = v; }

    // The remote host's name is by the DNS Client's answer to the process
    bool remoteHostOfProcess() const { return m_remoteHostOfProcess; }
    void setRemoteHostOfProcess(bool v) { m_remoteHostOfProcess = v; }

    QString inheritKernelPath() const { return m_inheritKernelPath; }
    void setInheritKernelPath(const QString &v) { m_inheritKernelPath = v; }

    QString inheritPath() const;

    quint8 reason() const { return m_reason; }
    void setReason(quint8 reason) { m_reason = reason; }

    quint8 ipProto() const { return m_ipProto; }
    void setIpProto(quint8 proto) { m_ipProto = proto; }

    quint8 zoneId() const { return m_zoneId; }
    void setZoneId(quint8 zoneId) { m_zoneId = zoneId; }

    // The proxied or relay's connection's proxy: of its origin; else of the outbound one's App
    quint8 proxyId() const { return m_proxyId; }
    void setProxyId(quint8 v) { m_proxyId = v; }

    quint16 ruleId() const { return m_ruleId; }
    void setRuleId(quint16 ruleId) { m_ruleId = ruleId; }

    quint16 localPort() const { return m_localPort; }
    void setLocalPort(quint16 port) { m_localPort = port; }

    quint16 remotePort() const { return m_remotePort; }
    void setRemotePort(quint16 port) { m_remotePort = port; }

    // The remote IP's country, 0 - no countries' table
    quint16 country() const { return m_country; }
    void setCountry(quint16 v) { m_country = v; }

    quint32 appId() const { return m_appId; }
    void setAppId(quint32 v) { m_appId = v; }

    qint64 connTime() const { return m_connTime; }
    void setConnTime(qint64 connTime) { m_connTime = connTime; }

    quint64 flowId() const { return m_flowId; }
    void setFlowId(quint64 v) { m_flowId = v; }

    const ip_addr_t &localIp() const { return m_localIp; }
    ip_addr_t &localIp() { return m_localIp; }
    void setLocalIp(const ip_addr_t ip) { m_localIp = ip; }

    quint32 localIp4() const { return m_localIp.v4; }
    void setLocalIp4(quint32 ip);

    QByteArrayView localIp6View() const;
    void setLocalIp6ByView(const QByteArrayView &ip);

    const ip_addr_t &remoteIp() const { return m_remoteIp; }
    ip_addr_t &remoteIp() { return m_remoteIp; }
    void setRemoteIp(const ip_addr_t ip) { m_remoteIp = ip; }

    quint32 remoteIp4() const { return m_remoteIp.v4; }
    void setRemoteIp4(quint32 ip);

    QByteArrayView remoteIp6View() const;
    void setRemoteIp6ByView(const QByteArrayView &ip);

    ProcessIpKey remoteIpKey() const { return ProcessIpKey(pid(), m_remoteIp, m_isIPv6); }

    // By the DNS Client's answer to the process, else by the DNS forwarder's answer
    const QString &remoteHost() const { return m_remoteHost; }
    void setRemoteHost(const QString &v) { m_remoteHost = v; }

    bool isAskPending() const;

private:
    bool m_dropped : 1 = false;
    bool m_terminated : 1 = false;
    bool m_isIPv6 : 1 = false;
    bool m_inbound : 1 = false;
    bool m_loopback : 1 = false;
    bool m_localNet : 1 = false;
    bool m_inherited : 1 = false;
    bool m_injected : 1 = false;
    bool m_proxied : 1 = false;
    bool m_proxyRelay : 1 = false;
    bool m_appAsked : 1 = false;
    bool m_appAlerted : 1 = false;
    bool m_procLogged : 1 = false;
    bool m_flowLogging : 1 = false;
    bool m_activityOnly : 1 = false;
    bool m_remoteHostOfProcess : 1 = false;
    quint8 m_reason = 0;
    quint8 m_ipProto = 0;
    quint8 m_zoneId = 0;
    quint8 m_proxyId = 0;
    quint16 m_ruleId = 0;
    quint16 m_localPort = 0;
    quint16 m_remotePort = 0;
    quint16 m_country = 0;
    quint32 m_appId = 0;
    qint64 m_connTime = 0;
    quint64 m_flowId = 0;
    ip_addr_t m_localIp;
    ip_addr_t m_remoteIp;
    QString m_remoteHost;
    QString m_inheritKernelPath;
};

#endif // LOGENTRYCONN_H
