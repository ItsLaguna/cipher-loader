# Cipher documentation

This document covers Cipher 0.7.4.

- [Overview](#overview)
- [Folders and files](#folders-and-files)
- [The window](#the-window)
- [Kinds of mods](#kinds-of-mods)
- [Conflicts and merging](#conflicts-and-merging)
- [Live textures](#live-textures)
- [Files in the game folder](#files-in-the-game-folder)
- [Infinite Heaven, IHHook and Zeta](#infinite-heaven-ihhook-and-zeta)
- [Coming from SnakeBite](#coming-from-snakebite)
- [Updates](#updates)
- [Settings](#settings)
- [Troubleshooting](#troubleshooting)
- [How it works](#how-it-works)
- [Source layout](#source-layout)

## Overview

**Design rules**

- **The game's archives are never written to.** Turning every mod off gives the original game back.
- **Mods stay as they are.** A `.mgsv` file is read where it is and never extracted into the archives.
- **Changes apply live where the game allows it.** Textures change right away. Everything else changes the next time the game loads the file.
- **If Cipher doesn't recognise the game, it does nothing.** The functions it needs are found by their bytes, not by fixed addresses. If one is missing, the log says so and the game runs unmodded.

## Folders and files

Everything is in a `cipher` folder next to `mgsvtpp.exe`:

| Path | What it is |
| --- | --- |
| `mods/` | Your mods: `.mgsv` files, or folders |
| `mods.cfg` | The list: order, what is on, folders, separators and given names |
| `settings.ini` | Settings |
| `cipher.log` | What happened since the game started |
| `gamefiles.cfg` | What Cipher has put in the game folder |
| `backup/` | Files that were in the game folder before a mod replaced them |
| `kept/` | Files from a mod that you or the game changed, such as settings |
| `old/` | Replaced files, emptied when the game starts |
| `incoming/` | Mods being added. Usually not there |
| `imgui.ini` | Size and position of the window |

## The window

Open it with **F9**, or **Back + Start** on a controller. Both can be changed in Settings. With a controller, use the D-pad or left stick to move, A to press and B to go back.

### Mods tab

The top of the list has the highest priority. New mods are added at the top.

- **Move a mod** by dragging it onto another row. A line shows where it will go. Drop it on a folder to put it inside, or on the bar under the list to take it out.
- **Right-click** a mod, folder or separator for more: rename, move, add separators, and so on. A given name is only used in the list, the file keeps its own.
- **Folders** can hold other folders. With **Only one mod at a time**, turning on a mod in the folder turns the others in it off. This is good for different versions of the same thing.
- **Separators** are titles between mods. Click one to hide or show what is under it.

Select a mod to see its version, author, description, conflicts and files, and to open its Nexus Mods page. Links in the description can be clicked. **Recent activity** at the bottom shows what Cipher just did.

| Next to a mod | Meaning |
| --- | --- |
| (new) | Found since the last time |
| (update) | Nexus Mods has a newer version, see [Updates](#updates) |
| (N loaded) | Files of this mod the game has opened so far |
| (N overridden) | A mod higher in the list changes these files too, and wins |
| (applying...) | Textures are being swapped right now |
| (restart to apply) | The game still has the previous version of some files |
| (not running) | The game didn't load this mod's DLL. Hover over it to see why |
| (needs Infinite Heaven) | An add-on for Infinite Heaven, which is missing or off |
| (breaks Infinite Heaven) | Replaces some of Infinite Heaven's scripts |
| (incomplete) | Wants to replace the game's own files, which Cipher doesn't allow |
| (N failed) | These files couldn't be used, the reason is in the log |
| (not readable) | The file is damaged, or not a `.mgsv` mod |

A file shown as **[not needed yet]** is fine: the game just hasn't asked for it. For example, the animals of an outpost are only loaded near it.

## Kinds of mods

- **`.mgsv` files**, made for SnakeBite. They are used as they are.
- **Folders** with the same layout as the inside of a `.mgsv`, for example `cipher/mods/My mod/Assets/tpp/...`. This is handy while making a mod. Files for the game folder go in `GameDir`, and a `metadata.xml` can hold the name, version and author.

**`.zip` files** can be added as downloaded. Cipher takes the `.mgsv` out and deletes the `.zip`. This only happens to the one in `cipher/mods`: a file you add from somewhere else is copied first, and the original stays where it is. If there is more than one mod in a `.zip`, new ones start turned off so you can pick. `.7z` and `.rar` files have to be extracted first.

### Updating a mod

Add the new version like any other mod. If it has the same file name, or it is the same mod (by name and author) with a higher version number, it replaces the old one and keeps its place, folder, given name, and whether it is on. Otherwise it is added as another mod, and you can delete the old file yourself.

The old file goes to `cipher/old` until the next start.

## Conflicts and merging

When two mods change the same file, the one higher in the list wins.

Many of the game's files are inside packs (`.fpk` and `.fpkd`). There, Cipher looks at each file in the pack: it takes the game's own pack and puts in the files from every mod that changes it. Two mods only conflict when they change the same file inside it. The result is made in memory when the game opens the pack, usually within a few milliseconds.

Select a mod and look under **Conflicts** to see what it wins or loses, and against which mod. Cipher doesn't combine two versions of the same file, such as two edits of one script. One of them has to win.

## Live textures

Turning a texture mod on or off changes textures the game has already loaded, usually within a moment and without anything else on the screen changing. Cipher makes the new texture itself and has it shown wherever the game shows the old one, so it can also have another size.

A few textures can't be swapped this way. The game then loads them again, which takes about half a second. The picture is held still meanwhile, because it would show boxes. That can be turned off in Settings, Advanced.

## Files in the game folder

Some mods need real files in the game folder: IHHook is a DLL, and Infinite Heaven and Zeta are partly made of scripts they open on their own. In a `.mgsv` these are under `GameDir`. Cipher puts them in place and keeps a list of them.

- A file that was already there goes to `backup/` and comes back when the mod is turned off.
- A file that was changed since (your settings, for example) is never deleted. It goes to `kept/`, and comes back when the same version of the mod is turned on again.
- Files the mod makes itself, such as Infinite Heaven's saves, are left alone.
- DLLs are put in or taken out at once, but only count from the next start. Other files are taken out at the next start, as the game may still be using them.
- The game's executables, archives and Steam files, and anything outside the game folder, are refused.

## Infinite Heaven, IHHook and Zeta

1. Add **IHHook** and **Infinite Heaven**, and **Zeta** if you want it.
2. Restart the game.

Infinite Heaven looks in `snakebite.xml` to find out what is installed. Cipher writes that file for it.

In Zeta, open **Zeta Menu, Mod Management, Cipher**. Each mod has:

- **Active:** turns it on or off in Cipher.
- **Move up / Move down:** changes its place in Cipher's list.

Zeta's own load order doesn't apply to these mods, Cipher's list does. If you turn a mod on or off in Cipher's window, Zeta shows the new state when you open that mod.

A mod that replaces Infinite Heaven's scripts is marked **(breaks Infinite Heaven)**. Move Infinite Heaven above it, or turn one of them off.

## Coming from SnakeBite

SnakeBite installs mods by changing the game's archives, so uninstall them there first, or restore the game's files. The same `.mgsv` files can then go in `cipher/mods`. To be sure the files are clean, use **Verify integrity of game files** in Steam.

If `snakebite.xml` still lists mods, Cipher leaves it alone and says so in the activity list. Once the archives are clean, delete that file and start the game again, or Infinite Heaven will get the wrong list.

Don't use both at the same time.

## Updates

Settings, Updates looks for new versions. Nothing is asked unless you press **Check now**, or turn on **Check for updates when the game starts**, which is off by default.

**Cipher** is checked on this repository's releases. **Update Cipher** downloads the new `msacm32.dll`, checks it against the release's checksum and puts it in place. It is used from the next start.

**Mods** are checked on Nexus Mods, by comparing the version in the mod's file with the one on its page. Mods with a newer version are listed with these buttons:

- **Open page:** opens the mod's page in your browser. **Copy link** is there in case that doesn't work.
- **Ignore:** hides it until there is a version after that one. Some authors forget to change the version inside the file, so an updated mod can still look old.
- **Change page:** for when it's the wrong mod. Some files name the page of another mod. Hover over the mod's name to see which page Cipher is looking at.

**When it says there is an update, but you have the latest:** Nexus Mods has one version for the whole page, while a page can have several files, and some carry another number inside. Download the `.zip` again and add it, even if you already have the mod. Cipher then remembers that what you have is what the page has now, and only tells you when the page gets a newer version. For a mod you don't have yet, this works with files downloaded in the last two days. You can also press **Ignore**.

Cipher doesn't download mods itself. Nexus Mods only allows that for apps they have approved, and mostly for Premium members. Download the new version on the page and add the `.zip`, see [Updating a mod](#updating-a-mod).

A mod that doesn't say where it comes from can't be checked until you set its page. They are listed with a **Set page** button. For mods added from a `.zip` as downloaded, Cipher takes the right page from its name. You can also do this in the Mods tab: select the mod and press **Set Nexus Mods page**, or **Change** if it has one.

**What is sent:** the numbers of the mods' pages go to Nexus Mods, with Cipher's name and version. No account, key or anything else about you or your game is needed or sent.

## Settings

| Section | Option | What it does |
| --- | --- | --- |
| Updates | Check for updates when the game starts | See [Updates](#updates) |
| Appearance | Theme, Font, Size, Background opacity, Corner rounding, Custom accent colour | How the window looks |
| Controls | Open/close key | F9 by default. Press the button, then a key |
| Controls | Controller shortcut | Press Change, hold two or more buttons, then let go |
| Controls | Block game input while open | Keyboard, mouse and controller reach only Cipher |
| Controls | Controller always controls the game | The controller keeps working in the game while the window is open |
| Behaviour | Enable new mods automatically | Whether a new mod starts turned on |
| Behaviour | Show startup popup | The message when the game starts, and for how long |
| Behaviour | Show recent activity | The panel at the bottom of the Mods tab |
| Behaviour | Detailed file logging | Writes every file the game asks for to the log, which gets much bigger |
| Advanced | Swap loaded textures right away | Live textures. Turn it off if the game crashes when you change mods |
| Advanced | Hold the picture still while they load | See [Live textures](#live-textures) |

**Restart game** closes the game and starts it again. Progress since your last save is lost. **Reset to defaults** keeps your mods and the open/close key.

## Troubleshooting

**F9 does nothing, and there is no `cipher` folder.** The game didn't load Cipher. Check that `msacm32.dll` is next to `mgsvtpp.exe`, and on Linux that the launch options are set.

**The log says "this exe does not match".** This version of the game isn't supported, and Cipher has changed nothing. Please open an issue with the log.

**IHHook is marked (not running).** Restart the game first. If that doesn't help on Linux, change the launch options to `WINEDLLOVERRIDES="msacm32,dinput8=n,b" %command%`.

**A mod is on, but nothing changed.** Look at its files: **[loaded]** means the game has them. If it says **(restart to apply)**, restart the game.

**The game crashes when changing mods.** Turn off **Swap loaded textures right away** in Settings, Advanced.

**Reporting a problem.** Include `cipher/cipher.log`. With Infinite Heaven, also `mod/ih_log.txt` and `ihhook_log.txt`. The logs start over each time the game starts, so copy them before starting it again.

## How it works

`msacm32.dll` is a Windows audio library the game loads at start. Cipher takes its place, passes the audio calls on to the real one, and starts with the game.

```mermaid
flowchart TD
    A[Game asks for a file] --> B{Changed by a mod that is on?}
    B -- no --> C[The game's own file]
    B -- yes --> D{Is it a pack?}
    D -- no --> E[File from the highest mod in the list]
    D -- yes --> F["The game's pack, with the files<br/>of every mod put in, made in memory"]
```

The game looks files up by a 64-bit hash of their path. Cipher works out the same hashes for the files in your mods and answers those requests from memory. The game never knows the difference.

The window is drawn with Dear ImGui on the game's Direct3D 11. No code of the graphics library is changed, only entries in its function tables, as the game checks for that.

IHHook changes some of the same functions. The two are made to work side by side, whichever comes first.

## Source layout

| File | What it holds |
| --- | --- |
| `cipher.cpp` | Start-up, answering the game's file requests, restarting |
| `scan.h` | Finding the game's functions by their bytes |
| `mods.cpp` | The mod list, reading `.mgsv` files, the index of what mods change |
| `fpk.c` | Reading and merging packs |
| `gamedir.cpp` | Files in the game folder, `snakebite.xml`, conflicts, Zeta's menu |
| `updates.cpp` | Looking for new versions of Cipher and the mods |
| `live.cpp` | Swapping textures the game has loaded |
| `ftex.c` | Reading the game's textures |
| `overlay.cpp` | The window |
| `input.cpp` | Keeping input from the game while the window is open |
| `settings.cpp`, `log.cpp` | `settings.ini`, the log and the activity list |
| `forward.c`, `msacm32.def` | Passing audio calls on to the real DLL |
