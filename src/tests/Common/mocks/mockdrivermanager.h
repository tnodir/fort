#ifndef MOCKDRIVERMANAGER_H
#define MOCKDRIVERMANAGER_H

#include <googletest.h>

#include <driver/drivermanager.h>

class MockDriverManager : public DriverManager
{
    Q_OBJECT

public:
    explicit MockDriverManager(QObject *parent = nullptr);

    MOCK_METHOD(bool, writeApp, (QByteArray & buf, bool remove), (override));
    MOCK_METHOD(bool, writeRules, (QByteArray & buf, bool onlyFlags), (override));
    MOCK_METHOD(bool, writePending, (QByteArray & buf, quint32 code), (override));
};

#endif // MOCKDRIVERMANAGER_H
