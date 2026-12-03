#include "zipwriter.h"

#include <QtEndian>
#include <QtZlib/zlib.h>

namespace {

inline constexpr quint32 LocalHeaderSignature = 0x04034B50;
inline constexpr quint32 CentralHeaderSignature = 0x02014B50;
inline constexpr quint32 EndOfCentralDirSignature = 0x06054B50;

inline constexpr int EndOfCentralDirSize = 22;

inline constexpr quint16 ZipVersion = 20; // 2.0: deflate, folders
inline constexpr quint16 FlagUtf8Name = 0x0800;
inline constexpr quint16 MethodDeflate = 8;

inline constexpr qint64 MaxZipSize = 0xFFFFFFFF;
inline constexpr int MaxFileCount = 0xFFFF;

struct ZipEntry
{
    quint16 dosTime = 0;
    quint16 dosDate = 0;
    quint32 crc = 0;
    quint32 compressedSize = 0;
    quint32 size = 0;
    QByteArray name;
};

void appendU16(QByteArray &out, quint16 v)
{
    const quint16 le = qToLittleEndian(v);
    out.append(reinterpret_cast<const char *>(&le), sizeof(le));
}

void appendU32(QByteArray &out, quint32 v)
{
    const quint32 le = qToLittleEndian(v);
    out.append(reinterpret_cast<const char *>(&le), sizeof(le));
}

quint16 readU16(const QByteArray &data, int offset)
{
    return qFromLittleEndian<quint16>(data.constData() + offset);
}

quint32 readU32(const QByteArray &data, int offset)
{
    return qFromLittleEndian<quint32>(data.constData() + offset);
}

quint16 toDosTime(const QTime &time)
{
    return quint16((time.hour() << 11) | (time.minute() << 5) | (time.second() / 2));
}

quint16 toDosDate(const QDate &date)
{
    const int year = qBound(1980, date.year(), 2107);

    return quint16(((year - 1980) << 9) | (date.month() << 5) | date.day());
}

// The fields shared by the local and the central headers
void appendEntryFields(QByteArray &out, const ZipEntry &e)
{
    appendU16(out, ZipVersion); // version needed to extract
    appendU16(out, FlagUtf8Name);
    appendU16(out, MethodDeflate);
    appendU16(out, e.dosTime);
    appendU16(out, e.dosDate);
    appendU32(out, e.crc);
    appendU32(out, e.compressedSize);
    appendU32(out, e.size);
    appendU16(out, quint16(e.name.size()));
}

QByteArray localHeader(const ZipEntry &e)
{
    QByteArray out;
    appendU32(out, LocalHeaderSignature);
    appendEntryFields(out, e);
    appendU16(out, 0); // extra field length
    out.append(e.name);
    return out;
}

void appendCentralHeader(QByteArray &out, const ZipEntry &e, quint32 localHeaderOffset)
{
    appendU32(out, CentralHeaderSignature);
    appendU16(out, ZipVersion); // version made by: MS-DOS
    appendEntryFields(out, e);
    appendU16(out, 0); // extra field length
    appendU16(out, 0); // file comment length
    appendU16(out, 0); // disk number start
    appendU16(out, 0); // internal file attributes
    appendU32(out, 0); // external file attributes
    appendU32(out, localHeaderOffset);
    out.append(e.name);
}

QByteArray endOfCentralDir(quint16 fileCount, quint32 centralDirSize, quint32 centralDirOffset)
{
    QByteArray out;
    appendU32(out, EndOfCentralDirSignature);
    appendU16(out, 0); // number of this disk
    appendU16(out, 0); // disk with the central directory
    appendU16(out, fileCount); // on this disk
    appendU16(out, fileCount);
    appendU32(out, centralDirSize);
    appendU32(out, centralDirOffset);
    appendU16(out, 0); // comment length
    return out;
}

bool deflateRaw(const QByteArray &data, QByteArray &out)
{
    z_stream zs {};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY)
            != Z_OK)
        return false;

    out.resize(qsizetype(deflateBound(&zs, uLong(data.size()))));

    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    zs.avail_in = uInt(data.size());
    zs.next_out = reinterpret_cast<Bytef *>(out.data());
    zs.avail_out = uInt(out.size());

    const int res = deflate(&zs, Z_FINISH);

    out.resize(qsizetype(zs.total_out));

    deflateEnd(&zs);

    return res == Z_STREAM_END;
}

quint32 dataCrc(const QByteArray &data)
{
    const uLong crc = crc32(0L, Z_NULL, 0);

    return quint32(
            crc32(crc, reinterpret_cast<const Bytef *>(data.constData()), uInt(data.size())));
}

}

ZipWriter::ZipWriter(const QString &filePath) : m_file(filePath) { }

bool ZipWriter::create()
{
    m_fileCount = 0;
    m_centralDir.clear();

    return m_file.open(QFile::WriteOnly | QFile::NewOnly);
}

bool ZipWriter::openAppend()
{
    if (!m_file.open(QFile::ReadWrite))
        return false;

    if (!readCentralDir()) {
        m_file.close();
        return false;
    }

    return true;
}

bool ZipWriter::close()
{
    if (!m_file.isOpen())
        return false;

    const qint64 centralDirOffset = m_file.pos();

    const QByteArray endData =
            endOfCentralDir(m_fileCount, quint32(m_centralDir.size()), quint32(centralDirOffset));

    const bool ok = (centralDirOffset + m_centralDir.size() <= MaxZipSize)
            && m_file.write(m_centralDir) == m_centralDir.size()
            && m_file.write(endData) == endData.size() && m_file.flush();

    m_file.close();

    return ok;
}

bool ZipWriter::addFile(const QString &name, const QByteArray &data, const QDateTime &modTime)
{
    const qint64 offset = m_file.pos();

    if (!canAddFile(offset, data.size()))
        return false;

    QByteArray compressed;
    if (!deflateRaw(data, compressed))
        return false;

    const QDateTime time = modTime.isValid() ? modTime : QDateTime::currentDateTime();

    const ZipEntry e = {
        .dosTime = toDosTime(time.time()),
        .dosDate = toDosDate(time.date()),
        .crc = dataCrc(data),
        .compressedSize = quint32(compressed.size()),
        .size = quint32(data.size()),
        .name = name.toUtf8(),
    };

    const QByteArray header = localHeader(e);

    if (m_file.write(header) != header.size() || m_file.write(compressed) != compressed.size())
        return false;

    appendCentralHeader(m_centralDir, e, quint32(offset));
    ++m_fileCount;

    return true;
}

void ZipWriter::remove()
{
    m_file.close();
    m_file.remove();
}

bool ZipWriter::canAddFile(qint64 offset, qsizetype dataSize) const
{
    return m_fileCount < MaxFileCount && offset <= MaxZipSize && dataSize <= MaxZipSize;
}

qint64 ZipWriter::readEndOfCentralDir(QByteArray &endData)
{
    const qint64 endOffset = m_file.size() - EndOfCentralDirSize;

    if (endOffset < 0 || !m_file.seek(endOffset))
        return -1;

    endData = m_file.read(EndOfCentralDirSize);

    const bool ok = endData.size() == EndOfCentralDirSize
            && readU32(endData, 0) == EndOfCentralDirSignature;

    return ok ? endOffset : -1;
}

bool ZipWriter::readCentralDir()
{
    QByteArray endData;

    const qint64 endOffset = readEndOfCentralDir(endData);
    if (endOffset < 0)
        return false;

    const quint32 centralDirSize = readU32(endData, 12);
    const quint32 centralDirOffset = readU32(endData, 16);

    if (qint64(centralDirOffset) + centralDirSize != endOffset || !m_file.seek(centralDirOffset))
        return false;

    m_centralDir = m_file.read(centralDirSize);
    m_fileCount = readU16(endData, 10);

    return m_centralDir.size() == qsizetype(centralDirSize) && m_file.resize(centralDirOffset)
            && m_file.seek(centralDirOffset);
}
