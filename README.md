# Open It UP: 2nd Reimplementation

An open-source reimplementation of the **Pump It Up: The 2nd Dance Floor** engine, made to play the game on modern platforms without the original arcade hardware. It is the sequel to Open It UP: 1st Reimplementation and is built on the same engine.

> This repository contains no game files. You need your own copy to play.

> **Web version:** it only works from a web server. Double-clicking `piu.html` will not load the game. See [Web version](#web-version).

## About

Open It UP replicates the behavior of the original binary: game rules, timing, scoring, the life bar, screens, the service menu and game modes. The goal is to behave like the machine, not to reinterpret it. That is why the game runs at a fixed 60 frames per second, at any resolution you want.

- **Open source.** All the code in this repository is under the [MIT](LICENSE) license. Anyone can study it, fix it or port it.
- **BYOG: bring your own game.** The engine includes no images, music, charts or code from the original game. The launcher reads a backup of your own copy and extracts the files once, on your own computer. Nothing is uploaded anywhere.
- **100% AI-assisted.** This project was made entirely with the help of artificial intelligence. We aim to make the game available and preserve it, not to produce handcrafted work. Fixes are welcome.
- **Preservation.** We support the preservation and rescue of abandonware. Arcade games depend on hardware that ages and disappears, and this is an attempt to keep this one playable.

## Download and play

Download your version from the **Releases** section of this repository. None of them include game files.

| Version | File | Status |
|---|---|---|
| Windows | `.exe` | New, in testing |
| macOS (Apple Silicon) | `.zip` with the `.app` | Supported |
| Web | `.zip` (needs a web server, see [below](#web-version)) | New, in testing |

You will need these files from your own copy:

| File | Purpose | Required? |
|---|---|---|
| The game's CHD (any file name) | BGAs, steps, sprites, the 3D dancer and music | Yes |
| `piu10.u9` | Extra sound effects (grades, coins, menus and more). The 2nd uses the same ones as the 1st | No, but those effects will be missing |

The disc of the 2nd has its music first and its data in a second session. Recent versions of `chdman` lose the last music track of the first session when the cue sheet marks the sessions (it is the preview of one of the Remix songs, and it would play silent). Before making the CHD, make a copy of the `.cue` without the lines that start with `REM SESSION` and `REM LEAD-OUT`, and use that copy:

```
chdman createcd -i game-one-session.cue -o game.chd
```

The launcher removes the silence that this leaves between the music and the data, so the result is the same as the disc.

**Windows.** Put the `.exe` in its own folder and open it. The program is not signed, so Windows may block it: choose **More info > Run anyway**.

**macOS.** Unzip the file, put the `.app` in its own folder and open it. It is not signed by Apple, so macOS will block it the first time: allow it in **System Settings > Privacy & Security > Open Anyway**.

To modify the game or compile it yourself, see [BUILDING.md](BUILDING.md).

### Web version

Like the 1st, the web version **needs a web server**. If you double-click `piu.html`, the browser opens it as a local file and blocks the storage the game needs, so it will not load.

1. Unzip `OpenItUP2nd-Web.zip` into its own folder.
2. Open a terminal in that folder and start a local server ([Python](https://www.python.org/downloads/) required; on Windows, use `py` if `python3` is not found):

   ```sh
   python3 -m http.server 8000 --bind 127.0.0.1
   ```

3. Open <http://localhost:8000/piu.html> in a recent browser with WebGL 2 (Chrome, Edge, Firefox or Safari). Keep the terminal open while you play; `Ctrl+C` stops the server.

Any other web server works too. To put it online, upload the contents of the `.zip` to a static host served over **HTTPS**. Never upload the game files: each visitor picks their own copy, and it is extracted in their browser.

### Updating and saved data

Download the new version and replace the program. On Windows and macOS, keep the `Data` folder next to it so you don't have to extract again. On the web, reload the page with `Cmd+Shift+R` or `Ctrl+Shift+R`.

| Version | Extracted files | Settings and controls |
|---|---|---|
| Web | That site's browsing data | That site's browsing data |
| macOS and Windows | `Data` folder, next to the game | `Data/settings.json` |

Extracted files take about 800 MB. On the web, clearing the site's data means extracting again. If macOS or Windows cannot write next to the program, they use `~/Library/Application Support/Open It UP 2nd` or `%LOCALAPPDATA%\Open It UP 2nd`. The 1st and the 2nd keep their files apart.

## How to play

1. In the launcher, choose the game's CHD (any file name) and, if you have it, `piu10.u9`. You only do this once.
2. Adjust the aspect ratio, screen filter, language and display mode (and [AUTO PLAY](#auto-play) if you play without a dance pad), then press **Launch game**. Launching is like turning the machine on: it starts with no credits.
3. Insert coins. By default, 5 coins are 1 credit, and each player pays one credit.
4. Step on the **center** of your pad on the title screen.
5. With SHOW HELP on, a short tutorial plays first. Step on the center to skip it.
6. On the mode screen, step on a corner to choose and on **the same corner again** to confirm. You have 20 seconds.
7. On the music screen, do the same with the four CDs. You have 20 seconds.
8. Step on each arrow as it reaches the fixed arrows at the top.

A second player can join on the mode or music screen by stepping on their center panel, if there is a credit (not in Double).

### Controls

These are the default keys, the same as in the 1st.

| Panel | Player 1 | Player 2 |
|---|---|---|
| Up-left ↖ | `Q` | `U` |
| Up-right ↗ | `E` | `O` |
| Center ● | `S` | `K` |
| Down-left ↙ | `Z` | `M` |
| Down-right ↘ | `C` | `.` |

| Action | Key |
|---|---|
| Insert coin | `5` or `6` |
| Service menu: open and move | `F2` |
| Service menu: select | `F3` |
| Service menu: CLEAR button | `F4` |
| Back to the launcher (turns the machine off), outside the service menu | `Esc` |
| Close the game | `Cmd+Q` on macOS, `Alt+F4` on Windows |

On some Macs the `F` keys need `Fn`. Game keys do not work in the launcher.

To change them, open **Additional settings > Map controls** in the launcher. Click a panel, coin or service button, press the key you want, and press **Save** when you are done. A key cannot be used for two things. **Reset** restores the defaults, and `Esc` cancels. `Esc` cannot be assigned.

### Audio calibration

If the music feels out of step with the arrows, open **Additional settings > Calibrate audio** in the launcher. Listen to the beat, press any key on each one 20 times, and press **Save**. The arrows then wait for what you actually hear. It does not change the game's rules or timing windows. Calibrate again if you change speakers or headphones. **Set to 0** turns it off.

### Adaptive aspect ratio

**Adaptive (fills the screen)** in **Aspect ratio** stretches the game to the whole window, or the whole screen in fullscreen, whatever its shape: 16:10 like many Macs, 21:9, or a window you resized. **Original (4:3)** keeps the shape of the arcade monitor and **Widescreen (16:9)** stretches it to 16:9. Adaptive is not part of the original game.

### CRT Filter

**Screen filter** lets you play as if on an arcade monitor. **CRT Filter** works with every aspect ratio. **CRT Filter (Bezel)** is only offered with **Widescreen (16:9)**: the game keeps its 4:3 shape inside a 16:9 bezel. Both have soft scanlines on the game's 480 lines, the fine grid of a tube and a little glow around bright things. The game is still drawn at your screen's resolution, so nothing gets blurry. They only change how it looks, not the game, and they are not part of the original game.

The bezel is `Data/crt/bezel.png`, next to the game; it is written there the first time you use **CRT Filter (Bezel)**. To use another one, replace that file with a PNG of any size whose middle is see-through: the game puts the picture in the see-through window, and the frame's shadow falls on its edges. If the file cannot be read, the game goes back to the one it carries. The web version uses `bezel.png` next to `piu.html`.

### AUTO PLAY

To follow the songs without a dance pad, turn on **AUTO PLAY (every arrow PERFECT)** in **Additional settings**. The machine steps every arrow on its exact time and every row is a Perfect; your own steps still light the pads but do not count. It works in every mode, with one or two players.

Songs played with AUTO PLAY count like any other: the score and the grade show them, and they can raise the CLEAR CONDITION counters of the [hidden songs](#hidden-songs). It is saved with the other settings, so remember to turn it off when you want to play for real. It is not part of the original game and does not change the demo.

### Anti screen burn

The original draws the life bar and the DEMO PLAY sign on every other frame, so they flicker 30 times a second (on a CRT they looked half bright). Shown for a long time, that flicker can leave marks on some modern screens. Turn on **Anti screen burn (no flicker)** in **Additional settings** and they stay on screen without flickering, at the brightness the flicker gives to the eye. It only changes how they look, not the game, and it is not part of the original game.

### 3D dancer opacity

If the 3D dancer of the Remix songs and its stage distract you from the arrows, lower **3D dancer opacity** in **Additional settings**. 100% draws them as usual and 0% leaves them black. It only changes how they look, not the game.

### Life and grades

The 2nd is stricter than the 1st: a Miss costs more points and more life. You clear the song if your life is still up and you missed no more than half of the rows. With the default setting, you cannot be cut off mid-song on Stage 1. From the stage set by STAGE BREAK onward, the game ends if your life stays at the minimum long enough. In Remix you can be cut off on any stage.

At the end you get a grade: **S, A, B, C, D or F**. An S requires 98% and no Bad or Miss. The announcer only speaks with two players: it says the better of the two grades, and nothing if that grade is an S.

### Quirks of the original

These come from the original game and are kept on purpose:

- **How soon you can enter danger depends on the song before.** The machine works out the row after which your life can run out right after loading the chart, but with the row counts of the chart played before it (the attract demo's too). After a long song, a short one may not let you enter danger at all; after a short one, danger can come early.
- **The Hidden Remix (Remix 7) feels off even when calibrated.** Its chart uses a single tempo and its grid drifts up to about 25 ms from the music. Being a chart with 4 rows per beat, its timing windows are also half as wide as usual (Perfect is about ±12 ms on NORMAL), so some arrows land Great however well you calibrate. The other charts with 4 rows per beat (the HARD charts of Final Audition, Koul, 아이야 and 꼭, and the Double charts of the last three) have the same narrow windows. It is the same on the arcade.

## Game modes

| Corner | Mode | Players | Stages |
|---|---|---|---|
| ↖ | Single, from the first songs | 1 or 2 | STAGE NUMBER (4) |
| ↗ | Single, starting further in | 1 or 2 | STAGE NUMBER (4) |
| ↙ | Double (1 player) or Battle (2 players) | 1 / 2 | 3 / BATTLE STAGE NUMBER (2) |
| ↘ | Remix | 1 or 2 | 2 |

- **Single.** Each stage offers 4 songs. The ↗ corner skips the first sets of songs and starts with harder ones.
- **Double.** One player uses both pads, with 10 panels on a centered field. An **S on the third stage** earns an extra stage.
- **Remix.** Long remixes with a 3D dancer on a stage whose lights follow the music.
- **Battle.** Both players dance the same steps, and a tug-of-war bar at the top moves toward whoever is doing better: each Perfect, Great, Good and Bad pulls it, and a combo pulls harder. Nobody fails mid-song. The bar carries over from one stage to the next. Battle chooses songs from a list of two CDs (see below), and only after its last stage does DANCE GRADE appear, with the totals of every stage and **WIN** or **LOSE**.

On the **list of two CDs** (Battle and Event), the upper corners choose a CD, and the lower corners move back or forward through the songs. Hold them to keep moving. You have 60 seconds.

### Hidden songs

Some songs only appear once you earn them, as on the original machine. Two depend on your previous song. The rest depend on two counters that the machine keeps between games: the two numbers next to **CLEAR CONDITION** in the service menu, which go up to 200. Selecting CLEAR CONDITION resets them.

**From your previous song**

- **Final Audition.** On stage 2 of the ↖ corner, it takes the place of Fighting Spirits (the fourth CD) if on stage 1 you played the third CD and got an S or A.
- **The seventh remix (`mix7`).** On stage 2 of Remix, the fourth CD only appears if you got an S on stage 1.

**From the counters**

The ↗ corner plays later stages of the SINGLE table. With the default STAGE NUMBER (4), its stages 1 to 4 are SINGLE's stages 4 to 7. With 5 they are stages 3 to 7, and with 3 they are 4, 5, and then 6 or 7 (7 if you played the third or fourth CD before).

| Counter | Goes up by 1 when you go on to the next stage after… | Unlocks, when it reaches… |
|---|---|---|
| First | clearing the **first** CD of SINGLE's stage 4 with B or better, in the ↗ corner (stage 1 by default) | **30:** the fourth CD of SINGLE's stage 5 (↗ stage 2 by default) and the first CD of Double's extra stage |
| Second | clearing the **fourth** CD of SINGLE's stage 5 with B or better, in the ↗ corner (stage 2 by default) | **20:** the fourth CD of SINGLE's stage 7 (↗ stage 4 by default) and the fourth CD of Double's extra stage |

The second counter can only start once the first one reaches 30, because it needs a CD that the first one unlocks. Double's extra stage is the fourth one, earned with an S on stage 3.

On the list of two CDs of Battle and the secret mode, the locked CDs of SINGLE's stages 5 and 7 stay hidden too, until the **first** counter reaches 30 and 20. The original machine checks the first counter for both. In Event mode every song is there.

**Unlocking them in the launcher**

To play them all without earning them, turn on **Unlock hidden songs** in the launcher's **Additional settings**. It does not change the counters the machine keeps, and they do not go up while it is on, so turning it off brings back the normal behavior.

Final Audition has its own option, **Final Audition (replaces Fighting Spirits)**. With it on, Final Audition is always on stage 2 of the ↖ corner, and Fighting Spirits is not on that stage.

### Event mode

Turn it on from the service menu: GAME OPTION, set GAME MODE to EVENT, then SAVE AND EXIT.

- Exiting the service menu adds **2 credits**, and in this mode they are **never spent**.
- There is no mode screen: you go straight to the list of two CDs, with the songs of every mode.
- It is **one song per game**. After the grade, it goes back to the start.
- With two players, both get the same steps.
- The EVENT sign replaces the credit counter.

### Free play

In COIN OPTION, raise COIN SETTING past 10 to reach **FREE PLAY**, then SAVE AND EXIT. Nobody needs a credit, and coins are not counted. As on the original machine, the INSERT COIN sign keeps blinking under FREE PLAY.

## Service menu

| Option | Values | Default |
|---|---|---|
| GAME MODE | Normal, Event | Normal |
| STAGE NUMBER | 3, 4 or 5 Stage | 4 Stage |
| BATTLE STAGE NUMBER | 1, 2 or 3 Stage | 2 Stage |
| LANGUAGE | Korea, English, China (the texts of the mode and music screens) | Korea |
| DIFFICULTY | Easy, Normal, Hard (the timing windows) | Normal |
| STAGE BREAK | 1 Stage up to STAGE NUMBER | 2 Stage |
| SHOW HELP | Off, On (the tutorial) | On |
| DEMO SOUND | Off, On | Off |
| COIN SETTING (in COIN OPTION) | Free play, or 1 to 10 coins per credit | 5 |

**DEFAULT SETTING** puts the game options back to their defaults; it does not touch the coins or the counters. **CLEAR CONDITION** resets the counters of the hidden songs. Use **SAVE AND EXIT** to save, or **EXIT** to leave without saving. Settings persist after closing the game. Credits are lost when the machine is turned off, as on the original.

The program on the disc also has a DEBUG option, a development aid that real cabinets do not show. It is left out and always off.

The original machine also lights the cabinet lamps in I/O TEST and during selection; that is not reproduced.

## Cheats

Enter them by stepping on the panels on the mode or music screen. The keys shown are the defaults. Each player has their own, and they last the whole game. Unlike the 1st, entering a code again does not remove it: only **Clear All** does. A new speed replaces the one before (they do not add up).

The panels also choose on those screens, so avoid stepping on the same corner twice in a row while you type a code: that confirms.

| Cheat | Sequence | P1 keys | P2 keys | Effect |
|---|---|---|---|---|
| Vanish | ● ● ↗ ↖ ● ↘ ↙ ● | `S S E Q S C Z S` | `K K O U K . M K` | Arrows fade out before reaching the top. |
| Mirror | ● ● ↙ ● ↗ ↘ ● ↖ | `S S Z S E C S Q` | `K K M K O . K U` | Mirrors the arrows. |
| Random | ● ↙ ● ↘ ● ↗ ● ↖ | `S Z S C S E S Q` | `K M K . K O K U` | Each arrow falls randomly within its half of the pad. |
| X2 | ● ● ↖ ● ● ● ↗ ● | `S S Q S S S E S` | `K K U K K K O K` | Doubles the speed. |
| X4 | ● ● ↘ ● ● ↖ ● ● | `S S C S S Q S S` | `K K . K K U K K` | Quadruples the speed. |
| X8 | ● ● ↙ ● ↘ ● ● ● | `S S Z S C S S S` | `K K M K . K K K` | Multiplies the speed by 8. |
| Copy | ● ● ↖ ↗ ↖ ↗ ● ● | `S S Q E Q E S S` | `K K U O U O K K` | With two players, P2 gets P1's arrows. |
| Reverse Copy | ● ● ↗ ↖ ↗ ↖ ● ● | `S S E Q E Q S S` | `K K O U O U K K` | With two players, P2 gets P1's arrows inverted. |
| Hidden arrows | ↖ ↗ ● ↖ ↗ ● ↖ ↗ | `Q E S Q E S Q E` | `U O K U O K U O` | Only the first row of arrows of the song is shown. The rest are invisible, but they still count. |
| Turn | ↙ ↘ ● ↖ ↘ ↙ ● ↗ | `Z C S Q C Z S E` | `M . K U . M K O` | Double and Remix Double only: every arrow also appears turned 180°, from one pad to the other. The original arrows stay. |
| Clear All | ● ● ● ● ● ● ● ● | `S S S S S S S S` | `K K K K K K K K` | Removes all of that player's cheats (and turns Remix Double back into Remix). |

Two more codes open hidden modes:

| Mode | Sequence | P1 keys | P2 keys | Where |
|---|---|---|---|---|
| Secret mode | ↗ ● ↙ ↗ ↖ ● ↘ ↖ | `E S Z E Q S C Q` | `O K M O U K . U` | On the mode screen, before confirming. You choose among the Single songs on a list of two CDs. |
| Remix Double | ↙ ↖ ↙ ● ↗ ↘ ↗ ● | `Z Q Z S E C E S` | `M U M K O . O K` | On the Remix music screen, with one player. The remixes become Double charts. |

## Disclaimer

This is a fan project with no affiliation with Andamiro or the Pump It Up rights holders. Trademarks and game content belong to their respective owners. Only use files obtained from a legal backup of your own copy.

## Thanks

The setup screens use the [Inter](https://github.com/rsms/inter) typeface, under the [SIL Open Font License](assets/fonts/OFL-Inter.txt).

To the whole Pump It Up community: to everyone who has kept the machines alive, documented the game and kept dancing for more than 25 years. This is for you. We hope you enjoy it.
