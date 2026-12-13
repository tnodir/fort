# Driver internals (`src/driver/`)

Traffic accounting, the WFP provider and the flows' log: `driver.md`.

## Files

`fortdrv.c` entry point; `fortcout.c` the callouts' registration, `fortcout_ale.c` ALE, `fortcout_proxy.c` its proxied connections' origin (proxy.md), `fortcout_pkt.c` packet; `common/fortconf_conn.c` the ALE connection's decision, shared with the UI's Filter Simulator (`DriverCommon::confConnFilter()` on the conf buffers written as for the driver; a client asks the service by RPC), accessing the conf via callbacks so the driver keeps its locks; `common/fortconf_proxy.c` its proxies' checks (proxy.md); `fortcnf*.c` the live conf under reader-writer locks; `fortbuf.c` the log ring buffer; `fortpkt.c` packets' cloning and re-injection, `fortpkt_shaper.c` the Speed Limits' queues, `fortpkt_pending.c` Ask to Connect; `fortstat.c` traffic accounting; `fortps.c` processes, `fortpsname.c` their names, interned (equal names are the same one); `fortpool.c`/`forttlsf.c` allocators; `fortmod.c` + `loader/` the self-loading module (fortfwdl.sys unpacks the signed payload); `proxycb/` callout trampolines (.asm per arch).

`fortdrv.vcxproj` compiles **only `fortdrv_amalg.c`** (it `#include`s every driver .c): a new driver source file goes there *and* to `FortFirewallDriver.pro`. In the amalgamation `FORT_API` is `static` (`driver/common/common.h`), so a function called from another driver .c needs `FORT_API` and a prototype in its header; the user-mode driver test app (`FortFirewallDriver.pro`, `driver/test/tst_*.c`) compiles each .c separately and catches a missing one.

## The ALE connection's decision

`fort_callout_ale_check_conf()`: when `fort_conf_conn_flags_filtered()` (Filter Enabled, Block All, the DNS ports, Block Internet/LAN, the LAN and Internet address groups) decides the connection alone, the App isn't checked: no flow context (no traffic, no Speed Limits), no new App logged. Else `fort_callout_ale_check_app()`: `fort_conf_conn_app_allowed()` decides by the App (an `act.blocked` already unset is allowed at once: the Filter Disabled with the traffic collected, an allowed Internet address; then Fort's Service is permitted hard while `dns_forwarder_enabled`); an allowed connection gets its flow context, a blocked one may be asked (`fort_callout_ale_ask()`), an unknown App is logged as new. Then it's logged by the log flags (never with `FORT_CONN_REASON_UNKNOWN`; else as `FORT_LOG_CONN_ACTIVITY`: `driver.md`).

`DriverCommon::confConnFilter()` doesn't show whether the flags or the App decided: a test of that calls `fort_conf_conn_flags_filtered()` (`ConnFilterTest::connFlagsFiltered()`). A Zones callback (`fort_devconf_zones_ip_included()`) takes the conf's spin lock on each call: call it only with a zones mask (cf. `fort_conf_conn_zone_filtered()`).

## The System's packets sent by a program

A packet injected by another driver for a user process (WinDivert's `WinDivertSend()`: zapret's winws.exe, GoodbyeDPI) reaches the ALE layers as the System's (PID 4), as does an outbound ICMP echo request (the stack sends it on a process's `IcmpSendEcho()`: ping.exe, tracert.exe). `fort_callout_ale_fill_meta_sender()` gives such a connection (`FWPS_PACKET_INJECTED_BY_OTHER`, or an ICMP echo request: the ALE layers put the ICMP type into the local port) classified outside a DPC in a non-system thread to the current process (`conn->sent_by_proc`): it comes at `DISPATCH_LEVEL`, raised by the sending thread. In a DPC or a system thread it stays the System's. Checked on Win11 (2026-11-29): ping.exe's and tracert.exe's echo requests are classified in their threads at `DISPATCH_LEVEL`, not in a DPC, without the injected flag.

- An injected one is logged with `FORT_LOG_CONN_INJECTED` ("Injected Packets"); an ICMP echo request injected by another driver isn't: its reauth can't tell it from the stack's one.
- The image path can't be queried at `DISPATCH_LEVEL`, so every ps_tree node keeps it (`image_name`) from the process's creation or enumeration; `ps_name` can't hold it, as the name replacing the path (a service's, an inherited parent's) still applies over it.
- The flow's context keeps the process (`FORT_FLOW_SENT_BY_PROC`, the flow's origin by `fort_flow_origin()`): a reauth runs in an arbitrary thread, so it takes the PID from the flow and the path from the node (the node gone: the metadata's path with the sender's PID).
- A pended connection keeps the sender's PID in its pending packet's `origin`; its completion's reauth has no flow context yet, so it takes the PID from the pending's decided flows (`fort_pending_flow_origin()`, till their expiration: `fort_callout_ale_flow_origin()` looks there when the flow has no origin kept).
