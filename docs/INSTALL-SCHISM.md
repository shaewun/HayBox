# Install the remapper on your Schism

You flash one file, once. After that, the remapper lives on the controller: hold **LT2** while plugging in, open the drive that appears, and change any button.

This is **only for the Schism**. Do not put this file on another controller.

So far it has run on one Schism. If yours is the only controller you have for an event this week, wait until after it.

## What you need

- A Schism with both halves connected
- A USB cable that carries data, not only power
- A computer with Chrome or Edge. Firefox and Safari cannot talk to the controller
- The firmware file, which ends in `.uf2`: **[download it here][firmware]**

## Where the buttons are

This guide uses HayBox's button names. The two you need are under your left thumb:

| Button | Where |
|---|---|
| **LT1**, **LT2** | The lower two left thumb buttons. LT2 is the one on the right |
| **LT3**, **MB1** | The upper two left thumb buttons. MB1 (Start) is the one on the right |

![The Schism's buttons and their names](images/schism-remapper.png)

## 1. Back up what you have

Your setup normally stays on the controller when you flash, but keep a copy in case something goes wrong.

1. Download the [remapper page](../remapper/index.html): on GitHub, use the **Download raw file** button. Open the downloaded file in Chrome or Edge.
2. Unplug the Schism. Hold **MB1** while you plug it back in. This is setup mode.
3. Click **Connect controller** and pick the Schism.
4. Open the **More** tab and click **Back up to a file**.

If your firmware is from before HayBox 3.0, there is no setup mode and nothing to back up. Holding MB1 opens a drive named `RPI-RP2` instead. That is the drive you need in step 2, so carry on there.

A backup holds your setup, not your old firmware. To be able to go all the way back, also keep the `.uf2` file of the firmware you use now. Stock HayBox is on [its releases page](https://github.com/JonnyHaystack/HayBox/releases).

## 2. Flash the firmware

1. Unplug the Schism.
2. Hold the small **BOOTSEL** button on the Raspberry Pi Pico inside the Schism while you plug it in. It is awkward to reach, but you only need it this once. A drive named `RPI-RP2` appears.
3. Copy the `.uf2` file onto that drive.
4. The drive disappears by itself and the controller restarts. Some computers warn that the drive was removed too early. That is normal here.

Next time you update, you do not need BOOTSEL. Hold **LT3** while plugging in to get the same drive.

## 3. Open the remapper

1. Unplug the Schism. Hold **only LT2** while you plug it back in.
2. Open the drive named `SCHISM` and double-click `Schism Remapper.html`. If it opens in another browser, open it in Chrome or Edge instead.
3. Click **Connect controller** and pick the Schism.
4. Press any button on the controller, then pick what it should do.
5. Click **Save to controller**.

Changes apply while you try them, and **Revert** goes back to what was saved. The page works without internet.

To play, unplug the Schism and plug it back in with nothing held.

## Buttons to hold while plugging in

These are the built-in ones. You can change most of them in the **Holds** tab.

| Hold | What you get |
|---|---|
| Nothing | XInput on a computer. GameCube on a console or adapter, found automatically |
| **LT2** | The remapper drive |
| **LT3** | The `RPI-RP2` drive, for updating the firmware. This one cannot be changed |
| **MB1** | Setup mode |
| **RF3** | DInput |
| **RF2** | Nintendo Switch |
| **RT3** | Nintendo 64 |

## If something goes wrong

**The `SCHISM` drive does not appear.** Hold LT2 and nothing else, and keep holding it until the controller has started. If your setup already uses LT2 as a plug-in hold, that hold wins. Change it in the **Holds** tab.

**The page cannot find the controller.** Close other tabs and programs that use it, such as an input viewer. Then unplug it, plug it back in and connect again. Over Switch, GameCube and N64 the page cannot reach it, so use LT2.

**No drive appears when you try to flash.** Try another cable first. Many only carry power.

**Every right hand button is dead.** Check the cable between the two halves.

**A profile still has its old layout.** Flashing leaves your saved profiles alone. Make a new Fighting games or Keyboard profile to get the new default layout.

**You want your old setup back.** Open the **More** tab, click **Restore from a file**, pick your backup and save.

**You want your old firmware back.** Hold LT3 while plugging in and copy the old `.uf2` file onto the drive.

Anything else: [open an issue](https://github.com/shaewun/HayBox/issues) and say which firmware you had before.

[firmware]: https://github.com/shaewun/HayBox/releases/download/schism-v1.0/schism-remapper-v1.0.uf2
