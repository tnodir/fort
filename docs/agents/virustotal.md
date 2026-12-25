# VirusTotal

A program's file may be looked up on VirusTotal: its report opened in the browser (no API key), or the engines' verdicts shown in Fort by the user's own API key. Only the SHA-256 of the file goes to VirusTotal: no path, no name, no file. A connection never waits for it, and nothing is blocked or allowed by its result. The driver isn't involved.

## Lookup

- The hash is `AppInfo::contentHash`, calculated on demand (`AppInfoManager::lookupContentHash()`, `publisher.md`): `fileHash` is the Authenticode digest, unknown to VirusTotal. It's of the path's current file, not of the running process's one.
- `VirusTotalManager` (`src/ui/virustotal/`, on the master): `checkFile(appPath)` is always answered by one `checkFinished(appPath, report)`: hash → `VirusTotalCache` → the queue, requested one at a time (`GET /api/v3/files/{sha256}`, the header `x-apikey`). The last asked file is requested first, after the current request; a queued one asked for again is moved there too. The checks of a path being hashed are merged, the paths of the same content share a request. The manager doesn't look at the mode: it checks whatever it's asked for while there is a key; without one the cached reports are still answered.
- `NetDownloader::setFollowRedirects(false)`: a redirect isn't followed, as the request has the key; a TLS error fails the request (the default: no `setIgnoreSslErrors()`). The key isn't logged. `NetDownloader::errorString()` tells why there is no reply.
- `VirusTotalUtil::parseReply()` decides by the status code (0 on a network or TLS error: `StatusNoAnswer`) and the JSON. `VirusTotalReport::errorText` is the server's text or "HTTP <code>", the downloader's one without an answer: show it as a plain text only.
- `VirusTotalCache`: `virustotal.db` in the cache folder (`FortSettings::virusTotalFilePath()`), by the SHA-256: an analyzed file is kept for 7 days, an unknown one or one without a verdict yet for 1 day (`VirusTotalReport::validSecs()`), the errors aren't kept. `checkFile()`'s `refresh` ("Check" in the UI, not the automatic checks) requests a cached file without a verdict again, an analyzed one is still answered by the cache; without a key all are. It's kept, when the check is merged with one without it; the other checks of the file wait for the new report too.
- `VirusTotalLimiter`, the public API's limits: 4 requests per minute, 500 per UTC day. The minute's limit is waited for; a longer pause answers `StatusLimitExceeded` at once to all the queue. The server's 429 doesn't tell which quota is exceeded (nor has it `Retry-After`): each one in a row doubles the pause, from 1 minute to 1 hour. It's in memory only: after a restart the day's limit is found by the 429. A changed key resets it and sends the interrupted request again.
- The statuses: a rejected key (401) and `StatusNoAnswer` answer all the queue (each next request could wait for its timeout, a minute, too); `StatusNone` - no API key; `StatusFileError` - the file can't be read or is changed while hashed; `StatusError` - the others.

## Client

- `VirusTotalManagerRpc`: the Service makes the requests, so all the clients share its cache and limiter. `Rpc_VirusTotalManager_checkFile` needs the validation by the password: the Service's refusal is `StatusRefused` (the call failed without an error message). A failed call answers before `checkFile()` returns: set the waiting state before calling it. A call without the result in time (`RpcManager::isResultTimedOut()`: the Service is busy) isn't failed, its answer is waited for further; asked for again, a waited check is sent again, as its request may be lost. The lost connection fails all the waited checks (`failAllChecks()`).
- `checkFinished` goes to all the clients: filter it by the path. The Service doesn't accept it (nor `lookupContentHashFinished`) from a client: else a client could pass a false result or another file's hash to the others.

## Options

- `IniOptions::virusTotalMode()` (`virusTotal/mode`): Off (default), By the button, Automatically in the Alert. Off hides the check only, the report's button stays. The mode is enforced by the UI (`VirusTotalField`).
- `IniOptions::virusTotalApiKey()` (`virusTotal/apiKey`) is encrypted by DPAPI for the local machine: any local user can decrypt it, a key of another PC reads as empty. The setter returns false when it can't be encrypted: the Options page tells it and the former key stays. The page saves the key only when it's edited, trimmed.
- No key is built into Fort: the public API isn't for commercial products, which the page tells too.

## Field

`VirusTotalField` (`form/prog/pages/general/`), a row under the signature on the General page, in the Edit Program dialog and the Alert Program window only (not in `AppInfoRow`): the report's button, "Check" and the result.

- The result is reset by another path and, when it's about the key (none or rejected), by `iniChanged`. By the file's new content (`AppInfo::fileKey`) a shown result is checked again, by the button's mode too, and a waited one stays: the check itself reads the changed file's info (`AppHashJob`), which gets to the field after a delay (`AppInfoCache::cacheChanged`), before or after the answer. The repeated check is answered by the cache. The text's number is malicious + suspicious, they are apart in the tooltip. "0 of 72" isn't called safe; an unknown file, an error and the exceeded limit have texts of their own.
- The report's button waits for its lookup's answer only while the lookup is started: a refused one (the password) or a timed out one shows an error box, else another client's lookup of the file would open the browser later. The Service's lost connection (`AppInfoManager::contentHashLookupsLost`) ends the wait by an error box, nothing is shown when no answer is waited for.
- Fort's own request isn't exempt from the filter: the tooltip of `StatusNoAnswer` tells that FortFirewall.exe must be allowed.
- The automatic check: by `ProgramEditController::setAutoCheckVirusTotal()` (the Alert Program window) in its mode only, of the shown program, not of all the pending ones (the quota). A failed one isn't repeated: "Check" does it.
- The Alert Program window is 550 px wide: the result has 140-165 px there, depending on the language's button texts, and a longer one is cut without an ellipsis. Check a new or changed text in all the languages.

The tests: `UtilTest/tst_virustotal*.h` (the manager's by a local HTTP server, `src/tests/Common/httpserver.h`), `StatTest/tst_virustotalfield.h`.
