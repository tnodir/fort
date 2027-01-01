---
name: fort-firewall
description: Inspect and control Fort Firewall on Windows by its FortCtl command line. Use when a program's network access has to be explained, allowed, blocked or limited to some addresses, or when a connection fails on a computer with Fort Firewall.
---

# Fort Firewall

`FortCtl.exe` is in Fort Firewall's folder, by default `C:\Program Files\Fort Firewall`. If it isn't there, take the folder of the running `FortFirewall.exe`, or ask the user.

1. Read the guide before the first command: `FortCtl help agent`. It has the safety rules, the exit codes, the errors and the common tasks.
2. Before writing a rule's text: `FortCtl help rules`.
3. To explain why a connection is allowed or blocked: `FortCtl help decide`.
4. A command's usage: `FortCtl help <command>`.

Use `--json` for the output. Change only what the user asked for, and check it by `FortCtl simulate`.
