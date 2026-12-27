# Remapper protocol (link version 1)

How the firmware and the remapper page talk to each other. When it changes, change this file first, then both sides.

## Two kinds of button

Every `Button` value is used in two different roles. Name the role in code and never mix them.

| Term | Meaning | Where it appears |
|---|---|---|
| **physical button** | The switch under a finger | `ButtonRemap.physical_button`, `activation_binding` (profiles and backends), `INPUTS.physical` |
| **logical button** | The action slot a game mode reads after remapping | `ButtonRemap.activates`, `SocdPair`, `INPUTS.logical` |

With no remap entry, a physical button drives the logical button of the same ID.

- A physical button drives at most one logical button (no macros). The first entry for a physical button wins.
- Several physical buttons may drive the same logical button.
- `activates = BTN_UNSPECIFIED (0)` turns the physical button off. Proto3 omits the zero, so the entry is just the `physical_button` field.
- SOCD pairs follow the action, not the finger: remapping Left moves its SOCD handling with it.

## Schism physical buttons

`LF1-LF4` = 1-4, `RF1-RF8` = 17-24, `LT1-LT3` = 33-35, `RT1-RT5` = 41-45, `MB1` = 49. 21 buttons. `DeviceInfo.device_name` is `schism`.

## What each logical button does

| Logical | Melee | Project M | Ultimate | Rivals | Rivals 2 | FGC |
|---|---|---|---|---|---|---|
| LF3 / LF1 / LF2 / RF4 | Left / Right / Down / Up | same | same | same | same | D-pad Left / D-pad Right / D-pad Down / L2 |
| RT3 / RT5 / RT2 / RT4 | C-Left / C-Right / C-Down / C-Up | same | same | same | same | Select / none / Home / none |
| RT1 | A | A | A | A | A | R3 |
| RF1 | B | B | B | B | B | A |
| RF2 | X | X | X | X | X | B |
| RF6 | Y | Y | Y | Y | Y | Y |
| RF3 | Z | Z | R | R1 | R1 | R2 |
| LF4 | L | L | ZL | L2 | L2 | none |
| RF5 | R | R | ZR | R2 | R2 | X |
| RF7 | Light shield | Light shield | L | L3 | L3 | R1 |
| RF8 | Mid shield | D-pad Up | R | R3 | L1 | L1 |
| MB1 | Start | Start | Start | Start | Start | Start |
| MB2 / MB3 | D-pad Right / D-pad Left | same | Home / Select | Home / Select | Home / Select | none |
| LT1 / LT2 | Mod X / Mod Y | same | same | same | same | D-pad Up / L3 |
| **LT3** (new) | D-pad layer | same | same | same | same | none |
| **MB4 / MB5 / MB6 / MB7** (new) | D-pad Up / Down / Left / Right | same | same | same | same | none |

**D-pad layer:** while held, the four C-stick buttons output D-pad directions and the C-stick stays neutral, exactly as when holding Mod X + Mod Y, but without either modifier touching the left stick. Mod X + Mod Y keeps working.

Stock HayBox reads LT3 in no built-in mode, so that switch does nothing on a Schism there.

## Profiles and holds

No schema change: everything here uses the existing `Config` fields.

**Profiles** are `game_mode_configs`, at most 10. Several profiles may use the same game mode, for example two Melee layouts. Names hold at most 17 bytes.

Profiles are referred to by position, starting at 1, in `CommunicationBackendConfig.default_mode_config`, `ACTIVATE_PROFILE`, `LINK_INFO` and `INPUTS`. Whoever adds, removes or moves a profile must correct every reference. The same goes for `keyboard_mode_config`, `custom_mode_config`, `rgb_config`, `default_backend_config` and `default_usb_backend_config`.

After a new config is applied or previewed, the firmware keeps the active profile position if it still exists, and otherwise uses the active connection's starting profile. The page sends `ACTIVATE_PROFILE` when it wants a different one.

**There are two kinds of hold, and both use physical buttons.**

| Hold | Field | When it is read | Most buttons |
|---|---|---|---|
| Profile hold | `GameModeConfig.activation_binding` | Any time while playing | 4 |
| Plug-in hold | `CommunicationBackendConfig.activation_binding` | Once, at plug-in | 2 |

**Plug-in rules** are `communication_backend_configs`, at most 10. Each one means: when plugged in holding these buttons, connect this way and start in this profile. Several rules may use the same connection type with different holds and profiles, for example GameCube with X held starting in Ultimate.

- The first rule whose buttons are all held wins, so a hold that is part of another must come after it.
- A rule with no buttons is never chosen by a hold. With nothing held, the firmware detects the console and uses the **first** rule of that type, so the rule meant for "nothing held" comes before others of its type.
- Over USB with nothing held, the firmware uses `default_usb_backend_config`.
- On the Schism, holding LT3 at plug-in always starts the bootloader, so a plug-in hold must not contain it.
- Changes to plug-in rules take effect after saving and plugging in again. A preview does not change the connection.

## Remapper drive

On the Schism, holding only LT2 at plug-in connects over DInput, in the profile USB normally starts in, and also shows a read-only USB drive with `remapper/index.html` on it as `Schism Remapper.html`. The link works as in any DInput play. The page is packed into the firmware when it is built (`builder_scripts/remapper_drive.py`).

A plug-in rule that holds only LT2 wins over the drive, unless it connects as NES or SNES, which the Schism has no wires for. The built-in setup has such a SNES rule.

## Transport

USB CDC serial. Each packet is COBS encoded and ends in `0x00`. The first decoded byte is the command, the rest is its payload. Integers are little endian.

The link works in configurator mode **and** during normal DInput and XInput play. There, the port also carries the B0XX input viewer's ASCII lines, so:

- The firmware sends viewer lines until it receives a valid packet, then stops them until 2 s pass without one.
- The firmware sends a lone `0x00` before its first reply after viewer output.
- The page sends a lone `0x00` on connecting, and drops any chunk that is not a valid packet.

One request at a time. The page waits for the reply before sending again.

**The link must never delay a controller report.** Reading is non-blocking with a bounded number of bytes per loop. Console backends (GameCube, N64) do not run it at all. Saving to flash may stall reports briefly and only happens on an explicit save.

### Commands 1-8

Unchanged from upstream, so `haybox-cli` and remapp.ing keep working in configurator mode. `CMD_SET_CONFIG` (4) sent by the host validates, applies and saves.

### Commands added here

| ID | Name | Direction | Payload |
|---|---|---|---|
| `0x40` | GET_LINK_INFO | to device | none |
| `0x41` | LINK_INFO | reply | see below |
| `0x42` | GET_INPUTS | to device | none |
| `0x43` | INPUTS | reply | see below |
| `0x44` | PREVIEW_CONFIG | to device | `Config` protobuf. Validate and apply in RAM only. Reply `CMD_SUCCESS` or `CMD_ERROR` |
| `0x45` | REVERT_CONFIG | to device | none. Reload the saved config. Reply `CMD_SUCCESS` or `CMD_ERROR` |
| `0x46` | ACTIVATE_PROFILE | to device | `u8` profile index, starting at 1. Reply `CMD_SUCCESS` or `CMD_ERROR` |
| `0x47` | GET_DEFAULT_CONFIG | to device | none |
| `0x48` | DEFAULT_CONFIG | reply | The built-in `Config` protobuf. Nothing is saved |

`CMD_ERROR` (5) carries UTF-8 text. A rejected config must leave the running and saved configs exactly as they were.

**LINK_INFO payload (6 bytes)**

| Offset | Type | Field |
|---|---|---|
| 0 | u8 | Link version, `1` |
| 1 | u8 | Flags. Bit 0: a preview is running that is not saved. Bit 1: a valid config is saved in flash. Bit 2: holding LT2 at plug-in shows the [remapper drive](#remapper-drive) |
| 2 | u8 | Active `CommunicationBackendId` |
| 3 | u8 | Active profile index, starting at 1. `0` = none |
| 4 | u16 | Largest encoded `Config` accepted, in bytes |

**INPUTS payload (28 bytes)**

| Offset | Type | Field |
|---|---|---|
| 0 | u64 | Physical buttons held. Bit = `Button` value - 1 |
| 8 | u64 | Logical buttons after remapping, before SOCD |
| 16 | u32 | Digital outputs. Bit = `DigitalOutput` value - 1 |
| 20 | 6 x u8 | Left X, Left Y, Right X, Right Y, L analog, R analog |
| 26 | u8 | Active profile index, starting at 1. `0` = none |
| 27 | u8 | Counter, +1 per reply |

In configurator mode no profile is running, so logical equals physical and the outputs are neutral.

A device that answers `0x40` with `CMD_ERROR` is stock HayBox: offer load and save, without live view.

### Rectangle Corner on a Schism

Rectangle Corner's Schism firmware is built on HayBox and also reports `device_name` `schism`, with `firmware_name` `schism-RCFW-1.3.0`.

- It answers commands 1 and 3, and its saved config parses with the `v0.1.0` schema. Its reply to `0x40` and its handling of `CMD_SET_CONFIG` have not been tested.
- The page must recognise this project's firmware by a `LINK_INFO` reply, never by `device_name`. On any other firmware the action names in the table above may be wrong, so the page says so.
- The saved config stays in flash when the firmware is replaced, so this project's firmware will start with whatever Rectangle Corner or stock HayBox saved. It must load it, or fall back to defaults without overwriting it.

## Test vectors

Both sides must have tests for these.

| Case | Decoded | On the wire |
|---|---|---|
| GET_DEVICE_INFO | `01` | `02 01 00` |
| GET_LINK_INFO | `40` | `02 40 00` |
| LINK_INFO: v1, saved config, XInput, profile 1, 16384 bytes | `41 01 02 02 01 00 40` | `06 41 01 02 02 01 02 40 00` |
| ACTIVATE_PROFILE 3 | `46 03` | `03 46 03 00` |

| `ButtonRemap` | Protobuf |
|---|---|
| Physical RF1 drives logical RT1 | `08 11 10 29` |
| Physical LT3 turned off | `08 23` |
