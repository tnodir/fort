#include "cryptutil.h"

#define WIN32_LEAN_AND_MEAN
#include <qt_windows.h>

#include <dpapi.h>

namespace {

inline constexpr DWORD CryptFlags = CRYPTPROTECT_LOCAL_MACHINE | CRYPTPROTECT_UI_FORBIDDEN;

DATA_BLOB dataBlob(const QByteArray &data)
{
    return { DWORD(data.size()), reinterpret_cast<BYTE *>(const_cast<char *>(data.constData())) };
}

bool takeDataBlob(BOOL ok, DATA_BLOB &blob, QByteArray &out)
{
    if (!ok) {
        out.clear();
        return false;
    }

    out = QByteArray(reinterpret_cast<const char *>(blob.pbData), int(blob.cbData));

    LocalFree(blob.pbData);

    return true;
}

}

bool CryptUtil::protectData(const QByteArray &data, QByteArray &out)
{
    DATA_BLOB in = dataBlob(data);
    DATA_BLOB blob {};

    const BOOL ok = CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CryptFlags, &blob);

    return takeDataBlob(ok, blob, out);
}

bool CryptUtil::unprotectData(const QByteArray &data, QByteArray &out)
{
    DATA_BLOB in = dataBlob(data);
    DATA_BLOB blob {};

    const BOOL ok =
            CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CryptFlags, &blob);

    return takeDataBlob(ok, blob, out);
}
