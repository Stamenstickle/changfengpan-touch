# Wireless riichi with Atom Lite reed switches

Connect four normally-open reed switches between G33/P1, G23/P2, G19/P3,
G22/P4 and a shared GND. Inputs use internal pull-ups; never connect 5V to an
input. Player positions are top, left, bottom and right respectively.

Power both boards and open the scoreboard's main four-player screen. Remove
the magnet for at least half a second first, then close the switch for 60 ms.
A successful event immediately deducts 1,000 points, adds one riichi stick,
marks the player and uses the existing riichi sound/music. Existing undo and
manual cancellation still work. Removing the magnet for at least 500 ms cancels
this hand's declaration, refunds 1,000 points and removes one stick. Replace it
to declare again. Holding either state never repeats; short bounce is ignored.
A switch closed at boot must open first.
Inputs already open at Atom startup announce cancellation once, so a saved
declaration is not left behind after a restart with the magnet removed. The
scoreboard must be on its main screen. Every two seconds, `INPUT raw_closed`
logs the GPIO bitmask, from P1 in bit 0 to P4 in bit 3, for physical diagnostics.

Settlement clears the hand's declaration flags. Removing a magnet afterwards
cannot refund a previous hand's stick. A held magnet does not automatically
declare in the next hand: remove and replace it first. State following is not
guaranteed while disconnected or outside the main screen; remove and replace
the magnet on returning. Unsent edges for the same player are coalesced.

Already-declared players incur no further deduction. Ended games, fewer than
1,000 points and 99 sticks reject the event. Other pages, previews, the launcher
and Xiaozhi reject events; they are not applied later on returning. Return to
the main screen, remove the magnet and try again.

Atom LED: dim blue = idle; yellow = sending; green = applied; cyan = already
in the requested state; red = rejected, busy or no acknowledgement. Result colors last about
two seconds. Serial output is 115200 baud. `CLOSE` / `OPEN` prove input detection;
`ACK DECLARE` / `ACK CANCEL` identify the operation.
`ACK ... APPLIED` proves scoreboard application. `NO ACK` is expected before
the receiver firmware is installed and running.

ESP-NOW requires no hotspot credentials. Idle probes discover the receiver before
a magnet is placed, then retain its channel with a heartbeat every half-second.
Probes cannot score. Declarations try the learned channel first and sweep channels
1–13 after packet loss or a channel change; retries stop within about 3 seconds.
The receiver handles acknowledgements in its own task, independently of blocking
network scans. While the scoreboard is visible it disables Wi-Fi power saving
for reception, restoring the prior setting on exit; this increases foreground
power use. `LINK channel #` confirms discovery. Sender ACK logs include end-to-end
milliseconds after debounce; receiver result logs include receive-to-commit time.
This kit uses the CN radio region;
adapt the sender's region and scan range for installations elsewhere. Existing
scoreboard Wi-Fi and voice provisioning are unchanged. Events retain their IDs
across retries, and completed events are cached to avoid duplicate application.

Each installation must pair its own devices by setting `CONFIG_RIICHI_REMOTE_MAC` on the touchscreen and `CONFIG_ATOM_SCOREBOARD_MAC` on the Atom before building. Do not publish device-specific MAC addresses. An empty receiver
MAC disables reception. This is MAC-filtered unicast, not encrypted pairing.

See [companion build instructions](../accessories/atom-lite/README.md).
Keep the two firmware types separate: the Atom application is at 0x10000,
bootloader at 0x1000 and partition table at 0x8000. The touchscreen retains its
existing partition layout. Host regressions cannot replace four physical
magnet tests and an audible riichi check.
