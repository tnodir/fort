#ifndef DEVICE_H
#define DEVICE_H

#include <QByteArray>
#include <QObject>

#include "classhelpers.h"

struct _OVERLAPPED;

class Device
{
    Q_GADGET

public:
    enum OpenFlag : qint8 {
        ReadOnly = 0x01,
        ReadWrite = 0x02,
        Overlapped = 0x04,
    };
    Q_ENUM(OpenFlag)
    Q_DECLARE_FLAGS(OpenFlags, OpenFlag)

    struct IoBuffer
    {
        IoBuffer() = default;
        IoBuffer(QByteArray &array) : size(int(array.size())), data(array.data()) { }

        int size = 0;
        char *data = nullptr;
    };

    class IoOverlapped
    {
    public:
        explicit IoOverlapped();
        ~IoOverlapped();
        CLASS_DELETE_COPY_MOVE(IoOverlapped)

    private:
        friend class Device;

        _OVERLAPPED *overlapped();

        void reset();

    private:
        quint64 m_data[4] = {};
    };

    explicit Device();
    virtual ~Device();
    CLASS_DELETE_COPY_MOVE(Device)

    bool isOverlapped() const { return (m_flags & Overlapped) != 0; }

    bool isOpened() const;

public slots:
    bool open(const QString &filePath, quint32 flags = ReadWrite);
    bool close();

    bool cancelIo(IoOverlapped &ov);

    bool ioctl(quint32 code, const IoBuffer &in = {}, const IoBuffer &out = {},
            qsizetype *retSize = nullptr);

    bool ioctlStart(
            IoOverlapped &ov, quint32 code, const IoBuffer &in = {}, const IoBuffer &out = {});
    bool ioctlWait(IoOverlapped &ov, qsizetype *retSize = nullptr);

private:
    quint32 m_flags = 0;

    void *m_handle = nullptr;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(Device::OpenFlags)

#endif // DEVICE_H
