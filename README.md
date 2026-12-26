<p align="center">
  <img src="./assets/icon.svg" width="116" alt="PS5-JB-Welcome-Notify Icon" />
</p>

<h1 align="center">PS5-JB-Welcome-Notify</h1>
<p align="center">
  Lightweight PS5 ELF payload that displays a sequenced pair of native Downloads-style toast notifications greeting the active local PS5 user.<br>
  Created by <b><a href="https://github.com/Edigax">Edigax</a></b>.
</p>

> [!WARNING]
> **Testing Disclaimer:** Please test carefully before relying on new builds on your console. Homebrew payloads interact directly with PS5 system libraries and should be tested on target firmware first.

<p align="center">
  <a href="https://github.com/Edigax/PS5-JB-Welcome-Notify/releases/latest"><img src="https://img.shields.io/github/v/release/Edigax/PS5-JB-Welcome-Notify?style=flat-square&color=155DFC" alt="Latest Release" /></a>
  <img src="https://img.shields.io/badge/Firmware-All_PS5_Firmwares-22C55E?style=flat-square" alt="All PS5 Firmwares" />
  <img src="https://img.shields.io/badge/Style-Downloads_Toast-38BDF8?style=flat-square" alt="Downloads Style Toast" />
  <img src="https://img.shields.io/badge/License-MIT-blue?style=flat-square" alt="MIT License" />
</p>

<p align="center">
  <b>Notification Sequence UI/UX Preview</b><br>
  <img src="./.github/media/preview.png" width="760" alt="PS5-JB-Welcome-Notify Preview" />
</p>

## Overview

- **Firmware Support:** **All jailbroken PS5 firmwares** (no minimum firmware requirement — dynamically links against standard Sony `libSceNotification` and `libSceUserService` system libraries via `elfldr`, with no hardcoded firmware offsets).

Instead of plain debug notifications (`sceKernelSendNotificationRequest`), **PS5-JB-Welcome-Notify** calls **`libSceNotification`** (`sceNotificationSend`) with PS5's native `InteractiveToastTemplateB` (`Downloads` channel) and **`libSceUserService`** to automatically resolve the signed-in console profile:

1. **Startup Delay (`5s`):** Waits 5 seconds after payload launch so the toast appears cleanly after jailbreak/autoloader transitions settle.
2. **Toast 1 — Personalized Greeting (`t + 5s`):**
   - **Header:** `Your PS5 Is Successfully Jailbroken`
   - **Message:** `Welcome, <Username>!` *(auto-detected from the active PS5 profile)*
3. **Toast 2 — Status Banner (`t + 9s`):**
   - **Header:** `PS5 Jailbreak Enabled`
   - **Message:** `Play Has No Limits Now`

---

## Setup Instructions

1. Download **`ps5-jb-welcome-notify-v1.0.0.elf`** from [**Releases**](https://github.com/Edigax/PS5-JB-Welcome-Notify/releases/latest).
2. Send or autoload **`ps5-jb-welcome-notify-v1.0.0.elf`** using **`elfldr` (port `9021`)**, **Payload Manager**, or your jailbreak autoloader sequence.

---

## Building from Source

Requires [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) (`PS5_PAYLOAD_SDK`), GNU Make, and Clang/LLD:

```bash
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
make clean all
```

To deploy directly to a PS5 on your network (`elfldr` on port `9021`):

```bash
PS5_HOST=<your-ps5-ip> make test
```

---

## Project Structure

```text
PS5-JB-Welcome-Notify/
├── .github/
│   ├── media/preview.png        # Notification sequence preview
│   └── workflows/release.yml    # Automated PS5 ELF release workflow
├── assets/icon.svg              # Project vector icon
├── include/notify.h             # Timing constants & Sony stub declarations
├── include/profile_icon.h       # Embedded rounded smiling profile PNG icon
├── src/main.c                   # Active user lookup & sequential toast dispatcher
├── LICENSE                      # MIT License
├── Makefile                     # PS5 Payload SDK build rules
└── README.md
```

---

## Credits

- **[john-tornblom](https://github.com/john-tornblom)** &mdash; [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) &amp; `libSceNotification` / `libSceUserService` stubs
- **[LightningMods](https://github.com/LightningMods)** &mdash; `InteractiveToastTemplateB` reference in `ps5-payload-sdk` samples
- **[Edigax](https://github.com/Edigax)** &mdash; **PS5-JB-Welcome-Notify** payload sequence &amp; packaging

---

## Support My Work

If this project helped you or saved you time, you can support ongoing development and hardware testing:

| 🇮🇳 India | 🌍 International |
| :---: | :---: |
| <a href="https://buymeachai.ezee.li/Edigax"><img src="https://buymeachai.ezee.li/assets/images/buymeachai-button.png" height="44" alt="Buy Me A Chai (India)" /></a> | <a href="https://buymeacoffee.com/amithedigax"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" height="44" alt="Buy Me A Coffee (International)" /></a> |
| **[Buy Me A Chai](https://buymeachai.ezee.li/Edigax)** &mdash; For Indian users | **[Buy Me A Coffee](https://buymeacoffee.com/amithedigax)** &mdash; For International users |

---

## License

Licensed under the **MIT License** &mdash; see [LICENSE](./LICENSE).
