#ifndef ZIPWRITER_H
#define ZIPWRITER_H

#include <QByteArray>
#include <QDateTime>
#include <QFile>

// Writes a ZIP archive of deflated files, without ZIP64: up to 4 GB and 65535 files
class ZipWriter
{
public:
    explicit ZipWriter(const QString &filePath);

    // Fails when the file exists
    bool create();
    // Appends to an archive written by ZipWriter: without the archive's comment
    bool openAppend();
    bool close();

    // The name's folders are separated by '/'
    bool addFile(const QString &name, const QByteArray &data, const QDateTime &modTime);

    // Removes the written file, e.g. after a failure
    void remove();

private:
    bool canAddFile(qint64 offset, qsizetype dataSize) const;

    // Returns the record's offset, -1 when not found
    qint64 readEndOfCentralDir(QByteArray &endData);
    bool readCentralDir();

private:
    quint16 m_fileCount = 0;

    QFile m_file;
    QByteArray m_centralDir;
};

#endif // ZIPWRITER_H
