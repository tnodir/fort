# Per-program proxy

A Program's outbound TCP and UDP connections go through its SOCKS5 or HTTP CONNECT proxy (#808; the Default proxy switched from the tray, #814). Windows 8+ only: the `win7` builds compile the redirect out of the driver (a static import of `FwpsRedirectHandleCreate0` would fail its load on Windows 7), register no `ProxyManager`, write `proxy_enabled = false` and keep the proxy controls visible but inert (the model, the DB and the RPC stay).

## Scheme

1. The redirect callout (`FWPM_LAYER_ALE_CONNECT_REDIRECT_V4/V6`) redirects a proxied Program's connection to the master's relay on the loopback (a port per protocol and IP version) with `FORT_PROXY_REDIRECT_CONTEXT` (the original remote, the proxy id, the process id).
2. ALE auth decides it by its original remote by the same code as any connection (logged with `FORT_LOG_CONN_PROXIED`): a blocked one never reaches the relay.
3. The relay (`src/proxy/`, run by `ProxyManager`) reads the context, connects to the proxy with the connection's redirect records, passes the handshake and pumps the bytes (TCP) or datagrams (UDP by a SOCKS5 `UDP ASSOCIATE`).

**Strict (fail-closed) mode**, always: the redirect classify only redirects or does nothing, never blocks; ALE auth blocks a proxied App's connection not redirected by us (`fort_conf_conn_proxy_blocked()`: `FORT_CONN_REASON_PROXY_BLOCKED`): another redirector's (`REDIRECTED_BY_OTHER`: a VPN, Proxifier), a failed redirect, no relay (its port 0), UDP the proxy doesn't take, QUIC, a protocol other than TCP/UDP (ICMP: allowed only to the networks the proxy skips, e.g. the LAN), a connection authorized before the redirect filter. Relay down: the redirected connection is refused; proxy down: the relay resets it.

**Not proxied** (`fort_conf_conn_proxy_skipped()`, `fort_conf_conn_proxy_redirectable()`): inbound, loopback, the Service's own connections, the LAN addresses unless "Proxy local addresses" (`locals_mask`; then a LAN connection the flags would allow is checked by the App's proxy too: `fort_conf_conn_lan_proxied()`), UDP of an HTTP proxy or with "Proxy UDP" off (`udp_mask`), UDP 443 (QUIC drops the replies from the relay's address; blocked, the browsers fall back to TCP; the System's QUIC to the DNS forwarder's HTTP/3 servers is kept: `fort_conf_conn_dns_http3_allowed()`).

No Remote DNS: the relay sends the IP only; against a DNS leak, the DNS forwarder with DoH servers.

The contract (`driver/common/`): `FORT_APP_DATA.proxy_id`, `FORT_CONF_FLAGS.proxy_enabled`, `FORT_CONF_PROXIES`, `FORT_PROXY_REDIRECT_CONTEXT`, the reasons `PROXY` (the relay's connection to the proxy), `PROXY_BLOCKED`, `PROXY_RELAY_UNKNOWN` (the Service's proxy connection without its program); the `FORT_CONF_META_CONN` marks `proxied` (the program's connection to the relay), `proxy_relay` (the relay's to the proxy, of the program of `process_id`), `relay_unknown`, `relay_reauth`, `proxy_id` (the origin's).

`common/fortconf_proxy.c`: the connection's proxy checks of the redirect and ALE auth, shared with the Filter Simulator.

## Driver: the redirect (`fortcout_redir.c`)

The callouts are registered always, their filters only while `proxy_enabled` (`FORT_DEVICE_REDIRECT_FILTERS` in `fortcnf.c`), so the other connections cost nothing. If the redirect handle's creation or the callouts' registration fails (`fort_callout_redir_install()`), the driver works without the redirect: the filters permit by `FWPM_FILTER_FLAG_PERMIT_IF_CALLOUT_UNREGISTERED`, ALE auth blocks the proxied connections with `PROXY_BLOCKED`; the cause is only in the System event log (`FORT_CALLOUT_REGISTER_ERROR`), not in the UI.

`fort_callout_redir_check()`: an already redirected connection is left alone, but the relay's own one (`BY_SELF`) adds its endpoint to the table; else, while the conf's `proxy_apps` (set by `ConfBuffer` and an `ADDAPP` of an App with a Proxy; an App's deletion keeps it till the next conf), it redirects to the relay's port (`fort_conf_conn_proxy_relay_port()`, 0: not redirected) with `localRedirectTargetPID` = the master.

**UDP**: ALE auth doesn't see a redirected UDP connection's redirect state (only its reauthorization does), and an unconnected socket's 2nd destination gets no AUTH_CONNECT at all (it shares the 1st one's ALE flow). So the redirect classify decides UDP by the rules itself (`fort_callout_redir_auth()`; no pend, no log): a blocked one isn't redirected (ALE auth blocks it by the same decision, with the rule's reason); a 1st destination to ask or ignore is left to ALE auth; an allowed other destination (`fort_redirect_endpoint_other()`) gets its CONN row here (`fort_callout_redir_log_conn()`).

**The endpoints' table** (`FORT_REDIRECT_ENDPOINT`): ALE auth can't tell the relay's connection (not redirected, no records yet at ALE auth), nor the program's redirected UDP. The redirect classify adds an entry keyed by `transportEndpointHandle` (equal at both layers and the reauthorizations) and the remote ALE auth will see (the relay's: the proxy; the program's UDP: the relay's loopback address), with the origin (`FORT_FLOW_ORIGIN`). Up to `FORT_REDIRECT_ENDPOINTS_MAX` of each kind, programs' and relay's (a burst of one kind doesn't block the other), each expiring after `FORT_REDIRECT_ENDPOINT_SECONDS` by a FIFO. Over the cap nothing is added (no eviction of live ones): the relay's TCP connection is blocked as `RELAY_UNKNOWN`; the program's UDP one isn't redirected, so ALE auth blocks it as `PROXY_BLOCKED`; the relay's UDP one goes as the Service's own.

## Driver: ALE auth (`fortcout_proxy.c`, `fortcout_ale.c`)

`fort_callout_proxy_origin()` finds the origin: a reauthorization's from the flow (not by the flags: the flow outlives the proxy's disabling); the Service's outbound (UDP, or TCP with `FWP_CONDITION_FLAG_IS_PROXY_CONNECTION`) from the table's relay entry (no lookup while none: `fort_redirect_has_endpoints()`), else (TCP) `relay_unknown`; a loopback connection to the relay's port (only then the redirect state is queried) from our context (`BY_SELF`) or (UDP) the table. Then the remote becomes the original one and the relay's connection the client's (`fort_callout_proxy_set_relay()`: the client exited: `relay_unknown`). The relay's TCP connection gets two ALE auth passes (WFP's, by its records): both are decided in full (their order is undocumented); the CONN and the traffic are counted once.

`fort_conf_conn_app_allowed()` decides as for any connection, then:

- an allowed unproxied one is blocked; a blocked one keeps its reason; an asked unproxied one is blocked at once, not asked (`fort_conf_conn_ask_proxy_checked()`: not redirected by us, e.g. QUIC, UDP the proxy doesn't take, no relay's port, another redirector's, a UDP socket's other destination; or of another proxy): the answer can't allow it; one whose App got a proxy while pending is blocked so after the user's or "Allow Process"'s allow (`fort_conf_conn_ask_allowed()` on the Ask path);
- the relay's one without its program is blocked first, `RELAY_UNKNOWN`, not by the Service's rules;
- the relay's allowed or asked one is permitted hard with `PROXY` (`fort_conf_conn_relay_decided()`): a VPN's soft block can't cut it.

The relay's accepted loopback connection is allowed before the conf (`fort_conf_conn_is_relay_accept()`), as the forwarder's `127.0.0.1:53`.

**Reauthorizations**: the flows keep their origin (`FORT_FLOW_PROXIED`, `FORT_FLOW_PROXY_RELAY`, `origin_proxy_id`): a flow whose proxy isn't the App's current one (`fort_conf_conn_proxy_kept()`: A→B, a removed proxy, the proxies disabled) is blocked as `PROXY_BLOCKED`, which cuts the program's loopback flow; the Filter Simulator takes a logged proxied connection as of the App's current proxy. The relay's flow isn't blocked by a reauthorization, Block All too (`fort_conf_conn_relay_kept()`: permit hard, no new CONN): its FIN or RST (the keepalive, 30 s) must reach the proxy.

**Ask to Connect**: a proxied connection is pended as any (reason `PROGRAM`); its pending packet keeps the origin (`fort_pending_packet_conn_set()`) for the decided flow, so the completion's reauthorization finds the original remote (`test_pending_proxied`).

**Traffic**: the program's loopback flow is logged by its original remote, not counted nor limited; the relay's flow to the proxy has the client's process as its sender (`fort_callout_ale_set_sender()`): shown in the Activity under the Program with reason `PROXY`, counted to it and limited by its Speed Limits.

## The relay (`src/proxy/`, `FortFirewallProxyLib`)

Qt Core/Network only, linked by the UI lib; a new file goes to `FortFirewallProxy.pro`. Not `QTcpSocket` (a read's EOF closes the socket whole, no half-close): own SOCKS5 (`Socks5Handshake`) and HTTP CONNECT (`HttpConnectHandshake`, Basic auth) state machines over native sockets on one IOCP thread (`ProxyRelayLoop`; a connection's completions all on it, no locks per connection; the proxies' list under a mutex in `ProxyRelay`).

- The listeners use `SO_EXCLUSIVEADDRUSE`: no other socket takes the port. `setProxies()`: a removed proxy's or a changed server's (type, host, port, credentials; not the refreshed IPs) tunnels and UDP associations are closed by the loop: the program's connection is reset, its flow kept by the driver, the next one goes to the new server. The virtual `queryRedirect()`/`datagramRedirect()` are overridden by the tests.
- `ProxyRelayConn`: the proxy's socket gets the records (`SIO_SET_WFP_CONNECTION_REDIRECT_RECORDS`) before `ConnectEx`, so the driver and the other redirectors tell it from the Service's other connections. `ProxyRelayPipe` per direction: a zero-length overlapped receive, then non-blocking `recv()` into the loop's buffer and `send()`; the unsent rest by an overlapped send before receiving again (the back pressure). The client's data waits till the handshake ends.
- Closing: an error or RST of either side resets both; an EOF → `shutdown(SD_SEND)` of the other side after its data; a cut of the client's flow resets the proxy's side (a FIN would pass a truncated stream off as complete). Keepalive on both sockets.
- UDP: a `ProxyRelayUdpAssoc` per client address and proxy: the control TCP connection (the Service's own: no records, so a remote proxy in the Block mode needs the Service allowed) + a UDP socket connected to the BND address (`0.0.0.0` → the proxy's), waiting by a zero-length `MSG_PEEK` receive like the UDP listener (then a non-blocking receive into the loop's buffer: no buffer per socket); no fragmentation (FRAG != 0 dropped); closed after 120 s idle or with the control connection; up to 512 per listener, over it the least recently active one of any program is closed (a resolver's random source ports would hold a proxy connection each).

## Service and UI

- `ProxyManager` (`ui/proxy/`, on any master, also the master UI without a service; `ProxyManagerRpc` for the clients' status): listens on the loopback ports, gives them to the conf (`relayPorts()`, 0 unless running), resolves the proxies' hosts by `QHostInfo` (retries, refreshes every 10 min). `FortManager::updateDriverConf()` starts the relay before the conf write when "Proxy Enabled" (`FirewallConf::proxyEnabled`, ini) and stops it after (a full conf write then: the ports aren't in the flags). The Proxies window shows "Relay is running with errors" by `ProxyRelayStatus`, a proxy's host not resolved (failed lookups, no addresses: `unresolvedMask`) by the Address column's error icon.
- The relay's failure (its completion port's error: `ProxyRelay::isFailed()`, `onRelayFailed()`): `relayFailed()` makes `FortManager` write the conf with zero ports (the proxied connections are blocked; no other socket gets them on the freed ports); `startRelay()` waits for the restart's timer (1 s, doubled up to 30 s; back to 1 s after 30 s of running), then `relayRestartRequested()` writes the conf again. A start's error (none of the 4 listeners listens too; a part of them listening isn't retried till the relay's restart) is handled so, but without `relayFailed()` (the conf being written gets zero ports already) and without resetting the doubled delay.
- The model: `conf/proxy.h` (the password stored as plain text), the conf DB's `proxy` table and `app.proxy_id`; `ConfProxyManager` + `ConfProxyManagerRpc` as the Speed Limits' (a deleted proxy's id may be reused, its Programs go direct). `ConfBuffer` writes `proxy_id`, the masks and the relay ports.
- **The Default proxy** (#814): `App::ProxyIdDefault` as the App's `proxyId`, resolved into the driver's App data by `ConfBuffer` (`App::activeProxyId()`), so a switch rewrites all the Apps; `FirewallConf::defaultProxyId` (ini); deleting the default proxy resets it to Off (`resetDefaultProxy()`: its flags' save writes the whole conf, so `proxyRemoved()`'s `defaultReset` skips `FortManager`'s write); the tray's "Proxy" submenu is shown while proxies exist.
- `form/proxy/` (`ProxiesWindow`, `ProxyEditDialog`), the Program's combo (`ProgNetworkPage`); the Connections and the Filter Simulator explain the proxy blocks (`ConnListModel::proxyBlockedText()`); the control command `proxy`, the `prog` command's `proxy` field.

## Tests

`ProxyTest` (the handshakes, the relay with fake proxies `fakeproxy.cpp`, `tst_proxybench.h`), `UtilTest`'s `tst_connfilterproxy.h` and `tst_confutil.h`, `ConfTest`'s `tst_confproxymanager.h`, the driver's `tst_pending.c`/`tst_conf.c`. The redirect and the endpoints' table are kernel-only: test them on the VM with a real SOCKS5 server supporting UDP (gost, 3proxy).

## Known limitations (accepted)

- The local address/port conditions of a proxied Program's rules see the loopback flow's address and port (the relay's socket's for its connection).
- UDP: at the redirect `profile_id` is 0 and the System's sender isn't applied; an askable or Ignore other destination is blocked (no Ask); past the entry's TTL the other destination is treated as the 1st; its row has no flow (its traffic counts to the 1st one's); a reused endpoint handle within the TTL of the Service's UDP socket would take the relay's stale origin.
- The relay's flow outlives a blocking reauthorization till its close (up to 64 KiB of the client's data already in the relay's buffer may reach the proxy).
- Costs: a proxied App is looked up twice, at the redirect and at ALE auth (`app_data_filled` caches it within one classify); the 1st proxied UDP destination is decided twice too; the closure filters stay till the driver's unload after the proxy's first use (each socket's closure exits early while no endpoints); the program's loopback flow to the relay keeps its flow context (its origin for the reauthorizations and the Connections), so its packets still reach the flow callouts.
- A Program Proxifier handles as Direct can't use Fort's proxy (Proxifier undoes the redirect: `PROXY_BLOCKED`); a Program blocked in Fort but proxied by another local proxy gets through as its loopback connection (by design).
