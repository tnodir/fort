#include "drivermanager.h"

#include <QLoggingCategory>
#include <QProcess>
#include <QThreadPool>

#include <conf/firewallconf.h>
#include <driver/drivercommon.h>
#include <util/fileutil.h>
#include <util/osutil.h>
#include <util/startuputil.h>

namespace {

const QLoggingCategory LC("driver.manager");

}

DriverManager::DriverManager(QObject *parent, bool useDevice) : QObject(parent)
{
    if (useDevice) {
        setupWorker();
    }
}

DriverManager::~DriverManager()
{
    closeWorker();
}

QString DriverManager::errorMessage() const
{
    return (errorCode() == 0) ? QString() : OsUtil::errorMessage(errorCode());
}

void DriverManager::setErrorCode(quint32 v)
{
    if (m_errorCode != v) {
        m_errorCode = v;
        emit errorCodeChanged();
    }
}

void DriverManager::updateErrorCode(bool success)
{
    setErrorCode(success ? 0 : OsUtil::lastErrorCode());
}

bool DriverManager::isDeviceError() const
{
    return errorCode() != 0 && errorCode() != DriverCommon::userErrorCode();
}

bool DriverManager::isDriverBlocked() const
{
    return errorCode() == DriverCommon::driverBlockedErrorCode();
}

bool DriverManager::isDeviceOpened() const
{
    return device().isOpened();
}

void DriverManager::setUp()
{
    if (driverWorker()) {
        QThreadPool::globalInstance()->start(driverWorker());
    }
}

void DriverManager::setupWorker()
{
    m_driverWorker = new DriverWorker(device()); // autoDelete = true
}

void DriverManager::closeWorker()
{
    if (driverWorker()) {
        driverWorker()->close();
    }
}

bool DriverManager::startDriver()
{
    // The driver's loader crashes the system when HVCI is running
    if (OsUtil::isHvciRunning()) {
        OsUtil::setLastErrorCode(DriverCommon::driverBlockedErrorCode());
        return false;
    }

    return StartupUtil::startDriverService();
}

bool DriverManager::openDriverDevice()
{
    if (device().open(DriverCommon::deviceName()))
        return true;

    return startDriver() && device().open(DriverCommon::deviceName());
}

bool DriverManager::openDevice()
{
    const bool ok = openDriverDevice();

    updateErrorCode(ok);

    emit isDeviceOpenedChanged();

    return ok;
}

bool DriverManager::closeDevice()
{
    const bool ok = device().close();

    updateErrorCode(true);

    emit isDeviceOpenedChanged();

    return ok;
}

bool DriverManager::validate(QByteArray &buf)
{
    return writeData(DriverCommon::ioctlValidate(), buf);
}

bool DriverManager::writeServices(QByteArray &buf)
{
    return writeData(DriverCommon::ioctlSetServices(), buf);
}

bool DriverManager::writeConf(QByteArray &buf, bool onlyFlags)
{
    return writeConfData(
            onlyFlags ? DriverCommon::ioctlSetFlags() : DriverCommon::ioctlSetConf(), buf);
}

bool DriverManager::writeApp(QByteArray &buf, bool remove)
{
    return writeConfData(remove ? DriverCommon::ioctlDelApp() : DriverCommon::ioctlAddApp(), buf);
}

bool DriverManager::writeZones(QByteArray &buf, bool onlyFlags)
{
    const auto code = onlyFlags ? DriverCommon::ioctlSetZoneFlag() : DriverCommon::ioctlSetZones();

    return writeData(code, buf);
}

bool DriverManager::writeHostIps(QByteArray &buf)
{
    return writeData(DriverCommon::ioctlAddHostIps(), buf);
}

bool DriverManager::writeCountries(QByteArray &buf)
{
    return writeData(DriverCommon::ioctlSetCountries(), buf);
}

bool DriverManager::writeRules(QByteArray &buf, bool onlyFlags)
{
    const auto code = onlyFlags ? DriverCommon::ioctlSetRuleFlag() : DriverCommon::ioctlSetRules();

    return writeData(code, buf);
}

bool DriverManager::writeGroups(QByteArray &buf, bool onlyFlags)
{
    const auto code =
            onlyFlags ? DriverCommon::ioctlSetGroupFlags() : DriverCommon::ioctlSetGroups();

    return writeData(code, buf);
}

bool DriverManager::writeSpeedLimits(QByteArray &buf, bool onlyFlags)
{
    const auto code = onlyFlags ? DriverCommon::ioctlSetSpeedLimitFlags()
                                : DriverCommon::ioctlSetSpeedLimits();

    return writeData(code, buf);
}

bool DriverManager::writePeriods(QByteArray &buf)
{
    return writeData(DriverCommon::ioctlSetPeriods(), buf);
}

bool DriverManager::writePending(QByteArray &buf, quint32 code)
{
    return writeData(code, buf);
}

bool DriverManager::readSpeedLimitStatus(QByteArray &buf)
{
    if (!isDeviceOpened())
        return false;

    QByteArray inBuf;
    buf.resize(DriverCommon::speedLimitsStatusSize());

    return ioctlData(DriverCommon::ioctlGetSpeedLimitStatus(), inBuf, buf);
}

bool DriverManager::readProcProxy(QByteArray &buf)
{
    if (!isDeviceOpened())
        return false;

    QByteArray outBuf(buf.size(), Qt::Uninitialized);

    if (!ioctlData(DriverCommon::ioctlGetProcProxy(), buf, outBuf))
        return false;

    buf = outBuf;

    return true;
}

bool DriverManager::writeData(quint32 code, QByteArray &buf)
{
    if (!isDeviceOpened())
        return true;

    QByteArray outBuf;

    const bool ok = ioctlData(code, buf, outBuf);

    updateErrorCode(ok);

    return ok;
}

bool DriverManager::writeConfData(quint32 code, QByteArray &buf)
{
    if (!writeData(code, buf))
        return false;

    emit confWritten();

    return true;
}

bool DriverManager::ioctlData(quint32 code, QByteArray &inBuf, QByteArray &outBuf)
{
    const bool wasCancelled = driverWorker()->cancelAsyncIo();

    qsizetype retSize = 0;

    const bool ok = device().ioctl(code, inBuf, outBuf, &retSize);

    if (wasCancelled) {
        driverWorker()->continueAsyncIo();
    }

    outBuf.resize(retSize);

    return ok;
}

bool DriverManager::checkReinstallDriver()
{
    return executeCommand("check-reinstall.bat");
}

bool DriverManager::reinstallDriver()
{
    return executeCommand("reinstall.bat");
}

bool DriverManager::uninstallDriver()
{
    return executeCommand("uninstall.bat");
}

bool DriverManager::executeCommand(const QString &fileName)
{
    const QString binPath = FileUtil::toNativeSeparators(FileUtil::appBinLocation());

    const QString cmdPath = qEnvironmentVariable("COMSPEC");
    const QString scriptPath = binPath + R"(\driver\scripts\execute-cmd.bat)";

    qCDebug(LC) << "executeCommand:" << cmdPath << scriptPath << fileName;

    return QProcess::execute(cmdPath, { "/C", scriptPath, fileName }) == 0;
}
