# Programs bound to a network interface

A Program's Interface (the Bind): its Internet connections of both directions go by one network interface only (e.g. a VPN's), else they're blocked (`FORT_CONN_REASON_BIND_BLOCKED`). It works on Windows 7 too.

## Data

- `Bind` (`conf/bind.h`, the `bind` table): the id (1–32, `FORT_CONF_BIND_MAX`), the name, the adapter's GUID, Bind UDP. `App::bindId` (`app.bind_id`) → `FORT_APP_DATA.bind_id`.
- `FORT_CONF_BINDS` (in `FORT_CONF`): the interfaces' current IPv4 and IPv6 addresses by the Bind's id and the Bind UDP's mask. A zero address: the interface has none, so its Apps are blocked. `bind_apps`: an App has a Bind (as `proxy_apps`).
- `ConfBindManager::driverBinds()` fills them from the DB and the system's adapters (`NetAdapter::systemAdapters()`). `NetAddressWatcher` (`NotifyUnicastIpAddressChange()`) re-reads them; a changed address emits `driverBindsChanged()`, and `FortManager` writes the whole conf: the driver then reauthorizes the connections, the ones of the old address are blocked. The client does the same for its own display and the Filter Simulator, without writing.
- Only the ready addresses (`IpDadStatePreferred`) but the link-local ones are taken; the current one is kept while the interface has it, else the first: a global IPv6 before a unique local one, a temporary one last.

## Driver

The source address selects the interface (the strong host model), so only the local address is changed (`fortcout_bind.c`), by the filters added while `FORT_DEVICE_BIND_APPS` is set (by the conf or `ADDAPP`):

- TCP at `ALE_CONNECT_REDIRECT`: the remote is known, so the loopback and LAN connections and the listeners are kept; an explicitly bound socket is rebound too. A dual-stack socket's IPv4 connection comes to the IPv6 layer with the mapped addresses (`::ffff:a.b.c.d`): it's checked as an IPv4 one and bound to the mapped address. Windows 7 leaves the request's `sin6_family` 0 and ignores the changed address then: it's set always. There a dual-stack socket bound explicitly to a mapped address has its local IPv4 in the first 4 bytes of the layer's field, and any applied request, even an unchanged one, fails its connect (`WSAEADDRNOTAVAIL`): it connects only when bound to the interface's address already.
- UDP at `ALE_BIND_REDIRECT`, with Bind UDP: a local address changed at the connect redirect is accepted without an effect. The remote isn't known there, so the socket's LAN traffic goes by the interface too, and a send to 127.0.0.1 from it fails (`WSAEADDRNOTAVAIL`). A socket bound to the loopback explicitly is kept.
- An IPv6 UDP socket of `::` is bound to the interface's IPv6 address, or to its mapped IPv4 one when it has no IPv6 (`fort_callout_bind_conn_ip()`). A dual-stack socket can't be told from an `IPV6_V6ONLY` one there (the same fields, metadata and request), hence the known limitations: with the interface's IPv6 a dual-stack socket's send to IPv4 fails (`WSAEADDRNOTAVAIL`); without it the send to IPv6, LAN and `::1` included, fails so, and an IPv6-only socket's bind too (an implicit one: `WSAEINVAL`). A socket bound to an IPv6 address explicitly isn't bound by IPv4.
- Both layers and the writable layer data exist since Windows 7; the redirect handle (Windows 8) is the proxy's only.

ALE auth checks the result (`fort_conf_conn_bind_blocked()`, after the App's rules and the proxy's check): a connection, not of the loopback or LAN, whose local address isn't its Bind's one is blocked, unasked. So a failed rebinding, a socket opened before the Bind was set and another protocol (ICMP) are blocked, not leaked.

An inbound connection's local address is never changed (`fort_conf_conn_bind_ip()` returns FALSE), only checked: the listeners aren't bound, but accept from the Internet by the Bind's address only.

- An interface with several addresses accepts the inbound connections to the chosen one only (the one written to the driver), the ones to its other addresses are blocked.
- A broadcast's or multicast's local address isn't the interface's: it passes from the LAN list's addresses only (e.g. an IPv6 multicast from a neighbour's global address is blocked).
- The Filter Simulator checks the entered Local IP of an inbound connection; an outbound one's is set by the Bind.

The App's active proxy goes first: with it the Bind isn't used. With the Filter Disabled the sockets are bound still, but nothing is blocked.

The names are resolved by the DNS Client service, not by the Program: its queries aren't bound.

A connection to an address of the LAN list isn't bound nor blocked: an address of the interface's own network must be out of the list to be bound (e.g. a VPN's `10.0.0.0/8`).
