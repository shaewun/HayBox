# Remapper page

This page is for people working on the remapper. To put it on a Schism, see the [install guide](../docs/INSTALL-SCHISM.md).

`index.html` is the whole thing: one file, no build step, no server, no network use. Open it from disk in Chrome or Edge. It talks to the controller over USB with Web Serial, following [docs/PROTOCOL.md](../docs/PROTOCOL.md).

With this project's firmware, press any button on the controller and pick what it should do. Without it, click the button in the drawing.

| Where | What |
|---|---|
| Always on top | Save, Undo, Redo, Revert and the default USB mode |
| **Buttons** | Profiles, the drawing, remapping and testing |
| **Holds** | Holds that switch profile, and holds while plugging in. Click a line to change it |
| **More** | Opposite directions (SOCD): a rule for each pair, or a toggle for each pair of keys in a keyboard profile. Backups, the built-in setup |

Before anything is connected, the start screen shows the built-in profiles to look at. Anything there that needs a controller, such as **New profile**, leads to connecting one.

## Which firmware does what

The page asks for `LINK_INFO` and goes by the answer. It never goes by the device name, because other firmware on a Schism also calls itself `schism`.

| Firmware | Drawn as a Schism | Load, back up, save | Live presses and trying changes |
|---|---|---|---|
| This project's | yes | yes | yes |
| Stock HayBox | yes | in setup mode | no |
| Other firmware, such as Rectangle Corner's | yes | in setup mode, with a warning that action names may be wrong | no |

Any of these on a different controller works the same way. It has its own drawing if there is one (below), and otherwise its buttons are in a plain list.

A controller is a Schism if its device name is `schism` or starts with `schism_`, such as `schism_custom`: other builds for the same hardware (`isSchismName`).

## What the buttons are called

By HayBox's own numbers, everywhere: `LF1` to `LF4`, `RF1` to `RF8`, `LT1` to `LT3`, `RT1` to `RT5` and `MB1` on a Schism. They are the `BTN_` names in HayBox's config and in its [button picture](../docs/images/default-button-mapping.png). The number stands for the switch, so it stays the same when the button is remapped.

## Fixing the drawing

If pressing a switch lights up the wrong button, correct `SCHISM_SWITCHES`, the first table in the script. Swap the IDs and leave the coordinates alone. Nothing else needs to change.

The hole positions come from the switch plate drawings in [RVZNLLC/Schism](https://github.com/RVZNLLC/Schism), used here under GPL-3.0 with their designer's permission. Those files do not name the switches, so the IDs are inferred.

## Other controllers' drawings

The device name, which is the name of the firmware build, picks the drawing (`DRAWINGS`). Switch centres are copied from hardware files, in their millimetres. No artwork is taken from them.

| Build | Positions from | Not checked |
|---|---|---|
| `gccmx` | [Crane1195/GCCMX](https://github.com/Crane1195/GCCMX), the KiCad board | |
| `htangl_v1` | [HTangl/HTangl-Controller](https://github.com/HTangl/HTangl-Controller), the V1.1 KiCad board | |
| `b0xx_r2` | [Crane1195/DIYB0XX](https://github.com/Crane1195/DIYB0XX), top panel DXF | A DIY copy of the B0XX layout, not the maker's drawing |
| `b0xx_r1`, `b0xx_r4` | the same file; r1 has no RF7 or RF8 | That these two revisions space their buttons the same |

None of these has been tried on the controller itself. The IDs on the two boards come from the names on their switches, matched to the pins in `config/<build>/config.cpp`. The B0XX file has no names; its IDs follow GCCMX, which has the same column spacing.

Not drawn, so they get the plain grid:

- **smashbox:** Hit Box's art template has the hole positions, but nothing found says which pin is in which hole. It takes someone with a Smash Box to press each button.
- **lbx, c53:** no published positions were found. The matrix in the C53 config is how it is wired, not where the buttons are.
- **gccpcb1, gccpcb2, pico, arduino_\*:** boards that people build their own controller on.

## How it reads presses

The page looks at the buttons about 60 times a second. These rules are the ones that are easy to break:

- **One press, one prompt.** After a press, everything has to be let go before the next one counts. What is held while plugging in is not a press.
- **Only while you are looking.** The controller is also a live gamepad, so presses open nothing while the page is hidden or another window is in front, or on another tab than **Buttons**. The switch to **Test** turns prompts off.
- **A hold is the most buttons that were down at once,** and it is finished when all are let go.
- **The controller can type.** A keyboard profile over DInput sends key presses to this page too. A key only counts if no controller button was down around it (`byHand`).

Key names are for a US keyboard. The controller sends a place on the keyboard, not a letter, so on another layout the same key gives what is printed there.

## Default USB mode

The picker above the tabs has one button for each USB mode. Clicking one asks which profile it should start in, and nothing changes until a profile is picked. It sets `default_usb_backend_config`: the plug-in rule used over USB with nothing held (`chooseUsb`). A rule with a hold is only shared while it starts in the same profile. Otherwise the mode gets a rule without a hold, so a hold keeps the profile it had. Changing a hold never changes the USB mode: if both use the same rule, `setRule` gives USB one of its own.

Over Switch there is no link, so the page says which hold gets you back before you save.

## When the controller stops answering

After about 3 seconds of silence the page says so, keeps your changes, and asks you to unplug it and plug it back in. A frozen controller also stops *taking* bytes, so a write or a close can hang forever. Nothing in `Link` waits without a time limit (`inTime`). Keep it that way.

## Stick numbers in Test

- **Melee** is `(raw - 128) / 80`. It only shows for a Melee profile, because the other games use another range (100 steps in Project M, Ultimate and Rivals of Aether).
- **XInput** is what `XInputBackend.cpp` sends, `(raw - 128) * 65535 / 255 + 128`. It only shows while connected over XInput. If that line changes in the firmware, change `xinputStick` too.

## Tests

Open `tests.html` in Chrome or Edge, with `index.html` beside it. It loads the source of `index.html` and tests that exact code, so there is no second copy to keep up to date. `tests.html?only=save` runs only tests with "save" in the name.

One group of tests uses a setup saved by other firmware. The tests never open a real port. They do not prove that a real controller works.

### Trying the page by hand

For working on the page only: `index.html?test` adds a strip with a pretend controller. It speaks the real packets, with input viewer text mixed in and packets split at odd places. Clicks on the drawing can edit, tap or hold its buttons. It follows plug-in holds, types keys over DInput, can be unplugged, can freeze and can fail a save. It can also act as older HayBox firmware, as Rectangle Corner's firmware on a Schism, as each drawn controller, or as one with no drawing. Without `?test` it cannot be started.

## Inside `index.html`

| Script | What it holds |
|---|---|
| `core` | Everything without a screen: the switch table, action names, keys, protobuf, remapping, profiles, plug-in rules, reading presses, backups, packets, the link, the editing session and the pretend controller |
| `app` | The screen: drawing, the prompt, live view, settings, messages |

Names in the code always say `physical` (the switch under a finger) or `logical` (the action slot a game mode reads). Both kinds of hold use physical buttons: a **profile hold** switches profile while playing, and a **plug-in hold** is read once, when the controller is plugged in. Opposite direction rules and keyboard keys use logical ones.

Profiles, plug-in rules and keyboard tables refer to each other by position. Add and remove them only with `addProfile`, `removeProfile`, `addRule`, `setRule`, `removeRule` and `chooseUsb`, which correct every reference.
