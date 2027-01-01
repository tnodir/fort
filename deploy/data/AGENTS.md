# Fort Firewall: a guide for AI agents

Fort Firewall is a Windows firewall filtering the connections by programs. `FortCtl.exe`, in this file's folder, controls the running Fort from the command line. Run it by its full path, if the folder is not in `PATH`.

Sections of this file by the command line: `FortCtl help agent` prints all of it, `FortCtl help rules` the rule texts' syntax, `FortCtl help decide` the order of the checks. `FortCtl help` lists the commands, `FortCtl help <command>` shows a command's usage and keys. The help works without a running Fort.

## Before changing anything

- The firewall protects the user's computer. Change only what the user asked for, and say what you have changed.
- Never turn the filter off, switch the filter mode, import a backup, clear the history or delete objects as a way around a problem: ask the user first.
- Read the current state first: `filter report`, `filter-mode report`, `block report`, `conf get`, `prog get`, `prog get-rules`.
- Check a change by `simulate`, before and after it. It changes nothing.
- To undo a change later, save the old values: the output of `prog get --json` and `rule get --json`, or all the settings by `backup export <folder>`. The backup has the proxies' passwords in plain text: keep it out of shared folders and repositories.
- Fort may ask the user for a password or a confirmation in its own window: see "Password and confirmation". Don't ask for the password in the chat.

## Running commands

```
FortCtl <command> [<argument>...] [--json] [-o <file>] [--password-stdin]
```

- Use `--json`: the output is one line of ASCII, whatever the console's code page is. `window` and `ui` have no JSON output.
- The options go after the command.
- Allow a command 150 seconds: it waits for the user's answer for up to 2 minutes. When FortCtl is terminated, the command's password window is closed and the command isn't run.
- Use `FortCtl.exe`, not `FortFirewall.exe -c`: that one is a windowed program, which the console doesn't wait for.

### Results

| Exit code | Meaning |
|---|---|
| 0 | Success |
| 2 | Failure |
| 70 and more | The value of a `report` action: 70 is the first value in the command's usage. With `--json` read `value` instead |
| 99 | The object or the argument's file is not found, or, without `--json`, `dns test` has a server that didn't answer |

With `--json` a changing command prints `{"ok":true}`, with the new object's `id` after an `add` and with `warnings`, if any. `dns test --json` gives the array of the servers and exits with 0. An error is printed to the standard output too:

```
{"code":"not_found","error":"Group not found: Gmes","hint":"Existing: 1 Main, 2 Games","ok":false}
```

| `code` | What to do |
|---|---|
| `unknown_command`, `invalid_argument` | Fix the command by `error` and `hint` |
| `not_found`, `ambiguous` | Choose an object from `hint` or by the `list` action. `ambiguous`: use the id. "File not found": fix the path of the file |
| `already_exists` | Change the existing object instead of adding |
| `too_large` | A limit is reached: see `error` |
| `password_required`, `not_confirmed` | The user didn't enter the password or rejected the command. Ask the user, don't repeat it in a loop |
| `read_only`, `disabled` | The user limited the command line in Fort's options. Tell them, don't look for a way around |
| `not_running` | Ask the user to start Fort Firewall, or its service |
| `timeout` | The command may have been done: check the state before repeating |
| `failed` | See `error` |

### Password and confirmation

The user chooses the command line's mode in Fort's options:

- Full: every command works. With a password set, Fort asks for it in its window, unless it is unlocked.
- Confirmed: the reading commands work at once, each other command is shown to the user and waits for the password.
- Read-only: only the reading commands work.
- Disabled: none works.

The reading commands are the `report`, `get`, `get-text`, `get-filters`, `get-rules`, `get-zones` and `list` actions. `simulate`, `dns test`, `report <file>`, `backup export` and `conf update-driver` are not among them.

`--password-stdin` reads the password from the first line of the standard input. It is for the user's own scripts with a password file. It doesn't replace the confirmation in the Confirmed mode.

### Arguments

- A program is given by its full path, as `prog list` and `conn list` print it. The case of the letters doesn't matter. Quote a path with spaces.
- A Rule is given by its exact name, case-sensitive.
- A Group, Zone, Proxy, Time Period and Scenario are given by their id or exact name. A number is always the id.
- `<key>=<value>` sets a field: a Boolean is 0 or 1, a list is separated by commas, an empty list clears it. Quote the whole argument, if the value has spaces: `"notes=My notes"`. An object with a comma in its name is given in a list by its id.
- With a wrong key or value nothing is changed.

### Texts and files

`rule add`, `rule set-text`, `prog set-filters`, `prog set-rules`, `addr set-text` and `zone add` read a text from a UTF-8 file. `-` instead of the file is the standard input. With `--password-stdin` its first line is the password, the text follows.

- An empty standard input is an error. To clear a text, give an empty file.
- Windows PowerShell 5.1 sends a text to a program's input in ASCII: other letters become `?`. Set `$OutputEncoding = [Text.UTF8Encoding]::new($false)` first, or use a file.
- To read a text, use the `get` action with `--json`: a Rule's text is in `text`, a program's Network Filters are in `filters`. The `get-text`, `get-filters` and `get-rules` actions only write to a file: `-` there makes a file named `-`.
- `zone add` only saves the Zone: load its addresses by `zone update`, which updates all the Zones and returns before it's done. Check `lastSuccess` and `addressCount` of `zone get <zone> --json`.

## Common tasks

### Why is a program blocked?

```
FortCtl conn list "C:\Apps\app.exe" limit=20 --json
FortCtl simulate "C:\Apps\app.exe" 203.0.113.7 port=443 proto=tcp --json
```

Look at `blocked` or `result`, then at `reasonText`, `ruleName` and `zoneName`: they name the step of "How Fort decides" and its object. `reason` 0 (`Unknown`) means that the settings decided before the programs: see its steps 1-3, 5 and 6.

An empty `conn list` doesn't prove that nothing was blocked: these steps aren't logged, and the logging may be off (`logAllowedConn` and `logBlockedConn` of `conf get` and of `prog get`). With `logAlertedConn` of `conf get` on, only the connections of the alerted programs (the new ones, not reviewed by the user yet) and the ones marked by `alert` in a rule's text are logged.

`simulate` takes `port` (443), `proto` (tcp), `dir=in|out` (out), `host`, `localIp`, `localPort`, `profile` (public) and others: see `FortCtl help simulate`. `hostDependent` true in its result means that the result depends on the host name: give it by `host=`. `inherit=<program-path>` is for a child process of a program with "Apply to child processes".

### Allow or block a program

```
FortCtl prog allow "C:\Apps\app.exe" --json
FortCtl prog block "C:\Apps\app.exe" --json
```

It adds the program, if it isn't in the list, else changes its action only: its rules, filters and zones stay. `prog ask` pauses its connections till the user's decision. `prog kill` also doesn't let the program run, even with the filter off, and usually terminates its running processes. `prog add` only opens a window for the user.

### Allow a program to connect to one address only

Save the rule's text to a file, e.g. `rule.txt`:

```text
203.0.113.7:tcp(443)
```

Then, in this order, so that the program isn't open in between:

```
FortCtl prog get "C:\Apps\app.exe" --json
FortCtl rule add "App: server only" rule.txt terminate=1 terminateAction=block --json
FortCtl prog block "C:\Apps\app.exe" --json
FortCtl prog add-rule "C:\Apps\app.exe" "App: server only" --json
FortCtl prog allow "C:\Apps\app.exe" --json
FortCtl simulate "C:\Apps\app.exe" 203.0.113.7 port=443 --json
FortCtl simulate "C:\Apps\app.exe" 198.51.100.1 port=443 --json
```

The first `simulate` has to give `allowed`, the second one `blocked`, both with the new rule in `ruleName`. Otherwise:

- `prog add-rule` adds the rule after the program's other Rules. An earlier one, the program's Network Filters, its Groups' Rules, its Zones or a global rule may decide first: see `ruleName` and `reasonText`.
- The local network stays open, unless `filterLocalNet` of `conf get` is 1. Setting it makes the local network's traffic of all the programs filtered: ask the user.
- The program's names are usually resolved by the Windows DNS service, which is another program. If this one sends its own DNS queries, allow its DNS server in the text too.

### Block an address for all programs

```
FortCtl rule add "Block: example" rule.txt type=global-before action=block --json
```

It is checked before the programs' settings. Use `type=global-after` to let the programs' own rules win. The global rules go by their names, in alphabetical order.

### Ask to Connect

```
FortCtl pending list --json
```

It lists the connections waiting for the user's decision. Decide by `pending allow|block|continue <conn-id>` only when the user told you what to do with this connection.

## Rule texts

A rule's text describes connections. When it matches a connection, the rule's `action` is applied; otherwise the next checks go on. An empty text matches nothing, but such a rule may still match by its zones (`acceptZones`, `rejectZones`).

A new line or `|` is OR. `:` is AND. Values in brackets, separated by commas, are OR. `{ }` groups lines, up to 7 levels. `!` before a filter or a group is NOT. `#` starts a comment.

```text
# Two DNS servers
ip(1.1.1.1, 8.8.8.8):udp(53)

# Two ports of a network
203.0.113.0/24:tcp(80, 8000-8080)

# IPv6 is always in square brackets
[2001:db8::1]:443

# Outbound web or DNS
dir(out):{
tcp(80, 443)
udp(53)
}

# Everything but the local network
!area(lan)
```

An unnamed value at the start of a line is an address, an unnamed value after an address is a remote port: `1.1.1.1:53`. Name the other ones.

| Filter | Matches |
|---|---|
| `ip`, `port` | The remote address and port: an address, a range `10.0.0.1-10.0.0.9` or a network `10.0.0.0/8` |
| `local_ip`, `local_port` | The local address and port |
| `tcp`, `udp` | The protocol and the remote port: `tcp(443)`. For any port use `proto(tcp)` |
| `proto` | `tcp`, `udp`, `icmp`, `icmpv6` or a number |
| `icmp_type`, `icmp_code` | The ICMP type and code |
| `ip_ver` | `4` or `6` |
| `dir` | `in` or `out` |
| `area` | `localhost`, `lan` or `inet` |
| `profile` | The network's profile: `public`, `private` or `domain`, one value |
| `host` | The addresses of host names: `host(example.com, *.example.com)`. Needs Fort's DNS filtering on, else never matches |
| `country` | The remote address's country: `country(de, fr)`. Needs the downloaded countries' database, else never matches |
| `path` | The path of the connection's own process, e.g. of a child process. `*` is within a folder, `**` is across folders |
| `zones` | The rule's own zones, with its `inlineZones=1`: `zones(accepted)` or `zones(rejected)` |
| `act` | This line's own action instead of the rule's one: `allow`, `block`, `ask` or `drop` (blocks silently) |
| `opt` | `log`, `nolog` or `alert` |

A filter that never matches does match under `!`: `!host(...)` and `!country(...)` without their data match every address.

```text
# A value with a colon, a space, a comma or a bracket is in quotes
path("C:\Program Files\App\**", **\curl.exe):tcp(443)

# Inbound Remote Desktop: the port is the local one
proto(tcp):local_port(3389):dir(in)

# The lines' own actions
198.51.100.0/24:act(block)
host(*.example.com):tcp(443):act(allow)
```

The rule's keys:

- `action=allow|block|ask`: for the connections matched by the text.
- `terminate=1 terminateAction=allow|block|ask|drop`: for all the connections not matched by it. Such a rule always decides, nothing after it is checked. Without it a rule only adds exceptions: an allowing rule of an allowed program restricts nothing.
- `type=app|global-before|global-after|preset`: an `app` rule works only after it is added to a program by `prog add-rule` or to a Group by `group set <group> rule=<rule-name>`. A `preset` is a part of other rules, it may be added to a program too.
- `enabled`, `period` with `periodEnabled` (a Time Period): an inactive rule is skipped.

A program has up to 32 Rules. An error in a text is reported with its line and column, and nothing is saved.

## How Fort decides

Each new connection is checked in this order. The first step that decides wins. In the brackets: the setting of `conf get`, then the connection's `reasonText`.

1. Loopback and broadcast are allowed, unless `filterLocals` is 1. Not logged. The queries to Fort's own DNS forwarder on the loopback are allowed with it too ("Query to the DNS Forwarder"). But `blockTraffic` stops all the loopback here, these queries too, and the broadcast, `blockLanTraffic` the broadcast only: they go on to the next steps.
2. The filter is off (`filterEnabled` is 0): everything is allowed. Not logged.
3. All traffic is blocked (`blockTraffic`). Not logged.
4. Outbound DNS, ports 53 and 853, past Fort's DNS forwarder is blocked, the local network's servers too (`blockDnsPorts` with `dnsForwarderEnabled`; "Block DNS port", "Block DNS over TLS port").
5. The local network's addresses: blocked by `blockLanTraffic`, else allowed when `filterLocalNet` is 0, which is the default. Not logged. So by default no program's setting or rule is checked for the local network.
6. The Internet is blocked (`blockInetTraffic`). Not logged.
7. The global address lists of `addr`: `block-inet` blocks ("Blocked Internet address"), then `allow-inet` allows ("Allowed Internet address"), for every program.
8. Fort's own DNS forwarder is allowed ("DNS Forwarder").
9. The program is found by its path. In the Ignore filter mode an unknown program is left to the other firewalls at once: not logged, no rule is checked.
10. The rules of the type `global-before` ("Global Rule before App Rules"). They win over the program's Block.
11. A program not in the list:
    - Its path is in the list, but its file was changed, is of another publisher or can't be verified: blocked in any filter mode, asked in Ask to Connect.
    - Otherwise the filter mode ("Filter Mode"): `learn` and `allow` go on to step 19, `block` blocks, `ask` pauses the connection till the user's decision.
    - In Ask to Connect an alerted program, i.e. a new one not reviewed by the user yet, is asked as one not in the list: its own settings and rules aren't checked.
12. The program's action is Block or Kill ("Program").
13. The program's `blockInbound`, `blockOutbound`, `blockInet` and `blockLan`.
14. The program's Groups are off ("Disabled Group"; `groupBlocked`).
15. The program's `rejectZones` block, `acceptZones` allow and block all the other addresses ("Zone").
16. The Rules of the program's active Groups, by the Groups' ids ("Rule").
17. The program's Network Filters ("Program's Network Filter").
18. The program's Rules, in their order ("Rule"), then the terminating action of its Network Filters.
19. The rules of the type `global-after` ("Global Rule after App Rules").
20. Nothing decided: the program's action, allow or ask ("Program"), or the filter mode's allow.
21. An allowed connection, step 7's one too, is still blocked, when it can't go by the program's proxy or network interface ("Not proxied", "Not bound to its interface").

A connection already established is checked again after a change of the settings.
