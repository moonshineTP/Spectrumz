---
status: accepted
date: 28-12-2026
updated: 29-12-2026
tags: [adr, architecture, link]
---

# The Link is Web Serial over the ST-LINK virtual COM port

The App reaches the Board through Chrome's Web Serial API on the ST-LINK virtual COM port, over the single mini-B to USB-A cable that already powers and flashes the Board. Every hardware run happens on a Host that pulls from GitHub, so the design avoids failures that only bench debugging can resolve: a UART comes up on the first try, whereas custom USB CDC bring-up carries high hardware debug risk.

## Considered options

- Web Serial over USB CDC on the Board's user USB port: about 0.8 MB/s with hardware flow control, but requires a second cable and bench-only USB bring-up. It stays the post-course upgrade path.
- WebUSB with a vendor class: the most firmware work, for no gain over USB CDC.

## Consequences

- Raw bandwidth is 92,160 B/s at 921,600 baud 8N1 (~91,600 B/s after framing, 2.08× the 44,100 B/s of 22.05 kHz 16-bit mono PCM); the first bench run measures the real ceiling.
- A UART has no hardware flow control, so the Board grants Credit in `STATUS` every 20 ms and the App never sends past Credit; the same protocol runs unchanged over USB CDC if the Link is upgraded.
- Chrome lists any ST-LINK on the Host, so Connect filters by ST's vendor ID (`0x0483`) and confirms a Spectrumz Board by `HELLO` / `HELLO_ACK` handshake.
- The Link carries framed messages, so firmware diagnostics travel as `LOG` frames to the App instead of a separate printf port.
