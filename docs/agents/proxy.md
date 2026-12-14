# Per-program proxy

A Program's outbound TCP and UDP go through its SOCKS5 or HTTP CONNECT proxy (#808; the Default proxy from the tray, #814). Windows 8+ only: the `win7` builds compile the redirect out of the driver (a static import of `FwpsRedirectHandleCreate0` would fail its load), register no `ProxyManager`, write `proxy_enabled = false` and keep the proxy controls visible but inert (the model, the DB and the RPC stay).

## Scheme

1. The redirect callout (`ALE_CONNECT_REDIRECT_V4/V6`) redirects a proxied Program's connection to the master's loopback relay (a port per protocol and IP version) with `FORT_PROXY_REDIRECT_CONTEXT` (original remote, proxy id, process id).
2. ALE auth decides it by its original remote as any connection (logged with `FORT_LOG_CONN_PROXIED`): a blocked one never reaches the relay.
3. The relay (`src/proxy/`, run by `ProxyManager`) reads the context, connects to the proxy with the redirect records, does the handshake and pumps bytes (TCP) or datagrams (SOCKS5 `UDP ASSOCIATE`).

**Strict (fail-closed) mode**, always: the redirect classify only redirects or does nothing; ALE auth blocks a proxied App's connection not redirected by us (`fort_conf_conn_proxy_blocked()`, `PROXY_BLOCKED`): another redirector's (`REDIRECTED_BY_OTHER`: a VPN, Proxifier), a failed redirect, no relay (port 0), UDP the proxy doesn't take, QUIC, non-TCP/UDP (ICMP: only to the networks the proxy skips, e.g. the LAN), one authorized before the redirect filter. Relay down: the connection is refused; proxy down: the relay resets it.

**Not proxied** (`fort_conf_conn_proxy_skipped_net()`, `fort_conf_conn_proxy_redirectable()`): inbound, loopback, the Service's own, LAN addresses unless "Proxy local addresses" (`locals_mask`; then a LAN connection the flags allow is checked by the App's proxy too: `fort_conf_conn_lan_proxied()`), UDP of an HTTP proxy or with "Proxy UDP" off (`udp_mask`), UDP 443 (QUIC drops replies from the relay's address; blocked, browsers fall back to TCP; the System's QUIC to the DNS forwarder's HTTP/3 servers is kept: `fort_conf_conn_dns_http3_allowed()`).

No Remote DNS: the relay sends the IP only; against a DNS leak, the DNS forwarder with DoH.

The contract (`driver/common/`): `FORT_APP_DATA.proxy_id`, `proxy_enabled`, `FORT_CONF_PROXIES`, `FORT_PROXY_REDIRECT_CONTEXT`; the reasons `PROXY` (the relay's connection to the proxy), `PROXY_BLOCKED`, `PROXY_RELAY_UNKNOWN` (the Service's proxy connection without its program); `FORT_CONF_META_CONN`'s `proxied` (program → relay), `proxy_relay` (relay → proxy, of `process_id`'s program), `relay_unknown`, `relay_reauth`, `proxy_id` (the origin's). `common/fortconf_proxy.c`: the checks of the redirect and ALE auth, shared with the Filter Simulator.

## Driver: the redirect (`fortcout_redir.c`)

The callouts are registered always, their filters only while `proxy_enabled` (`FORT_DEVICE_REDIRECT_FILTERS`), so other connections cost nothing. If the redirect handle or the callouts fail (`fort_callout_redir_install()`), the filters permit (`PERMIT_IF_CALLOUT_UNREGISTERED`) and ALE auth blocks the proxied connections with `PROXY_BLOCKED`; the cause is only in the System event log (`FORT_CALLOUT_REGISTER_ERROR`), not in the UI.

`fort_callout_redir_check()`: an already redirected connection is left alone, but the relay's own (`BY_SELF`) adds its endpoint to the table; else, while `proxy_apps` (by `ConfBuffer` and `ADDAPP` of an App with a Proxy; kept after an App's deletion till the next conf), it redirects to the relay's port (`fort_conf_conn_proxy_relayed()` by any proxy's masks before the App's lookup, then `fort_conf_conn_proxy_relay_port()`, 0: not redirected) with `localRedirectTargetPID` = the master.

**UDP**: ALE auth doesn't see a redirected UDP connection's redirect state (only its reauthorization does), and an unconnected socket's 2nd destination gets no AUTH_CONNECT (it shares the 1st one's ALE flow). So the redirect classify decides UDP by the rules itself (`fort_callout_redir_auth()`; no pend, no log): a blocked one isn't redirected (ALE auth blocks it by the same decision and reason); a 1st destination to ask or ignore is left to ALE auth; an allowed other destination (the socket's entry bound by another original remote: `fort_redirect_endpoint_dest()`) gets its CONN row here (`fort_callout_redir_log_conn()`).

**The endpoints' table** (`FORT_REDIRECT_ENDPOINT`): ALE auth can't tell the relay's connection (not redirected, no records yet) nor the program's redirected UDP. The redirect classify adds an entry keyed by `transportEndpointHandle` (equal at both layers and reauthorizations) and the remote ALE auth will see (relay's: the proxy; program's UDP: the relay's loopback), with the origin (`FORT_FLOW_ORIGIN`, its original remote as the flow's `FORT_FLOW_REMOTE`).

- The program's UDP entry is added after a successful redirect of the socket's 1st destination (not over an entry bound already); ALE auth's flow association binds it to the socket (`fort_redirect_endpoint_bind()`: out of the expiring ones; recreated without a remote when expired by a long Ask). The socket's closure removes it (`fort_callout_redir_closure_classify()` at `ALE_ENDPOINT_CLOSURE`: its filters are registered with the provider, also while the proxy is off, else a reused endpoint handle would take a stale origin). So the socket's other destinations are told by it, and its datagrams after its flow's deletion keep their origin (the reauthorization blocking the flow of the App's previous proxy deletes it).
- The closure removes any entry of the socket; the relay's entries and the unbound ones else expire after `FORT_REDIRECT_ENDPOINT_SECONDS` by a FIFO. Up to `FORT_REDIRECT_ENDPOINTS_MAX` per kind (programs', relay's: a burst of one doesn't block the other); the bound ones count, but a binding isn't capped (live sockets). Over the cap nothing is added (no eviction): the relay's TCP is blocked as `RELAY_UNKNOWN`; the program's UDP isn't redirected (`FORT_REDIRECT_DEST_NONE`), so it's `PROXY_BLOCKED`; the relay's UDP goes as the Service's own.

## Driver: ALE auth (`fortcout_proxy.c`, `fortcout_ale.c`)

`fort_callout_proxy_origin()` finds the origin: a reauthorization's from the flow (not by the flags: the flow outlives the proxy's disabling); the Service's outbound (UDP, or TCP with `FWP_CONDITION_FLAG_IS_PROXY_CONNECTION`) from the table's relay entry (no lookup while none: `fort_redirect_has_endpoints()`), else (TCP) `relay_unknown`; a loopback connection to the relay's port (only then the redirect state is queried) from our context (`BY_SELF`) or (UDP) the table. Then the remote becomes the original one and the relay's connection the client's (`fort_callout_proxy_set_relay()`; the client exited: `relay_unknown`). The relay's TCP gets two ALE auth passes (WFP's, by its records): both decided in full (order undocumented); the CONN and traffic counted once.

`fort_conf_conn_app_allowed()` decides as for any connection, then:

- an allowed unproxied one is blocked; a blocked one keeps its reason; an asked unproxied one (`fort_conf_conn_ask_proxy_checked()`: not redirected by us, e.g. QUIC, UDP the proxy doesn't take, no relay port, another redirector's, a UDP socket's other destination; or of another proxy) is blocked at once, not asked: the answer can't allow it; one whose App got a proxy while pending is blocked so after the allow (`fort_conf_conn_ask_allowed()`);
- the relay's one without its program is blocked first, `RELAY_UNKNOWN`, not by the Service's rules;
- the relay's allowed or asked one is permitted hard with `PROXY` (`fort_conf_conn_relay_decided()`): a VPN's soft block can't cut it.

The relay's accepted loopback connection is allowed before the conf (`fort_conf_conn_is_relay_accept()`), as the forwarder's `127.0.0.1:53`.

**Reauthorizations**: flows keep their origin (`FORT_FLOW_PROXIED`, `FORT_FLOW_PROXY_RELAY`, `origin.proxy_id`): one whose proxy isn't the App's current (`fort_conf_conn_proxy_kept()`: A→B, removed, proxies disabled) is blocked as `PROXY_BLOCKED`, cutting the program's loopback flow; the Filter Simulator takes a logged proxied connection as of the current proxy. The relay's flow isn't blocked by a reauthorization, Block All too (`fort_conf_conn_relay_kept()`: permit hard, no new CONN): its FIN or RST (keepalive 30 s) must reach the proxy.

**Ask to Connect**: pended as any (reason `PROGRAM`); the pending packet keeps the origin (`fort_pending_packet_conn_set()`), so the completion's reauthorization finds the original remote (`test_pending_proxied`).

**Traffic**: the program's loopback flow is logged by its original remote, not counted nor limited; the relay's flow to the proxy has the client as sender (`fort_callout_ale_set_sender()`): in the Activity under the Program with reason `PROXY`, counted and limited by its Speed Limits.

## The relay (`src/proxy/`, `FortFirewallProxyLib`)

Qt Core/Network only, linked by the UI lib; a new file goes to `FortFirewallProxy.pro`. Not `QTcpSocket` (a read's EOF closes it whole, no half-close): own SOCKS5 (`Socks5Handshake`) and HTTP CONNECT (`HttpConnectHandshake`, Basic auth) state machines over native sockets on one IOCP thread (`ProxyRelayLoop`: a connection's completions all on it, no per-connection locks; the proxies' list under `ProxyRelay`'s mutex).

- Listeners use `SO_EXCLUSIVEADDRUSE`. `setProxies()`: a removed proxy's or changed server's (type, host, port, credentials; not refreshed IPs) tunnels and UDP associations are closed: the program's connection is reset, its flow kept by the driver, the next one goes to the new server. The virtual `queryRedirect()`/`datagramRedirect()` are overridden by the tests.
- `ProxyRelayConn`: the proxy's socket gets the records (`SIO_SET_WFP_CONNECTION_REDIRECT_RECORDS`) before `ConnectEx`, so the driver and other redirectors tell it from the Service's other connections. `ProxyRelayPipe` per direction: a zero-length overlapped receive, then non-blocking `recv()` into the loop's buffer and `send()`; the unsent rest by an overlapped send before receiving again (back pressure). The client's data waits for the handshake.
- Closing: an error or RST of either side resets both; an EOF → `shutdown(SD_SEND)` of the other side after its data; a cut client flow resets the proxy's side (a FIN would pass a truncated stream as complete). Keepalive on both.
- UDP: a `ProxyRelayUdpAssoc` per client address and proxy: the control TCP (the Service's own: no records, so a remote proxy in Block mode needs the Service allowed) + a UDP socket connected to the BND address (`0.0.0.0` → the proxy's), waiting by a zero-length `MSG_PEEK` receive like the listener (no buffer per socket); no fragmentation (FRAG != 0 dropped); closed after 120 s idle or with the control connection; up to 512 per listener, over it the least recently active one of any program is closed (a resolver's random ports would each hold a proxy connection).

## Service and UI

- `ProxyManager` (`ui/proxy/`, on any master, also the UI without a service; `ProxyManagerRpc` for the clients' status): listens on the loopback ports, gives them to the conf (`relayPorts()`, 0 unless running), resolves the proxies' hosts by `QHostInfo` (retries, refresh every 10 min). `FortManager::updateDriverConf()` starts the relay before the conf write when `FirewallConf::proxyEnabled` (ini) and stops it after (then a full conf write: the ports aren't in the flags).
- Status: the Proxies window shows `ProxyRelayStatus::state()` ("Relay is running with errors. Not listening: UDP IPv6", `offListenersText()`; the error as tooltip); `proxy report` prints it (exit code 70 + the state); a new error (`hasNewError()`, not repeated by restarts; `relayErrorOccurred()`, on the clients too) shows a tray message opening the Proxies window. An unresolved host (`unresolvedMask`): the Address column's error icon.
- The relay's failure (its completion port's error: `ProxyRelay::isFailed()`): `relayPortsChanged()` makes `FortManager` write the conf with zero ports (proxied connections blocked; no other socket gets the freed ports); `startRelay()` waits for the restart timer (1 s, doubled up to 30 s; back to 1 s after 30 s of running), then writes the conf again. `FortManager` asks for the flags only: `ConfAppManager::updateDriverConf()` writes the whole conf when the relay's ports or the Default proxy differ from the driver's. A start's error (none of the 4 listeners) is handled so, but without the signal (the conf has zero ports already) and without resetting the delay. Failed listeners of a running relay are retried by the same timer and added by its completion port (`postListener()`); the conf is rewritten only when the ports changed.
- The model: `conf/proxy.h` (password as plain text), the conf DB's `proxy` table and `app.proxy_id`; `ConfProxyManager` + `ConfProxyManagerRpc` as the Speed Limits' (a deleted proxy's id may be reused, its Programs go direct). `ConfBuffer` writes `proxy_id`, the masks and the relay ports.
- **The Default proxy**: `App::ProxyIdDefault`, resolved into the driver's App data by `ConfBuffer` (`App::activeProxyId()`), so a switch rewrites all Apps; `FirewallConf::defaultProxyId` (ini); deleting it resets to Off (`resetDefaultProxy()`: its flags' save writes the whole conf, so `proxyRemoved()`'s `defaultReset` skips `FortManager`'s write); the tray's "Proxy" submenu shows while proxies exist.
- `form/proxy/` (`ProxiesWindow`, `ProxyEditDialog`), the Program's combo (`ProgNetworkPage`); the Connections and the Filter Simulator explain proxy blocks (`ConnListModel::proxyBlockedText()`); the command `proxy` (`add`, `del`, `report`), the `prog` command's `proxy` field.

## Tests

`ProxyTest` (handshakes, the relay with fake proxies `fakeproxy.cpp`, `tst_proxybench.h`), `UtilTest`'s `tst_connfilterproxy.h` and `tst_confutil.h`, `ConfTest`'s `tst_confproxymanager.h`, the driver's `tst_pending.c`/`tst_conf.c`. The redirect and the endpoints' table are kernel-only: test on the VM with a real SOCKS5 server with UDP (gost, 3proxy).

## Known limitations (accepted)

- A proxied Program's rules' local address/port conditions see the loopback flow's (the relay's socket's for its connection).
- UDP: at the redirect `profile_id` is 0 and the System's sender isn't applied; an askable or Ignore other destination is blocked (no Ask); while the stat is closed (`FORT_STATUS_FLOW_SKIP`) no flow binds the entry, so past its TTL another destination is taken as the 1st; destinations sent before the socket's ALE auth are all taken as the 1st, decided by the last one's origin; its row has no flow (traffic counts to the 1st).
- The relay's flow outlives a blocking reauthorization till its close (up to 64 KiB of buffered client data may reach the proxy).
- Costs: a proxied App is looked up twice, at the redirect and at ALE auth (`app_data_filled` caches within a classify); the 1st proxied UDP destination is decided twice; the closure filters stay till the driver's unload after the first proxy use (each closure exits early while no endpoints); the program's loopback flow keeps its context (origin for reauthorizations and the Connections), so its packets still reach the flow callouts.
- A Program Proxifier handles as Direct can't use Fort's proxy (Proxifier undoes the redirect: `PROXY_BLOCKED`); a Program blocked in Fort but proxied by another local proxy gets through as its loopback connection (by design).
