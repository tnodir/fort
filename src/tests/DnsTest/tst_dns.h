#pragma once

#include <QCryptographicHash>
#include <QDataStream>
#include <QEventLoop>
#include <QNetworkDatagram>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUdpSocket>
#include <QtEndian>

#include <memory>

#include <ares.h>

#include <googletest.h>

#include <dns/aresprivate.h>
#include <dns/dnsanswer.h>
#include <dns/dnsclientanswer.h>
#include <dns/dnshostsfile.h>
#include <dns/dnslistener.h>
#include <dns/dnsmulticastresolver.h>
#include <dns/dnsplainresolver.h>
#include <dns/dnsquery.h>
#include <dns/dnsutil.h>
#include <dns/hostzonesdb.h>
#include <dns/hostzonesfill.h>
#include <dns/hostzonessync.h>
#include <task/taskinfozonedownloader.h>
#include <util/fileutil.h>
#include <util/net/hostrange.h>
#include <util/net/netformatutil.h>
#include <util/osutil.h>

#include "dnstestutil.h"

class DnsTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();
};

void DnsTest::SetUp() { }

void DnsTest::TearDown() { }

namespace {

// The upstream's answer with a CNAME and an EDNS cookie
DnsRecordPtr createUpstreamAnswer()
{
    DnsRecordPtr record =
            createRecord(777, ARES_FLAG_QR | ARES_FLAG_RD | ARES_FLAG_RA, "www.example.com");

    ares_dns_rr_t *rr = nullptr;
    ares_dns_record_rr_add(&rr, record.get(), ARES_SECTION_ANSWER, "www.example.com",
            ARES_REC_TYPE_CNAME, ARES_CLASS_IN, 100);
    ares_dns_rr_set_str(rr, ARES_RR_CNAME_CNAME, "cdn.example.net");

    addAddressRr(record.get(), "cdn.example.net", "1.2.3.4", 60);
    addAddressRr(record.get(), "cdn.example.net", "5.6.7.8", 300);
    addAddressRr(record.get(), "cdn.example.net", "2001:db8::1", 30);

    ares_dns_rr_t *optRr = addOpt(record.get(), 1232);
    const unsigned char cookie[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    ares_dns_rr_set_opt(optRr, ARES_RR_OPT_OPTIONS, ARES_OPT_PARAM_COOKIE, cookie, sizeof(cookie));

    return record;
}

}

TEST_F(DnsTest, queryParse)
{
    DnsQuery query;

    ASSERT_TRUE(query.parse(writeQuery(0x1234, "Example.COM", /*withOpt=*/false)));
    ASSERT_EQ(query.id(), 0x1234);
    ASSERT_EQ(query.name(), "Example.COM");
    ASSERT_EQ(query.errorRcode(), ARES_RCODE_NOERROR);
    ASSERT_FALSE(query.hasOpt());
    ASSERT_EQ(query.udpSizeMax(), 512);

    ASSERT_TRUE(query.parse(writeQuery(1, "example.com", /*withOpt=*/true)));
    ASSERT_TRUE(query.hasOpt());
    ASSERT_EQ(query.udpSizeMax(), 4096);

    // Not a query
    ASSERT_FALSE(query.parse("bad"));
    ASSERT_FALSE(query.parse(DnsUtil::writeRecord(createUpstreamAnswer().get())));

    // Two questions
    {
        const DnsRecordPtr record = createRecord(2, 0, "a.com");
        ares_dns_record_query_add(record.get(), "b.com", ARES_REC_TYPE_A, ARES_CLASS_IN);

        ASSERT_FALSE(query.parse(DnsUtil::writeRecord(record.get())));
    }

    // Not a standard query
    {
        ares_dns_record_t *record = nullptr;
        ares_dns_record_create(&record, 3, 0, ARES_OPCODE_STATUS, ARES_RCODE_NOERROR);
        ares_dns_record_query_add(record, "a.com", ARES_REC_TYPE_A, ARES_CLASS_IN);

        const DnsRecordPtr recordPtr(record, &ares_dns_record_destroy);

        ASSERT_TRUE(query.parse(DnsUtil::writeRecord(record)));
        ASSERT_EQ(query.errorRcode(), ARES_RCODE_NOTIMP);
    }
}

TEST_F(DnsTest, rcodeAnswer)
{
    DnsQuery query;
    ASSERT_TRUE(query.parse(writeQuery(0x4321, "blocked.com", /*withOpt=*/false)));

    DnsAnswer answer;
    answer.setRcode(query, ARES_RCODE_NXDOMAIN);

    ASSERT_EQ(answer.rcode(), ARES_RCODE_NXDOMAIN);
    ASSERT_TRUE(answer.addresses().isEmpty());

    const DnsRecordPtr record = DnsUtil::parseRecord(answer.response());
    ASSERT_NE(record, nullptr);

    ASSERT_EQ(ares_dns_record_get_id(record.get()), 0x4321);
    ASSERT_EQ(ares_dns_record_get_flags(record.get()), ARES_FLAG_QR | ARES_FLAG_RD | ARES_FLAG_RA);
    ASSERT_EQ(ares_dns_record_get_rcode(record.get()), ARES_RCODE_NXDOMAIN);

    const char *name = nullptr;
    ASSERT_EQ(ares_dns_record_query_get(record.get(), 0, &name, nullptr, nullptr), ARES_SUCCESS);
    ASSERT_STREQ(name, "blocked.com");

    ASSERT_EQ(ares_dns_record_rr_cnt(record.get(), ARES_SECTION_AUTHORITY), 1);
    ASSERT_EQ(ares_dns_rr_get_type(
                      ares_dns_record_rr_get_const(record.get(), ARES_SECTION_AUTHORITY, 0)),
            ARES_REC_TYPE_SOA);
    ASSERT_EQ(DnsUtil::optIndex(record.get()), -1);

    // With EDNS
    ASSERT_TRUE(query.parse(writeQuery(1, "blocked.com", /*withOpt=*/true)));
    answer.setRcode(query, ARES_RCODE_SERVFAIL);

    const DnsRecordPtr optRecord = DnsUtil::parseRecord(answer.response());
    ASSERT_EQ(ares_dns_record_get_rcode(optRecord.get()), ARES_RCODE_SERVFAIL);
    ASSERT_EQ(ares_dns_record_rr_cnt(optRecord.get(), ARES_SECTION_AUTHORITY), 0);
    ASSERT_EQ(DnsUtil::optIndex(optRecord.get()), 0);
}

TEST_F(DnsTest, recordAnswer)
{
    const DnsRecordPtr upstreamRecord = createUpstreamAnswer();

    DnsQuery query;
    ASSERT_TRUE(query.parse(writeQuery(0x5555, "www.example.com", /*withOpt=*/false)));

    DnsAnswer answer;
    answer.setRecord(query, upstreamRecord.get(), query.udpSizeMax());

    const DnsAddresses &addresses = answer.addresses();
    ASSERT_FALSE(addresses.isEmpty());
    ASSERT_EQ(addresses.ttl(), 300);
    ASSERT_EQ(addresses.ip4Array(),
            QVector<quint32>(
                    { NetFormatUtil::textToIp4("1.2.3.4"), NetFormatUtil::textToIp4("5.6.7.8") }));
    ASSERT_EQ(addresses.ip6Array().size(), 1);
    ASSERT_EQ(NetFormatUtil::ip6ToText(addresses.ip6Array().at(0)), "2001:db8::1");

    ASSERT_EQ(answer.targetNames(), QStringList({ "cdn.example.net" }));

    // The client's id, without EDNS
    {
        const DnsRecordPtr record = DnsUtil::parseRecord(answer.response());
        ASSERT_NE(record, nullptr);

        ASSERT_EQ(ares_dns_record_get_id(record.get()), 0x5555);
        ASSERT_EQ(ares_dns_record_rr_cnt(record.get(), ARES_SECTION_ANSWER), 4);
        ASSERT_EQ(DnsUtil::optIndex(record.get()), -1);
    }

    // With EDNS: without the cookie
    {
        ASSERT_TRUE(query.parse(writeQuery(0x6666, "www.example.com", /*withOpt=*/true)));
        answer.setRecord(query, upstreamRecord.get(), query.udpSizeMax());

        const DnsRecordPtr record = DnsUtil::parseRecord(answer.response());
        const int optIndex = DnsUtil::optIndex(record.get());
        ASSERT_GE(optIndex, 0);

        const ares_dns_rr_t *rr =
                ares_dns_record_rr_get_const(record.get(), ARES_SECTION_ADDITIONAL, optIndex);
        ASSERT_EQ(ares_dns_rr_get_u16(rr, ARES_RR_OPT_UDP_SIZE), 1232);
        ASSERT_FALSE(ares_dns_rr_get_opt_byid(
                rr, ARES_RR_OPT_OPTIONS, ARES_OPT_PARAM_COOKIE, nullptr, nullptr));
    }

    // Truncated
    {
        DnsAnswer truncatedAnswer;
        truncatedAnswer.setRecord(query, upstreamRecord.get(), /*sizeMax=*/32);

        const DnsRecordPtr record = DnsUtil::parseRecord(truncatedAnswer.response());
        ASSERT_NE(record, nullptr);

        ASSERT_EQ(ares_dns_record_get_id(record.get()), 0x6666);
        ASSERT_NE(ares_dns_record_get_flags(record.get()) & ARES_FLAG_TC, 0);
        ASSERT_EQ(ares_dns_record_rr_cnt(record.get(), ARES_SECTION_ANSWER), 0);
    }
}

TEST_F(DnsTest, addressesAnswer)
{
    DnsQuery query;
    ASSERT_TRUE(query.parse(writeQuery(0x5555, "nas.fritz.box", /*withOpt=*/true)));
    ASSERT_EQ(query.type(), ARES_REC_TYPE_A);

    DnsAddresses addresses;
    addresses.addIp4(NetFormatUtil::textToIp4("192.168.1.5"));
    addresses.addTtl(60);

    DnsAnswer answer;
    answer.setAddresses(query, addresses, query.udpSizeMax());

    ASSERT_EQ(answer.rcode(), ARES_RCODE_NOERROR);
    ASSERT_EQ(answer.addresses().ip4Array(), addresses.ip4Array());

    // Of the question's name, as an upstream server's answer
    {
        DnsAnswer readAnswer;
        ASSERT_TRUE(readAnswer.setData(query, answer.response(), query.udpSizeMax()));

        ASSERT_EQ(readAnswer.rcode(), ARES_RCODE_NOERROR);
        ASSERT_EQ(readAnswer.addresses().ttl(), 60);
        ASSERT_EQ(readAnswer.addresses().ip4Array(), addresses.ip4Array());

        const DnsRecordPtr record = DnsUtil::parseRecord(answer.response());
        ASSERT_EQ(ares_dns_record_get_id(record.get()), 0x5555);
        ASSERT_GE(DnsUtil::optIndex(record.get()), 0);

        const ares_dns_rr_t *rr =
                ares_dns_record_rr_get_const(record.get(), ARES_SECTION_ANSWER, 0);
        ASSERT_STREQ(ares_dns_rr_get_name(rr), "nas.fritz.box");
    }

    // The name without addresses of the type
    {
        DnsAnswer emptyAnswer;
        emptyAnswer.setAddresses(query, {}, query.udpSizeMax());

        const DnsRecordPtr record = DnsUtil::parseRecord(emptyAnswer.response());
        ASSERT_NE(record, nullptr);
        ASSERT_EQ(ares_dns_record_get_rcode(record.get()), ARES_RCODE_NOERROR);
        ASSERT_EQ(ares_dns_record_rr_cnt(record.get(), ARES_SECTION_ANSWER), 0);
    }

    // Truncated
    {
        DnsAnswer truncatedAnswer;
        truncatedAnswer.setAddresses(query, addresses, /*sizeMax=*/32);

        const DnsRecordPtr record = DnsUtil::parseRecord(truncatedAnswer.response());
        ASSERT_NE(record, nullptr);
        ASSERT_NE(ares_dns_record_get_flags(record.get()) & ARES_FLAG_TC, 0);
        ASSERT_EQ(ares_dns_record_rr_cnt(record.get(), ARES_SECTION_ANSWER), 0);
    }
}

TEST_F(DnsTest, multicastResolverTypes)
{
    const DnsRecordPtr record = createRecord(1, ARES_FLAG_RD, "nas", ARES_REC_TYPE_MX);

    DnsRequest request;
    ASSERT_TRUE(request.query.parse(DnsUtil::writeRecord(record.get())));

    // Only the A and AAAA queries are resolved
    DnsMulticastResolver resolver;
    ASSERT_FALSE(resolver.resolve(request, "nas", DnsAnswer()));
}

TEST_F(DnsTest, dataAnswer)
{
    DnsQuery query;
    ASSERT_TRUE(query.parse(writeQuery(0x7777, "www.example.com", /*withOpt=*/false)));

    const auto setAnswerData = [&](const char *name, ares_dns_rec_type_t type,
                                       ares_dns_class_t qclass, quint16 flags) {
        ares_dns_record_t *record = nullptr;
        ares_dns_record_create(&record, 0, flags, ARES_OPCODE_QUERY, ARES_RCODE_NOERROR);
        const DnsRecordPtr recordPtr(record, &ares_dns_record_destroy);

        ares_dns_record_query_add(record, name, type, qclass);
        addAddressRr(record, name, "1.2.3.4", 60);

        DnsAnswer answer;
        return answer.setData(query, DnsUtil::writeRecord(record), query.udpSizeMax());
    };

    constexpr quint16 answerFlags = ARES_FLAG_QR | ARES_FLAG_RD | ARES_FLAG_RA;

    ASSERT_TRUE(setAnswerData("www.example.com", ARES_REC_TYPE_A, ARES_CLASS_IN, answerFlags));
    ASSERT_TRUE(setAnswerData("WWW.Example.COM", ARES_REC_TYPE_A, ARES_CLASS_IN, answerFlags));

    // Not a response
    ASSERT_FALSE(setAnswerData("www.example.com", ARES_REC_TYPE_A, ARES_CLASS_IN, ARES_FLAG_RD));

    // Another question's answer
    ASSERT_FALSE(setAnswerData("www.example.net", ARES_REC_TYPE_A, ARES_CLASS_IN, answerFlags));
    ASSERT_FALSE(setAnswerData("www.example.com", ARES_REC_TYPE_AAAA, ARES_CLASS_IN, answerFlags));
    ASSERT_FALSE(setAnswerData("www.example.com", ARES_REC_TYPE_A, ARES_CLASS_CHAOS, answerFlags));
}

TEST_F(DnsTest, hintsAnswer)
{
    const auto createHttpsRecord = [](quint16 flags) {
        ares_dns_record_t *record = nullptr;
        ares_dns_record_create(&record, 0x8888, flags, ARES_OPCODE_QUERY, ARES_RCODE_NOERROR);
        ares_dns_record_query_add(record, "www.example.com", ARES_REC_TYPE_HTTPS, ARES_CLASS_IN);

        return DnsRecordPtr(record, &ares_dns_record_destroy);
    };

    const auto addSvcbRr = [](ares_dns_record_t *record, ares_dns_rec_type_t type,
                                   const char *target, quint32 ttl) {
        ares_dns_rr_t *rr = nullptr;
        ares_dns_record_rr_add(
                &rr, record, ARES_SECTION_ANSWER, "www.example.com", type, ARES_CLASS_IN, ttl);

        const bool isHttps = (type == ARES_REC_TYPE_HTTPS);
        ares_dns_rr_set_u16(rr, isHttps ? ARES_RR_HTTPS_PRIORITY : ARES_RR_SVCB_PRIORITY,
                *target == '.' ? 1 : 0);
        ares_dns_rr_set_str(rr, isHttps ? ARES_RR_HTTPS_TARGET : ARES_RR_SVCB_TARGET, target);

        return rr;
    };

    const DnsRecordPtr record = createHttpsRecord(ARES_FLAG_QR | ARES_FLAG_RD | ARES_FLAG_RA);

    // The HTTPS record with an ALPN and both hints
    {
        ares_dns_rr_t *rr = addSvcbRr(record.get(), ARES_REC_TYPE_HTTPS, ".", 120);

        const unsigned char alpn[] = { 2, 'h', '2' };
        ares_dns_rr_set_opt(rr, ARES_RR_HTTPS_PARAMS, ARES_SVCB_PARAM_ALPN, alpn, sizeof(alpn));

        const unsigned char ip4Hint[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
        ares_dns_rr_set_opt(
                rr, ARES_RR_HTTPS_PARAMS, ARES_SVCB_PARAM_IPV4HINT, ip4Hint, sizeof(ip4Hint));

        const unsigned char ip6Hint[] = { 0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            1 };
        ares_dns_rr_set_opt(
                rr, ARES_RR_HTTPS_PARAMS, ARES_SVCB_PARAM_IPV6HINT, ip6Hint, sizeof(ip6Hint));
    }

    // The HTTPS record of the alias mode, without hints: its TTL isn't of the addresses
    addSvcbRr(record.get(), ARES_REC_TYPE_HTTPS, "cdn.example.net", 600);

    // The SVCB record of the service mode with a target and an IPv4 hint
    {
        ares_dns_rr_t *rr = addSvcbRr(record.get(), ARES_REC_TYPE_SVCB, "svc.example.net", 60);
        ares_dns_rr_set_u16(rr, ARES_RR_SVCB_PRIORITY, 1);

        const unsigned char ip4Hint[] = { 9, 9, 9, 9 };
        ares_dns_rr_set_opt(
                rr, ARES_RR_SVCB_PARAMS, ARES_SVCB_PARAM_IPV4HINT, ip4Hint, sizeof(ip4Hint));
    }

    DnsQuery query;
    ASSERT_TRUE(query.parse(DnsUtil::writeRecord(createHttpsRecord(ARES_FLAG_RD).get())));

    // The parameters as received
    const DnsRecordPtr parsedRecord = DnsUtil::parseRecord(DnsUtil::writeRecord(record.get()));
    ASSERT_NE(parsedRecord, nullptr);

    DnsAnswer answer;
    answer.setRecord(query, parsedRecord.get(), query.udpSizeMax());

    const DnsAddresses &addresses = answer.addresses();
    ASSERT_EQ(addresses.ttl(), 120);
    ASSERT_EQ(addresses.ip4Array(),
            QVector<quint32>({ NetFormatUtil::textToIp4("1.2.3.4"),
                    NetFormatUtil::textToIp4("5.6.7.8"), NetFormatUtil::textToIp4("9.9.9.9") }));
    ASSERT_EQ(addresses.ip6Array().size(), 1);
    ASSERT_EQ(NetFormatUtil::ip6ToText(addresses.ip6Array().at(0)), "2001:db8::1");

    // The targets of both modes, without the root names
    ASSERT_EQ(answer.targetNames(), QStringList({ "cdn.example.net", "svc.example.net" }));
}

TEST_F(DnsTest, listenerPaused)
{
    QUdpSocket portSocket;
    ASSERT_TRUE(portSocket.bind(QHostAddress::LocalHost, 0));
    const quint16 port = portSocket.localPort();
    portSocket.close();

    DnsListener listener;
    listener.setPort(port);
    ASSERT_TRUE(listener.listen());

    QByteArrayList queries;
    QEventLoop loop;
    QObject::connect(&listener, &DnsListener::queryReceived, &loop,
            [&](const DnsClient & /*client*/, const QByteArray &data) {
                queries.append(data);
                loop.quit();
            });

    QUdpSocket udpClient;

    // The listener's datagrams sent before the probe's one are notified before it
    QUdpSocket probe;
    ASSERT_TRUE(probe.bind(QHostAddress::LocalHost, 0));

    const auto waitProbe = [&] {
        QEventLoop probeLoop;
        QObject::connect(&probe, &QUdpSocket::readyRead, &probeLoop, &QEventLoop::quit);

        udpClient.writeDatagram("probe", QHostAddress::LocalHost, probe.localPort());
        probeLoop.exec();

        probe.receiveDatagram();
    };

    listener.setPaused(true);

    udpClient.writeDatagram("u1", QHostAddress::LocalHost, port);
    udpClient.writeDatagram("u2", QHostAddress::LocalHost, port);

    // The connection's data is read into its socket's buffer while the listener is paused
    QTcpServer *server = listener.findChild<QTcpServer *>();
    ASSERT_NE(server, nullptr);

    QEventLoop tcpLoop;
    QObject::connect(server, &QTcpServer::newConnection, &tcpLoop, [&] {
        QTcpSocket *socket = server->findChild<QTcpSocket *>();
        QObject::connect(socket, &QTcpSocket::readyRead, &tcpLoop, &QEventLoop::quit);
    });

    QTcpSocket tcpClient;
    tcpClient.connectToHost(QHostAddress::LocalHost, port);
    ASSERT_TRUE(tcpClient.waitForConnected());

    const QByteArray tcpQuery = "t1";
    const quint16 tcpQuerySize = qToBigEndian(quint16(tcpQuery.size()));
    tcpClient.write((const char *) &tcpQuerySize, sizeof(tcpQuerySize));
    tcpClient.write(tcpQuery);
    ASSERT_TRUE(tcpClient.waitForBytesWritten());

    tcpLoop.exec();

    waitProbe();

    ASSERT_TRUE(queries.isEmpty());

    listener.setPaused(false);

    ASSERT_EQ(queries.join(' '), QByteArray("u1 u2 t1"));

    // The socket is notified again
    udpClient.writeDatagram("u3", QHostAddress::LocalHost, port);
    loop.exec();

    ASSERT_EQ(queries.join(' '), QByteArray("u1 u2 t1 u3"));
}

TEST_F(DnsTest, hostZonesSync)
{
    Q_INIT_RESOURCE(dns_migrations);

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());

    const QString dbPath = dir.filePath("hosts.db");

    HostZonesDb db(dbPath);
    ASSERT_TRUE(db.open());

    HostRange hostRange;
    ASSERT_TRUE(hostRange.fromText("cdn.example.net"));
    ASSERT_TRUE(db.setZone(2, "c2", hostRange));

    const QByteArray binData = qCompress(QByteArray("www.example.com"));
    const QString checksum = QString::fromLatin1(
            QCryptographicHash::hash(binData, QCryptographicHash::Sha256).toHex());

    const QString cachePath = dir.filePath("1.bin");
    ASSERT_TRUE(FileUtil::writeFileData(cachePath, binData));

    const HostZonesSource source = {
        .hostsMask = 0b111,
        .enabledMask = 0b111,
        .zones = {
                { .zoneId = 1, .binChecksum = checksum, .cacheFilePath = cachePath },
                // The cache file being rewritten keeps the old names
                { .zoneId = 2, .binChecksum = "c2-new", .cacheFilePath = cachePath },
                { .zoneId = 3, .binChecksum = "c3", .cacheFilePath = dir.filePath("3.bin") },
        },
    };

    HostZonesSync sync;

    QEventLoop loop;
    bool changed = false;
    QObject::connect(&sync, &HostZonesSync::synced, &loop, [&](bool v) {
        changed = v;
        loop.quit();
    });

    sync.sync(dbPath, source);
    loop.exec();

    ASSERT_TRUE(changed);
    ASSERT_EQ(db.zonesMask(), 0b011);
    ASSERT_TRUE(FileUtil::fileExists(cachePath));

    // The commit of another connection
    db.setEnabledMask(0b111);
    ASSERT_EQ(db.match(u"www.example.com", 0b111), 0b001);
    ASSERT_EQ(db.match(u"cdn.example.net", 0b111), 0b010);

    sync.sync(dbPath, source);
    loop.exec();

    ASSERT_FALSE(changed);

    // The removed Zones
    sync.sync(dbPath, { .hostsMask = 0b001 });
    loop.exec();

    ASSERT_TRUE(changed);
    ASSERT_EQ(db.zonesMask(), 0b001);
}

TEST_F(DnsTest, hostZonesFill)
{
    Q_INIT_RESOURCE(dns_migrations);

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());

    const QString cachePath = dir.filePath("1.bin");
    ASSERT_TRUE(FileUtil::writeFileData(cachePath, "names"));

    const auto zoneSource = [&](const QString &checksum) -> HostZonesSource {
        return {
            .hostsMask = 0b001,
            .enabledMask = 0b001,
            .zones = { { .zoneId = 1, .binChecksum = checksum, .cacheFilePath = cachePath } },
        };
    };

    HostRange oldRange;
    ASSERT_TRUE(oldRange.fromText("old.example.com"));

    HostRange newRange;
    ASSERT_TRUE(newRange.fromText("new.example.com"));

    HostZonesDb db(dir.filePath("hosts.db"));
    ASSERT_TRUE(db.open());
    ASSERT_TRUE(db.setZone(1, "c1", oldRange));

    HostZonesFill fill(db);

    // The names of the Zone's cache file
    ASSERT_TRUE(fill.update(zoneSource("c1")));
    ASSERT_EQ(fill.filledMask(), 0b001);
    ASSERT_EQ(db.match(u"old.example.com", 0b001), 0b001);

    // The updated Zone's old names till the new ones are written
    ASSERT_FALSE(fill.update(zoneSource("c2")));
    ASSERT_FALSE(fill.hasZonesToFill(zoneSource("c2"), 0b001));
    ASSERT_EQ(db.match(u"old.example.com", 0b001), 0b001);

    // The removed Zone's names, its id reused by another Zone
    fill.removeZone(1);
    ASSERT_EQ(db.enabledMask(), 0);

    ASSERT_FALSE(fill.update(zoneSource("c3")));
    ASSERT_EQ(fill.filledMask(), 0);
    ASSERT_TRUE(fill.hasZonesToFill(zoneSource("c3"), 0b001));

    // The new Zone's names
    ASSERT_TRUE(db.setZone(1, "c3", newRange));

    ASSERT_TRUE(fill.update(zoneSource("c3")));
    ASSERT_EQ(db.match(u"new.example.com", 0b001), 0b001);
    ASSERT_EQ(db.match(u"old.example.com", 0b001), 0);

    // The forwarder's restart: the Zone removed meanwhile, its id reused
    db.close();
    fill.clear();
    ASSERT_TRUE(db.open());

    ASSERT_FALSE(fill.update(zoneSource("c4")));
    ASSERT_EQ(fill.filledMask(), 0);
    ASSERT_TRUE(fill.hasZonesToFill(zoneSource("c4"), 0b001));

    // No cache file to fill from
    HostZonesSource noFileSource = zoneSource("c4");
    noFileSource.zones[0].cacheFilePath = dir.filePath("2.bin");
    ASSERT_FALSE(fill.hasZonesToFill(noFileSource, 0b001));

    // The Zone's names of the cache file again
    ASSERT_TRUE(fill.update(zoneSource("c3")));
    ASSERT_EQ(fill.filledMask(), 0b001);

    // The Zone isn't a Hosts one anymore, then is one of another cache file
    ASSERT_TRUE(fill.update({}));
    ASSERT_EQ(fill.filledMask(), 0);

    ASSERT_FALSE(fill.update(zoneSource("c5")));
    ASSERT_EQ(fill.filledMask(), 0);
}

TEST_F(DnsTest, hostZonesOpenError)
{
    Q_INIT_RESOURCE(dns_migrations);

    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());

    // A folder isn't a DB file
    HostZonesDb db(dir.path());
    ASSERT_FALSE(db.open());
    ASSERT_FALSE(db.isOpened());
    ASSERT_FALSE(db.errorMessage().isEmpty());

    HostZonesSync sync;

    QEventLoop loop;
    QString errorMessage;
    QObject::connect(&sync, &HostZonesSync::synced, &loop, [&](bool /*changed*/, const QString &v) {
        errorMessage = v;
        loop.quit();
    });

    sync.sync(dir.path(), { .hostsMask = 0b001 });
    loop.exec();

    ASSERT_EQ(errorMessage, db.errorMessage());
}

TEST_F(DnsTest, resolverOwnQuery)
{
    // The upstream server
    QUdpSocket server;
    ASSERT_TRUE(server.bind(QHostAddress::LocalHost, 0));

    DnsPlainResolver resolver;
    ASSERT_TRUE(resolver.open({ QString("127.0.0.1:%1").arg(server.localPort()) }));

    DnsRequest request;
    ASSERT_TRUE(request.query.parse(writeQuery(0x1111, "loop.example", /*withOpt=*/false)));

    QEventLoop loop;
    DnsAnswer resolvedAnswer;
    QObject::connect(&resolver, &DnsPlainResolver::resolved, &loop,
            [&](const DnsRequest & /*request*/, const DnsAnswer &answer) {
                resolvedAnswer = answer;
                loop.quit();
            });

    resolver.resolve(request);

    ASSERT_TRUE(server.waitForReadyRead());

    const QNetworkDatagram datagram = server.receiveDatagram();

    // The resolver's query is its own one while it waits for the answer
    DnsQuery ownQuery;
    ASSERT_TRUE(ownQuery.parse(datagram.data()));
    ASSERT_EQ(ownQuery.name(), "loop.example");
    ASSERT_TRUE(resolver.isOwnQuery(ownQuery));

    // The client's query of another type with the same id
    const DnsRecordPtr otherRecord = DnsUtil::duplicateRecord(ownQuery.record(), ownQuery.id());
    ares_dns_record_query_set_type(otherRecord.get(), 0, ARES_REC_TYPE_AAAA);

    DnsQuery otherQuery;
    ASSERT_TRUE(otherQuery.parse(DnsUtil::writeRecord(otherRecord.get())));
    ASSERT_FALSE(resolver.isOwnQuery(otherQuery));

    DnsAnswer serverAnswer;
    serverAnswer.setRcode(ownQuery, ARES_RCODE_NXDOMAIN);
    server.writeDatagram(serverAnswer.response(), datagram.senderAddress(), datagram.senderPort());

    loop.exec();

    ASSERT_FALSE(resolver.isOwnQuery(ownQuery));

    // The client's id in the answer
    const DnsRecordPtr record = DnsUtil::parseRecord(resolvedAnswer.response());
    ASSERT_NE(record, nullptr);
    ASSERT_EQ(ares_dns_record_get_id(record.get()), 0x1111);
    ASSERT_EQ(ares_dns_record_get_rcode(record.get()), ARES_RCODE_NXDOMAIN);
    ASSERT_EQ(resolvedAnswer.rcode(), ARES_RCODE_NXDOMAIN);
}

TEST_F(DnsTest, aresRemoveLoopbackServers)
{
    ares_library_init(ARES_LIB_INIT_ALL);

    ares_channel_t *channel = nullptr;
    ares_options options = {};
    ASSERT_EQ(ares_init_options(&channel, &options, 0), ARES_SUCCESS);

    ASSERT_EQ(ares_set_servers_csv(
                      channel, "127.0.0.1,192.0.2.1:5353,[::1]:53,127.5.5.5,[2001:db8::1]"),
            ARES_SUCCESS);

    size_t generation = 0;
    ASSERT_EQ(ares_channel_remove_loopback_servers(channel, &generation), 2);
    ASSERT_NE(generation, 0);

    char *csv = ares_get_servers_csv(channel);
    ASSERT_STREQ(csv, "192.0.2.1:5353,[2001:db8::1]:53");
    ares_free_string(csv);

    // Unchanged servers aren't updated
    const size_t removedGeneration = generation;
    ASSERT_EQ(ares_channel_remove_loopback_servers(channel, &generation), 2);
    ASSERT_EQ(generation, removedGeneration);

    // No servers left
    ASSERT_EQ(ares_set_servers_csv(channel, "127.0.0.1,[::1]"), ARES_SUCCESS);
    ASSERT_EQ(ares_channel_remove_loopback_servers(channel, &generation), 0);

    ares_destroy(channel);
    ares_library_cleanup();
}

TEST_F(DnsTest, clientAnswerQueryResults)
{
    DnsClientAnswer answer;
    answer.readQueryResults(
            u"type: 5 example.cdn.net; ::ffff:1.2.3.4;2001:db8::1;type: 16 text;bad;;5.6.7.8;");

    const DnsAddresses &addresses = answer.addresses();
    ASSERT_EQ(addresses.ip4Array(),
            QVector<quint32>(
                    { NetFormatUtil::textToIp4("1.2.3.4"), NetFormatUtil::textToIp4("5.6.7.8") }));
    ASSERT_EQ(addresses.ip6Array().size(), 1);
    ASSERT_EQ(NetFormatUtil::ip6ToText(addresses.ip6Array().at(0)), "2001:db8::1");

    // Without addresses
    DnsClientAnswer emptyAnswer;
    emptyAnswer.readQueryResults(u"type: 5 alias.example.com;");
    ASSERT_TRUE(emptyAnswer.addresses().isEmpty());
}

namespace {

ProcessIpKey hostsFileKey(quint32 pid, const QString &ipText)
{
    ip_addr_t ip = {};
    bool isIPv6 = false;
    NetFormatUtil::textToIp(ipText, ip, isIPv6);

    return ProcessIpKey(pid, ip, isIPv6);
}

QByteArray hostsFileSection(quint16 tag, const QByteArray &data)
{
    QByteArray section;
    QDataStream stream(&section, QDataStream::WriteOnly);
    stream << tag << quint32(data.size());
    stream.writeRawData(data.constData(), int(data.size()));

    return section;
}

}

TEST_F(DnsTest, hostsFile)
{
    QTemporaryDir tempDir;
    const QString filePath = tempDir.filePath("dns-hosts.bin");

    const ProcessIpKey key4 = hostsFileKey(10, "1.2.3.4");
    const ProcessIpKey key6 = hostsFileKey(10, "2001:db8::1");
    const ProcessIpKey keyForwarder = hostsFileKey(0, "1.2.3.4");
    const ProcessIpKey keyExpired = hostsFileKey(20, "5.6.7.8");

    DnsHostsHash hosts(60000);
    hosts.insert(key4, "example.com", QDeadlineTimer(60000));
    hosts.insert(key6, "example.com", QDeadlineTimer(60000));
    hosts.insert(keyForwarder, "cdn.example.net", QDeadlineTimer(60000));
    hosts.insert(keyExpired, "old.example.org", QDeadlineTimer(0));

    ASSERT_TRUE(DnsHostsFile::write(filePath, hosts));

    const auto checkRead = [&](const QByteArray &data) {
        if (!FileUtil::writeFileData(filePath, data))
            return false;

        DnsHostsHash readHosts(60000);
        if (!DnsHostsFile::read(filePath, readHosts))
            return false;

        EXPECT_EQ(readHosts.value(key4), "example.com");
        EXPECT_EQ(readHosts.value(key6), "example.com");
        EXPECT_EQ(readHosts.value(keyForwarder), "cdn.example.net");
        EXPECT_TRUE(readHosts.value(keyExpired).isEmpty());
        return true;
    };

    const QByteArray data = FileUtil::readFileData(filePath);
    ASSERT_TRUE(checkRead(data));

    // A later version's section is skipped
    constexpr int headerSize = 4 + 2 + 8;
    ASSERT_TRUE(checkRead(QByteArray(data).insert(headerSize, hostsFileSection(0xFFFF, "abc"))));
    ASSERT_TRUE(checkRead(data + hostsFileSection(0xFFFE, "defg")));

    // A damaged file
    ASSERT_FALSE(checkRead(data.left(data.size() - 1)));
    ASSERT_FALSE(checkRead(data + hostsFileSection(1, "x")));

    // Another format's version
    QByteArray versionData = data;
    qToBigEndian<quint16>(2, versionData.data() + 4);
    ASSERT_FALSE(checkRead(versionData));

    // Written before the boot
    QByteArray oldData = data;
    qToBigEndian<qint64>(OsUtil::bootTime().toMSecsSinceEpoch() - 1000, oldData.data() + 6);
    ASSERT_FALSE(checkRead(oldData));

    // A damaged file doesn't change the names
    DnsHostsHash keptHosts(60000);
    keptHosts.insert(keyExpired, "kept.example.org", QDeadlineTimer(60000));
    ASSERT_TRUE(FileUtil::writeFileData(filePath, data.left(data.size() - 1)));
    ASSERT_FALSE(DnsHostsFile::read(filePath, keptHosts));
    ASSERT_TRUE(keptHosts.value(key4).isEmpty());
    ASSERT_EQ(keptHosts.value(keyExpired), "kept.example.org");
}
