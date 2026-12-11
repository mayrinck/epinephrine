# Third-Party Notices

The ASUS platform support in Epinephrine (hardware detection, performance
profiles, supergfxd integration and Aura RGB) was developed by studying the
public interfaces of the projects listed below. **No source code was copied
into this repository** — all logic was rewritten in C for Epinephrine — but
protocol constants, device tables and interface definitions derived from
those projects are reproduced here, so their licenses require attribution.

---

## asusctl / rog-aura / rog-platform

* **Project:** <https://github.com/asus-linux/asusctl>
* **License:** Mozilla Public License 2.0 (MPL-2.0)
* **Copyright:** Luke Jones, Denis Benato and contributors

Used as a reference for:

* The Aura laptop keyboard packet layout (17-byte `5d b3 …` effect packet
  plus the `5d b5` SET and `5d b4` APPLY packets).
* Builtin effect ids (`AuraModeNum`), zone ids (`AuraZone`), speed values
  (Low `0xe1` / Med `0xeb` / High `0xf5`) and direction values.
* USB product ids of ROG/TUF keyboards that speak the Aura protocol
  (`AuraDeviceType` classification).
* The ACPI `platform_profile` / `throttle_thermal_policy` interfaces and the
  `asus-armoury` firmware-attributes layout.

This project is not derived work in the MPL-2.0 sense: only facts about
published hardware interfaces were used, and the implementation is original
C code. The MPL-2.0 is retained here out of courtesy and in case the
maintainers consider the device tables a covered compilation.

## supergfxctl / supergfxd

* **Project:** <https://github.com/asus-linux/supergfxctl>
* **License:** Mozilla Public License 2.0 (MPL-2.0)
* **Copyright:** Denis Benato, Luke Jones and contributors

Used as a reference for the D-Bus interface of the `supergfxd` daemon:

* Destination `org.supergfxctl.Daemon`, object path `/org/supergfxctl/Gfx`.
* Methods `Version`, `Mode`, `Supported`, `Vendor`, `Power`, `SetMode`,
  `PendingMode`, `PendingUserAction`, `Config`, `SetConfig`.
* Signals `NotifyGfx`, `NotifyGfxStatus`, `NotifyAction`.
* Wire values of `GfxMode` (`u32`, Hybrid = 0 … None = 6) and
  `UserActionRequired` (`u32`, Logout = 0 … Nothing = 4).

Epinephrine is a pure **client**: all graphics-mode switching stays owned by
`supergfxd`, which is invoked over D-Bus (see `src/epi-supergfx.c`).

## Armoury Crate for Arch Linux (ArmouryCrate-Linux)

* **Project:** <https://github.com/ArmouryCrate-for-Arch/ArmouryCrate-Linux>
* **License:** MIT
* **Copyright:** © 2025 Armoury Crate for Arch Linux Contributors

Used as a reference for read-only ASUS platform detection (DMI probing and
the known keyboard USB product id table in `tools/asus_detect.c`). The MIT
license permits reuse with attribution; the detection logic in
`src/epi-asus.c` was rewritten for Epinephrine.

---

## Linux kernel documentation

The sysfs ABIs used by this project (`platform_profile`,
`firmware-attributes`, `power_supply`, `hwmon`) are described in the Linux
kernel documentation (GPL-2.0). Only the file formats documented there were
implemented; no kernel documentation text is reproduced in this repository.
