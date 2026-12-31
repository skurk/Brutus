# Brutus
<img width="300" height="300" alt="Brutus logo" src="https://github.com/user-attachments/assets/ee997cce-4428-42b0-90a9-e6b70c0c6c17" />

## What is Brutus?
Brutus is an experimental digital mode for amateur radio.

Even though it was originally intended for DXpedition use, it can just as well be used as an alternative to FT8 and similar modes.

## Key features
- No clock dependencies
- Four modes (speeds) supported, automatically selected and mix'n'matched when needed
- Constant frequency hopping, always selects the spot with the least amount of noise for next TX
- CQs auto-adjusts RX window to reduce bandwidth usage. Updated window size is announced in every CQ
- CQs work QSOs in batches sequentally. Optional parallel QSOs possible, applied on good signals within the same 500Hz window
- S&P callers can queue and work CQs sequentally
- Internal web server for remote Brutus control and operation
- Optional locator exchange
- Embedded simulator included, with generated RF noise (QRM, QSB, QRN, etc) plus fake callers
- Uses a custom tailored, highly efficient protocol over BPSK. Designed for short and efficient contacts
- Written in C++ with Qt, runs on any supported platform

## AI Transparency
Artificial intelligence was used to assist the implementation of modulation, as well as transforming protocol into code.

## Author
73 de LB5SH Stian
