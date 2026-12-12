# Private-LAN resident model link

Off by default, including all host builds. The board never starts Wi-Fi or opens a listening socket. The gateway defaults to localhost; enable LAN only deliberately on a trusted private network. HTTP does not encrypt the bearer or game state on that network. Keep gateway model credentials only on the gateway; configure a separate random 32–64 character bearer (ASCII letters, numbers, hyphen, underscore) on both sides. Do not port-forward the service.

To opt in, create device/reslink.cfg below the board's resource root with the following format (LF or CRLF); replace the example IP and token locally:

    LWAI1
    http://192.168.1.10:8783
    YOUR_RANDOM_32_TO_64_CHAR_URL_SAFE_BEARER

The URL accepts only an RFC1918 numerical IPv4 and explicit port 1024–65535, no path, redirect, DNS, public IP, or proxy. Keep this file out of Git and all content bundles; remove it and reboot for offline operation. This file is never written by the board. Leave it absent for safe offline operation.

A low-priority FreeRTOS worker owns at most one socket. UI submission and polling use bounded queues with zero wait. The 1850 ms total deadline includes queue delay and the complete connect/write/read operation. The network payload includes only the documented bounded enum values, ID, and allowlisted game options. No chat logs, arbitrary user input, network commands, filenames, or model keys cross it. The response must match its outstanding option, identity, and kind, and must distinguish offline fallback from model output. Before application the UI still checks current scene/state and request validity. See [gateway docs](V52_RESIDENT_MODEL_BRIDGE.md). A successful firmware compile or mock server proves neither real model inference nor board Wi-Fi.

Host check:

    cc -std=c11 -Wall -Wextra -Werror -pedantic tests/host/test_lw_v52_resident_link.c -o /tmp/lw-resident-link-test
    /tmp/lw-resident-link-test
