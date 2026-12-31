# Brutus

<img width="300" height="300" alt="Brutus logo" src="https://github.com/user-attachments/assets/ee997cce-4428-42b0-90a9-e6b70c0c6c17" />

## What is Brutus?

Brutus is an experimental digital mode for amateur radio.

Even though it was originally intended for DXpedition use, it can just as well be used as an alternative to FT8 and similar modes.

## Key features

- **Zero clock dependencies:** Brutus does not require synchronized clocks: the station calling CQ sets the pace.
- **High-speed throughput:** Simulations demonstrate a capability of over 2,000 QSOs per hour.
- **Automated operation:** Runs continuously with operator supervision, freeing you to work SSB, CW, or other modes simultaneously.
- **Adaptive speed throttling:** Supports four distinct speed modes that mix and match automatically or locked to a single speed when desired.
- **High weak-signal sensitivity:** Fast mode decodes down to -16 dB, while deep mode reaches down to -22 dB.
- **Smart CQ handling:** 
  - Optional Maidenhead locators (if included in the CQ, callers will automatically send theirs).
  - Works callers in batches of 1–32 before sending the next CQ.
  - Decodes and works multiple callers in parallel within the same 500 Hz window.
  - Automatically avoids "problematic" QRGs for both itself and its callers.
- **Queue-based S&P:** Double-click incoming CQs to add them to a queue; Brutus works through them automatically and adjusts speed as needed.
- **QRM & DQRM protection:** Uses constant frequency hopping and always selects the cleanest QRG for the next transmission.
- **Dynamic bandwidth scaling:** Automatically adjusts the RX frequency window when calling CQ based on the number of active callers.
- **Custom BPSK protocol:** Engineered from the ground up for short, high-efficiency QSOs with zero wasted bits.
- **Built-in RF simulator:** Test and experiment with up to 40 simulated callers and realistic band conditions, including QSB, QRN, QRM, and its evil twin, DQRM.
- **Remote control:** Includes a built-in web server for headless or remote operation.
- **Cross-platform:** Written in C++ with a Qt GUI; compiles and runs natively on Linux, macOS, Windows, and other supported platforms.

## Screenshot

<img width="643" height="367" alt="image" src="https://github.com/user-attachments/assets/70b0f8b0-b191-4dc7-85d9-a564a8c67cbf" />

## AI Transparency

Artificial intelligence was used to assist the implementation of modulation, as well as transforming protocol into code.

## Author

73 de LB5SH Stian
