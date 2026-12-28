---
status: accepted
date: 28-12-2026
tags: [adr, architecture, link]
---

# The Link is Web Serial over the ST-LINK virtual COM port

The App reaches the Board through Chrome's Web Serial API on the ST-LINK virtual COM port, over the one mini-B to USB-A cable that already powers and flashes the Board. Every hardware run happens on a workstation that pulls from GitHub, so the design avoids failures that only the bench can debug: a UART comes up on the first try, while USB device bring-up was the top risk in the Dam Dam v1.7 risk register (P × I = 0.20).

## Considered options

- Web Serial over a USB CDC device on the user port: about 0.8 MB/s and flow control built into USB, but a second cable and USB bring-up that only the bench can debug. It stays the upgrade path.
- WebUSB with a vendor class: the most firmware work, for no gain over CDC.

## Consequences

- Bandwidth is about 92 KB/s at 921,600 baud, twice the 44.1 KB/s of 22.05 kHz 16-bit mono PCM; the sample format must fit inside it, and the first bench run measures the real ceiling.
- A UART has no flow control, so the Board grants Credits and the App never sends past them; the same protocol runs unchanged over CDC if the Link is upgraded.
- Chrome sees any ST-LINK, so Connect filters by ST's vendor ID and then confirms a Spectrumz Board by handshake.
- The virtual COM port carries data, so firmware logs travel as messages to the App instead of a separate printf port.
