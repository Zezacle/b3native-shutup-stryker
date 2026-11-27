# Shutup Stryker

**A Burnout 3: Takedown mod for [Burnout 3 Native](https://github.com/u0rhs/burnout3-native), by Zezacle**
[zezacle.github.io](https://zezacle.github.io/)

> This was vibe-coded with Claude. I understand if you just threw up a little.

CrashFM DJ Stryker stops interrupting the bops.

During a race, Stryker normally cuts into the middle of a song, pausing the music to talk, then picks the song back up. Shutup Stryker stops that, so songs play through uninterrupted. Optionally, it can also skip his breaks between songs, so one track runs straight into the next.

Every setting is in **PC SETTINGS › MODS › Shutup Stryker**.

---

## Requirements

- [Burnout 3 Native](https://github.com/u0rhs/burnout3-native) **1.4.0** or later
- Your own copy of Burnout 3: Takedown (PS2). This mod contains no game files.

## Installing

1. Download the latest `shutup-stryker-vX.Y.Z.zip` from [Releases](../../releases).
2. In the Burnout 3 Native launcher, go to **Mods → Open mods folder**.
3. Unzip the download there, so you have a `shutup-stryker` folder in the mods folder.
4. Back in the launcher, press **Look again**, turn the mod on, and approve it when asked.

To build it yourself instead, use the port's SDK (`sdk/build_windows.cmd`) on the folder containing `mod.ini` and `src`.

---

## Where it applies

- **During races,** wherever the race radio plays: World Tour, Single Events and every other event with CrashFM.
- **Menus are never changed.** Stryker talks in the menus as usual.
- **Race-start lines are never changed.** The DJ line that plays as a race begins is left alone.
- **Gameplay is untouched.** This mod only affects the radio, so your ghosts, best times and replays are unaffected.

---

## Settings at a glance

| Setting | Options | Default |
|---|---|---|
| No DJ in the middle of songs | Off, On | On |
| No DJ between songs | Off, On | Off |
| Debug Mode | Off, On | Off |

---

## No DJ in the middle of songs

*Stryker never cuts into a song that is playing.*

- **On** (default): songs play through from start to finish. Stryker never pauses the music to talk.
- **Off**: the game's normal behaviour. About a minute into a song, Stryker may pause it for a DJ break, then resume it.

---

## No DJ between songs

*Stryker stays quiet when a song ends; the next song starts right away.*

- **Off** (default): the game's normal behaviour. When a song ends, Stryker talks before the next one starts.
- **On**: when a song ends, the next one starts without a DJ break.

The short CrashFM jingle can still play between songs. It's part of the radio, not Stryker's talking.

**Together:** with both settings on, Stryker only speaks at the start of a race, and the music plays uninterrupted for the rest of it.

---

## Debug Mode

For testing and reporting problems.

- **Off** (default): nothing extra.
- **On**: writes a line to the game's log file each time the mod stops a DJ break:

```
blocked a mid-song DJ break
blocked an end-of-song DJ break
```

Only breaks the mod actually stopped are logged.

---

## Also by Zezacle

- **[Difficulty Tweaks](https://github.com/Zezacle/b3native-difficulty-tweaks):** makes Burnout 3 harder, with a Wreck Limit, visual or functional car damage, and wall grinding that drains your boost.

---

## Reporting problems

Open an [issue](../../issues) with what happened and, ideally, the game's log from a run with **Debug Mode** on (`run-….log`, written by Burnout 3 Native for each session).
