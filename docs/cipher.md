# Cipher documentation

This document covers Cipher 0.22.0.

- [Overview](#overview)
- [Folders and files](#folders-and-files)
- [The window](#the-window)
- [Kinds of mods](#kinds-of-mods)
- [Conflicts and merging](#conflicts-and-merging)
- [What changes while you play](#what-changes-while-you-play)
- [Scripts through Infinite Heaven](#scripts-through-infinite-heaven)
- [Infinite Heaven's options](#infinite-heavens-options)
- [Looks](#tweaks)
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
- **Changes apply live where the game allows it.** See [What changes while you play](#what-changes-while-you-play).
- **If Cipher doesn't recognise the game, it does nothing.** The functions it needs are found by their bytes, not by fixed addresses. If one is missing, the log says so and the game runs unmodded.

## Folders and files

Everything is in a `cipher` folder next to `mgsvtpp.exe`:

| Path | What it is |
| --- | --- |
| `mods/` | Your mods: `.mgsv` files, or folders |
| `mods.cfg` | The list: order, what is on, folders, separators and given names |
| `settings.ini` | Settings |
| `settings_before_reset.ini` | Your settings from before you last reset them |
| `cipher.log` | What happened since the game started |
| `gamefiles.cfg` | What Cipher has put in the game folder |
| `backup/` | Files that were in the game folder before a mod replaced them |
| `leftover/` | Side ops of removed mods, whose files are gone |
| `side_ops.txt` | How far you got with side ops whose mod is off |
| `backups/` | [Backups](#backups) of the mod list |
| `kept/` | Files from a mod that you or the game changed, such as settings |
| `old/` | Replaced files and deleted `.mgsv` mods, emptied when the game starts |
| `deleted/` | Mod folders you deleted in the window. Cipher never empties it |
| `live/`, `live.txt`, `live_ok.txt`, `live_side.txt`, `live_busy.txt` | Scripts being handed to Infinite Heaven, see [Scripts through Infinite Heaven](#scripts-through-infinite-heaven) |
| `ih_ask.txt`, `ih_say.txt` | Cipher and Infinite Heaven talking about its options, see [Infinite Heaven's options](#infinite-heavens-options) |
| `gear.tmp` | Only there while your avatar's gear is loading |
| `ih_restore.txt` | Infinite Heaven's settings from a backup, on their way back |
| `look.tmp` | Only there while a look is loading, see [Looks](#tweaks) |
| `incoming/` | Mods being added. Usually not there |
| `fonts/` | Fonts that you added for the window |
| `settings_restored.ini` | Cipher's settings from a backup, until the next start |
| `imgui.ini` | Size and position of the window |

## The window

Open it with **F9**, or **Back + Start** on a controller. Both can be changed in Settings. With a controller, use the D-pad or left stick to move, **A** to press and **B** to go back (Cross and Circle on a PlayStation controller). **L1** and **R1** change tabs. In the Mods tab, **right** goes from the list to the details of the selected mod and **left** goes back.

**Back to the game without closing the window:** click in the game, or press **L3 + R3** on the controller. The window loses its highlight, stays where it is, and all input goes to the game. Press **L3 + R3** again, or **F9**, to use the window again. The end of the row of tabs shows what to press.

### Mods tab

The top of the list has the highest priority. New mods are added at the top. With **The bottom of the list wins** in the settings it is the other way around, and new mods are added at the bottom.

- **Search** by name, file name or author with the box above the list.
- **Move a mod** by dragging it onto another row. A line shows where it will go. Drop it on a folder to put it inside, or on the bar under the list to take it out.
- **Move with a controller** by holding **A** (Cross) on a mod, separator or folder and pressing up or down. Let go to leave it there, or press **B** (Circle) while still holding to put it back. A mod goes into the open folders it meets and out again at the other end. A separator takes everything under it along, and a folder stays in the folder it is in.
- **Select several** by holding Ctrl or Shift while clicking, then drag one of them to move them all.
- **Right-click** a mod, folder or separator for more: rename, move, add separators, and so on. A given name is only used in the list, the file keeps its own.
- **Folders** can hold other folders. With **Only one mod at a time**, turning on a mod in the folder turns the others in it off. This is good for different versions of the same thing.
- **Separators** are titles between mods. Click one to hide or show what is under it. Moving a separator moves the mods under it too.
- **Always win** (right-click) puts a mod before all others when they change the same files, wherever it is in the list.
- **Delete mod...** (right-click) asks first. A `.mgsv` file is removed for good at the next start of the game. A folder goes to `cipher/deleted` instead, as it may hold your own work. Folders that are links to another place are not deleted.

Select a mod to see its version, author, description, conflicts and files, and to open its Nexus Mods page. Links in the description can be clicked. **Recent activity** at the bottom shows what Cipher just did.

| Next to a mod | Meaning |
| --- | --- |
| (new) | Found since the last time |
| (update) | Nexus Mods has a newer version, see [Updates](#updates) |
| (N loaded) | Files of this mod the game has opened so far |
| (N overridden) | A mod higher in the list changes these files too, and wins |
| (always wins) | Set to win every conflict, wherever it is in the list |
| (applying...) | Files are being swapped right now, or Infinite Heaven is about to take a script over |
| (next area) | Changes when you go to another area or back to the Aerial Command Center (ACC) |
| (restart to apply) | The game reads some of these files only when it starts, and still has the previous version |
| (through Infinite Heaven) | Infinite Heaven runs this mod's script, see [below](#scripts-through-infinite-heaven) |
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

### Backups

**Backups** under the list saves how it is now and brings it back later.

- **List only** saves the order, folders, separators, given names, which mods are on and off, and Infinite Heaven's settings. It is a tiny `.cipherlist` file, good for switching between setups.
- **With mods** saves the same and all mod files in one `.zip`, good for moving to another computer or installing the game again. It is as big as your mods.

With **Only the mods that are on**, the mods that are turned off are left out of either kind.

**Restore** asks what you want back:

- **Everything:** the list as it was. If the backup has the mods, those that are missing are put back too. Mods you still have stay as they are, also when they are a newer version.
- **Only turn mods on and off:** your list keeps its order and folders.

Mods that are not in the backup are turned off, and never deleted. If the backup has mods that you don't, their names are shown under Recent activity. The list from before, with Infinite Heaven's settings, is always kept as **Before the last restore**.

**Infinite Heaven's settings too** also puts its options back to how they were in the backup, without a restart. If Infinite Heaven isn't running, they come back the next time it does, in a mission or the Aerial Command Center. Options of its add-ons that aren't loaded yet follow after a restart.

To use a backup from somewhere else, drop it onto the game window or use **Add mods**. Backups are files in `cipher/backups`. 

**Cipher's settings too** also brings back Cipher's own settings, such as your avatar, its presets and how the window looks. They come back the next time the game starts, and those from before are kept in `settings_before_reset.ini`. Backups from before 0.23.1 don't have them.

### Updating a mod

Add the new version like any other mod. If it has the same file name, or it is the same mod (by name and author) with a higher version number, it replaces the old one and keeps its place, folder, given name, and whether it is on. Otherwise it is added as another mod, and you can delete the old file yourself.

The old file goes to `cipher/old` until the next start.

## Conflicts and merging

When two mods change the same file, the one higher in the list wins. A mod set to **Always win** goes before all others.

Many of the game's files are inside packs (`.fpk` and `.fpkd`). There, Cipher looks at each file in the pack: it takes the game's own pack and puts in the files from every mod that changes it. Two mods only conflict when they change the same file inside it. The result is made in memory when the game opens the pack, usually within a few milliseconds.

Select a mod and look under **Conflicts** to see what it wins or loses, and against which mod. Cipher doesn't combine two versions of the same file, such as two edits of one script. One of them has to win. The exception is mods that replace the same start-up scripts as Infinite Heaven, see [Scripts through Infinite Heaven](#scripts-through-infinite-heaven).

## What changes while you play

| What | When it changes |
| --- | --- |
| Textures | Right away |
| Your character's model | Right away: the character is loaded again, as when changing clothes |
| Infinite Heaven add-ons, Zeta mods, camera and staff mods | Within a few seconds, with Infinite Heaven on |
| Other models, sounds, missions and so on | The next time the game loads them, usually in another area |
| DLLs, and scripts the game only reads at the start | After a restart |

At the title screen, while loading and in some menus, changes wait until you are playing.

### Textures

Turning a texture mod on or off changes textures the game has already loaded, usually within a moment and without anything else on the screen changing. Cipher makes the new texture itself and has it shown wherever the game shows the old one, so it can also have another size.

A few textures can't be swapped this way. The game then loads them again, which takes about half a second. The picture is held still meanwhile, because it would show boxes. That can be turned off in Settings, Advanced.

### Your character's model

When a mod for the outfit you wear is turned on or off, Cipher asks the game to load your character again. It disappears for a moment and comes back with the change. This only happens when the change touches what you are wearing. It can be turned off in Settings, Advanced, and the model then changes the next time you change outfit.

## Scripts through Infinite Heaven

The game reads most scripts once, when it starts. Infinite Heaven can load its own while the game runs, so when it is on, Cipher uses it to pass on what you change. These mods need no restart:

- **Infinite Heaven add-ons** (modules in `mod/modules`). Turning one off also stops it. An add-on that has its own menu still needs a restart, because Infinite Heaven builds its menus at the start.
- **Side ops** (in `mod/quests`). They are added and taken out while you are in the Aerial Command Center, with the iDroid closed, and until then the mod says **(changes in the ACC)**. What you completed is kept in `side_ops.txt` while the mod is off. The game only reads their names when it starts, so Cipher adds the names of mods that are off as well. For a mod you add while playing, they show after a restart.
- **Zeta mods.** Cipher asks Zeta to read its mods again. What Zeta only reads at the start still needs a restart.
- **Mods that replace `Tpp.lua` or `TppMain.lua` to add a script of their own**, such as camera mods. Infinite Heaven replaces the same two files, so with SnakeBite you had to choose. Cipher keeps Infinite Heaven's files, finds the script the mod adds, and has Infinite Heaven run it. The mod is marked **(through Infinite Heaven)**.
- **Mods that change `MbmCommonSetting.lua`**, the tables for Mother Base staff, such as S++ Soldiers. Turning it on enters the mod's tables, turning it off enters the game's own again. Only soldiers that appear afterwards are affected, not those already on the map or on your staff.

### How it is done

Cipher adds a small add-on of its own, `mod/modules/CipherLive.lua`, and takes it out again when Infinite Heaven is off.

1. When you change something, Cipher writes the scripts to `cipher/live/` and the list of what should be on to `cipher/live.txt`.
2. The add-on looks at that list once a second. Once the game is done loading, it loads what is new and drops what is gone.
3. It answers in `cipher/live_ok.txt`, and the mod's tag goes away.

Staff tables are tried out first, without reaching the game. If the script has an error, or does anything besides filling in those tables, it isn't used live and the mod asks for a restart.

**If the game closes while a script is being loaded,** `live_busy.txt` is left behind. Cipher then doesn't change scripts live until the start after that, so a broken script can't stop the game from starting again and again.

## Infinite Heaven's options

With Infinite Heaven on, the **Infinite Heaven** tab shows its whole menu, including the options of its add-ons. Anything you change is applied and saved by Infinite Heaven itself, as if you had used its own menu, which keeps working as well.

- Its menus are different during missions, in the Aerial Command Center (ACC), in cutscenes and on the title screen. The tab shows the ones for where you are, and changes by itself.
- **Search options** looks in the names and the help of all of them.
- Hover over an option for its help and default. Options that you changed are in another colour and have a **Default** button.
- Right-click a menu to put the options in it back to their defaults.
- **Use** next to an option does what it says with the setting shown. Other actions, such as **Warp to latest marker**, are buttons.
- Hold Ctrl and click a slider to type a number.

**The free camera** is in **Cam - AroundCam - FreeCam**: set **AroundCam mode** to Free cam. To move it, turn on **Adjust-cam [Mode]** and go [back to the game](#the-window).

While the game loads there is nothing to show, and it isn't available online.

How it works: Infinite Heaven's scripts run inside the game, so Cipher asks the add-on it puts in (see [How it is done](#how-it-is-done)) through `cipher/ih_ask.txt`, and it answers in `cipher/ih_say.txt`. This only happens while the tab is shown.

## Tweaks

The **Tweaks** tab changes things in the game right away. None of it needs Infinite Heaven, except for [completed side ops](#completed-side-ops).

### Look

Shows another outfit on your character while the one you selected in the game stays selected. Menus and your save go by the selected one. Mods for the outfit you pick show up too.

- There is one look for Snake, one for male soldiers and one for female soldiers.
- If the outfit comes in several camos, you can choose which one to show. **Automatic** takes the camo you wear if the outfit has it, otherwise Olive Drab.
- **Effects of the outfit** makes a look count as worn: running speed, damage and healing, how well its camo hides you, Raiden's way to run, the knockdown of Raiden and the Cyborg Ninja, and their sounds. That goes both ways: with the Battle Dress selected and fatigues as the look, you are not protected. A look has the grade of the outfit you selected, or the first one. The items of the Parasite Suit still need the real suit. Turn it off to have looks just for show. Skull Face has no effects of his own, and in online missions the selected outfit always counts.
- **Play as** changes who you are, not just what you look like:
  - **The one you selected** is who you pick when you prepare a mission. Choose this to play as one of your soldiers.
  - **Snake** is always Snake, whoever you picked there.
  - **Your avatar** has the face you made at the start of the game.
  - **Ocelot** and **Quiet** are the ones from FOBs, with their own voice. The looks below don't show on them, except Quiet's own three outfits, which have a line of their own while you play as her. Ocelot uses the TORNADO-6 with both hands, like in FOBs.
  - It changes right away, also in the Aerial Command Center. If the game ever closes while it loads with Ocelot or Quiet, they come in a moment after loading from then on, until you choose them again.
  - While you prepare a mission, in online missions, and where the story decides who you are, you are who you selected in the game.
- Outfits the game doesn't let you wear are there as well: the hospital patient and Skull Face. Ocelot and Quiet are under **Play as**, and Quiet has three more outfits there: from the hospital, Gray XOF and Sniper Wolf. Where a model lacks the points that weapons and gear hang from, Cipher adds them from an outfit that has them.
- For Skull Face and Quiet's three outfits the game has no version for the player, so Cipher makes one in memory, from the files of the characters in the game. **Hat** next to Skull Face takes his hat off or puts it back on. If he doesn't load, Cipher tries him without the hat, and then with a stiff coat (`skull_moves = 0` in the settings file). These models are sorted into body, arms and head as well, because the game hides parts of you in first person, behind binoculars and with the iDroid.

**Good to know**

- Some looks have their own left arm. The bionic arm's gadgets are off while you wear one. If the bionic arm is out when you pick it, put it away first.
- Looks with their own head show in the Aerial Command Center (ACC) too. Your avatar is there with you and borrows its body from the same files, so it wears the same look. If it ever doesn't load, Cipher goes back to your selected outfit there until the next mission.
- If a look doesn't load, Cipher goes back to the selected outfit by itself. If the game closes while a look is loading, that look is off at the next start.

#### Weapons you carry

Hides the weapon on your back, the one on your hip, or both. You still carry them. They show while you aim, shoot or reload with them.

With **Hide them the moment you stop aiming** on, which is the default, they disappear out of your hands as soon as you let go. Turn it off to have them stay until they are put away.

### Customization

#### Avatar

For your own avatar. Snake never wears any of it. Everything is read from the copy of Metal Gear Online in your game folder (`mgo`), and nothing is copied or written. What you change shows while you play, after your character is loaded again for a moment.

- **Customize your avatar** turns all of it on or off, face, voice and gear. While it is off, your avatar is the way the game has him, and so is the game's own avatar editor. What you picked is kept.
- **Presets** keep the whole avatar: face, shape, hair, voice, clothes and their colors. There are four for each body.
- **Body** is male or female. Each keeps its own last clothes, colors and voice. Without the gear, a woman wears the uniforms of the female soldiers.
- **Voice** is one of the eight of Metal Gear Online. It is used in close combat, when you are hurt and so on, and for the [radio lines](#radio).
- **Face** is your own or one of Metal Gear Online's 28. A woman has 28 of her own, and four haircuts.
- **Details of the face** has hair, hair color, skin, eyes, eyebrows, beard, scars and paint.
- **Shape of the face** has sliders for each part of it. A change shows when you let go of the slider. The small ones are easiest to see up close.

**In the game** the same is in the iDroid under Mother Base, Customize, Avatar, in the helicopter. It first asks for him or her, and then has the face, voice, gear, gestures and presets. **Rename** (X, Square or C) there changes the name that you gave yourself in the prologue. Under Gear, the piece under the cursor is tried on, and OK equips it. **LB / RB** (**Q / E**) go to the next kind of gear, and **X** (**C**) opens the colors of a piece that has some. Without **Use This Avatar**, everything is as it was before.

**Gear** is the outfit, headgear, eyewear and vest, with the colors and patterns each one has.

- As in Metal Gear Online, many pieces belong to one of three classes. An outfit, a vest and headgear go together if they share an icon. Pieces without one go with all classes, but some outfits only take some of the headgear, and those with **no vests** are complete. Masks that belong to a suit are only worn with that suit.
- Grey pieces don't go with what you have picked now. You can still pick one, and it shows as soon as it fits.
- **Bypass limitations** (experimental) lets you wear everything with everything. Pieces that were not made for each other can clip into each other or look wrong, above all while you move.
- The outfits have their own left arm, so the bionic arm's gadgets are off while you wear one. With **Outfit** on None you keep your own.
- If your avatar doesn't load with something, Cipher turns the gear off by itself.
- It can't be changed while you prepare a mission, but **Disable Customization** in the lists of uniforms and headgear (Y, Triangle or V) takes the gear off, and your avatar wears what you select there. Body, face and voice stay. The game has no scarf for women, so the fatigues with one are left out for her.

#### Gestures

The gestures of Metal Gear Online, for the character you play as. Turn them on and pick Neutral and the 8 around it. Their animations load together with every mission, so they work right away.

- Press **L3 + Y** (Triangle), or **Alt** on the keyboard, to start with **Neutral**, as in Metal Gear Online. Without a Neutral, it is the first of the others. **Change** and **Key** set others. A single button has to be held for a moment.
- You stay in place and hold the gesture until you press the same again or **B** (Circle), or **A** (Cross) if B is among the buttons that start it. On the keyboard it is the same key or the right mouse button.
- **Show the wheel** opens a wheel instead: keep a button held, choose with the right stick and let go, or hold the key and choose with the mouse. Letting go in the middle is Neutral. **B** or the right mouse button cancels. If you choose another one than Neutral, that one stays until you move the left stick.
- On the keyboard, **W A S D** are the left stick, **Q** is LB, the left mouse button is RT and **Shift** is LT.
- While you hold one, push the **left stick** to move to the gesture that is on your wheel in that direction. The poses are mixed by where the stick is, so half a push is halfway there, and turning the stick makes a dance. An empty place on the wheel is skipped. Let go to return to the one you chose. Opening the wheel again chooses another one.
- The **mirrored** ones have left and right swapped, for example to have Roll dance, side go to both sides. Metal Gear Online has the same 14. Cipher makes them from the others.
- **LB** mirrors the gesture you hold, and again to go back. The dances are left out, they have their own mirrored ones.
- **RT** with the left stick plays a note, one of eight around the stick. **LT** is for the higher ones. With the drums, the note decides which one is hit. **X** (Square), or **E** on the keyboard, goes to the next sound: melody, guitar, bass, drums or none. **Sound** in Cipher sets the same, and how loud it is. Cipher makes the tones itself, and only you hear them.
- No weapon comes out while you hold a gesture.
- It opens while you stand or crouch, not while you aim, ride, carry someone or do something else, and not in the Aerial Command Center or online missions. 
- The animations are read from the copy of Metal Gear Online in your game folder (`mgo`). Nothing is copied or written. With Infinite Heaven on, its copy of them is used. That is also where they come from if Metal Gear Online doesn't have them, even with Infinite Heaven turned off.

#### Radio

The radio lines of Metal Gear Online, for your avatar, Snake and Ocelot. Turn on **Radio of Metal Gear Online** and pick the 8 that are in the menu. Quiet and the soldiers don't have them.

- Hold **LB** for the game's command menu, and press **RB** to change between the commands and the lines. It remembers which one you used last. Choose with the right stick and let go of LB. Knock and the sonar are on both.
- **Y** (Triangle) changes between calm and loud.
- Your avatar uses the voice you picked for it. Snake and Ocelot have their own. Each voice has its own texts, in the language of your game.
- What you say is shown at the top right for a few seconds, for you only.
- After you turn it on, the lines come with the next mission or area you go to.
- It needs a controller. The sounds, the texts and the layout are read from the copy of Metal Gear Online in your game folder (`mgo`). Nothing is copied or written.

**Say a line for markers** is for the Int-Scope: when you place a marker with it, your character says a line. **X** (Square), or **B** on the keyboard, in the Int-Scope changes between enemy, attack, defend and no line, and the first three have a line of their own. The one that is on shows below **Change Function**. It is on while the radio is. **Markers in their color** gives the markers in the world the color and the sign of their kind, as in Metal Gear Online. Those that you place on the map, and those with no line, keep the game's look.

**Preset texts** are the text messages of Metal Gear Online, on its own screen. They are off until you turn them on, and need the radio to be on.

- With the radio lines open (LB, then RB), press **X**. You can let go of LB then.
- **D-pad** and **A** choose a category and send a text. **B** goes back, **X** closes the screen.
- **Y** changes between team and all, which only changes the colors here. **R3** shows the older messages.
- A message is shown below, and at the top right for a few seconds, with your Steam name and Metal Gear Online's sound for it. Nobody else gets it. The sound comes with the radio lines, so right after you turn the radio on you hear another one until the next mission or area.

### Camera

#### FOV and distance

- **FOV** is how much the camera sees. Higher values show more around you, lower ones are closer.
- **Distance** is how far the camera is from you, compared to what the game uses. 100% is normal. The field of view stays the same, and walls still move the camera closer.

Both have one slider for **walking around**, which also counts behind cover and in close combat, and one for **aiming** over the shoulder. Scopes and cutscenes keep their own. A higher FOV makes your character look smaller, a lower distance makes up for that. If Infinite Heaven's player FOV hook is on too, Cipher's sliders win once you move them.

#### No-clip camera

Leaves your character and flies anywhere, through walls and everything else. Tick **Turn on**, go back to the game, and press **R3 + Y** (Triangle) or **F8**. The same buttons or key bring you back. Both can be changed.

| | Controller | Keyboard and mouse |
| --- | --- | --- |
| Fly | Left stick | W A S D |
| Look | Right stick | Mouse |
| Up, down | RT, LT | E, Q (or Space, Ctrl) |
| Slow, fast | LB, RB | Alt, Shift |
| Change the speed | D-pad up, down | Mouse wheel |
| Back to your character | B (Circle) | F8 |

- While it flies, the game gets no input. Your character stays where it is, and the game goes on: enemies can still find you.
- **Hide the HUD** turns off weapons, markers, notifications and the rest of what is on screen while it flies.
- The game only loads what is around your character, so places far away from it are less detailed.
- It stops by itself when a cutscene or a loading screen starts, and is off in online missions.

### World

#### Time and weather

- **Time** moves the clock to any time of day. Guards change shifts and the light changes with it.
- **Speed of time** goes from stopped to 20 times as fast. Only the clock changes, not the game itself.
- **Weather** keeps the weather you pick. **Automatic** gives it back to the game. With **Foggy** you can also set how dense the fog is, and its type.

These last until you close the game. A mission can still change the weather for something of its own, pick yours again afterwards if you want it back. They wait while the game is loading or in a cutscene, and are off in online missions. The speed of time is only for missions, not the Aerial Command Center.

#### Completed side ops

Lists the side ops you have done, with the numbers they have in the iDroid. **Reset** makes one count as not completed, so the game offers it again as new. What you got for it stays yours.

- Infinite Heaven has no such option, this is Cipher's own. It does need Infinite Heaven to be on, because Cipher gets to the game's side ops through it.
- It works in the Aerial Command Center, with the iDroid closed. The change is saved the next time the game saves.
- The game's one-time side ops aren't listed, because its story checks whether they are done.

#### Gadgets

Three gadgets of Metal Gear Online, as support weapons. You have them from the start and they cost nothing: choose them before a mission, or have them dropped with supplies. The buttons here drop some in front of you while you play a mission.

- **E. Locator:** throw it. From the moment it lies on the ground, it marks every enemy that stays within 10 meters of it, for 8 seconds.
- **Fulton trap:** place it. The first enemy who comes within 3.5 meters is taken by Fulton. One who sleeps is taken once he wakes up.
- **Plushie:** place it where guards can see it. Those who do walk up to it and stare at it for 20 to 30 seconds, then they shoot it. If something else calls them away, it is gone as well.

Their models, pictures, effects and sounds come from your copy of Metal Gear Online. Without it they work too, but look like a stun grenade and mines. They can't be taken to FOB missions.

## Files in the game folder

Some mods need real files in the game folder: IHHook is a DLL, and Infinite Heaven and Zeta are partly made of scripts they open on their own. In a `.mgsv` these are under `GameDir`. Cipher puts them in place and keeps a list of them.

- A file that was already there goes to `backup/` and comes back when the mod is turned off.
- A file that was changed since (your settings, for example) is never deleted. It goes to `kept/`, and comes back when the same version of the mod is turned on again.
- Files the mod makes itself, such as Infinite Heaven's saves, are left alone.
- DLLs are put in or taken out at once, but only count from the next start. Other files are taken out at the next start, as the game may still be using them.
- Infinite Heaven offers every side op in `mod/quests`, even if the files it needs are gone, and the game can hang on those. When the game starts, Cipher moves the ones that no mod in its list put there to `leftover/`, and back again once their files are there. If you turn off a mod with side ops while playing, what they need stays available until the next start.
- The game's executables, archives and Steam files, and anything outside the game folder, are refused.

## Infinite Heaven, IHHook and Zeta

1. Add **IHHook** and **Infinite Heaven**, and **Zeta** if you want it.
2. Restart the game.

Infinite Heaven looks in `snakebite.xml` to find out what is installed. Cipher writes that file for it.

IHHook is not made for Metal Gear Online, but it is loaded there too, because both games share a folder, and can close it. When you go to Metal Gear Online from inside the game, Cipher moves IHHook's `dinput8.dll` out of the way for that moment, and back once Metal Gear Online has started. Nothing in Metal Gear Online is changed.

With Infinite Heaven on, many script mods can be changed while you play, see [Scripts through Infinite Heaven](#scripts-through-infinite-heaven).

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
| Appearance | Custom tick box colour, Custom slider colour, Custom field colour, Custom background colour | A colour of their own, each separate from the others. Fields are text boxes, dropdowns and the colour fields. All but the background go before the accent colour. The text goes by the theme, so choose the Light theme for a light background |
| Appearance | Add a font | Takes a `.ttf` or `.otf` file of yours, which is then in the list of fonts |
| Controls | Open/close key | F9 by default. Press the button, then a key |
| Controls | Controller shortcut | Press Change, hold two or more buttons, then let go |
| Controls | Switch to game and back | The controller shortcut for switching between the [game and the window](#the-window) while it stays open. L3 + R3 by default |
| Controls | Block game input while using Cipher | Keyboard, mouse and controller reach only Cipher while its window is highlighted |
| Behaviour | Enable new mods automatically | Whether a new mod starts turned on |
| Behaviour | The bottom of the list wins | Top = lowest priority, as in some other mod managers |
| Behaviour | Show startup popup | The message when the game starts, and for how long |
| Behaviour | Show file names in the list | The names of the files instead of the names of the mods |
| Behaviour | Lock the window | It can't be moved or resized. Otherwise it moves by its title bar |
| Behaviour | Show recent activity | The panel at the bottom of the Mods tab |
| Behaviour | Detailed file logging | Writes every file the game asks for to the log, which gets much bigger |
| Advanced | Change your character's model right away | See [Your character's model](#your-characters-model) |
| Advanced | Swap loaded textures right away | See [Textures](#textures). Turn it off if the game crashes when you change mods |
| Advanced | Hold the picture still while they load | See [Textures](#textures) |

**Restart game** closes the game and starts it again. Progress since your last save is lost. **Reset this tab** puts only the options of the Settings tab back, after asking. Your mods, Tweaks, Infinite Heaven's options and the open/close key stay as they are. A copy of your settings from before is kept as `settings_before_reset.ini`: with the game closed, rename it to `settings.ini` to have them back.

## Troubleshooting

**F9 does nothing, and there is no `cipher` folder.** The game didn't load Cipher. Check that `msacm32.dll` is next to `mgsvtpp.exe`, and on Linux that the launch options are set.

**Linux: I replaced `msacm32.dll`, but the old version still runs.** Updating from Cipher 0.10.2 or older named the file `MSACM32.dll`. Linux sees that as another file, and the game uses that one. Delete `MSACM32.dll` and keep the new `msacm32.dll`. From 0.10.3 on, Cipher does this by itself.

**The log says "this exe does not match".** This version of the game isn't supported, and Cipher has changed nothing. Please open an issue with the log.

**IHHook is marked (not running).** Restart the game first. If that doesn't help on Linux, change the launch options to `WINEDLLOVERRIDES="msacm32,dinput8=n,b" %command%`.

**A mod is on, but nothing changed.** Look at its files: **[loaded]** means the game has them. If it says **(restart to apply)**, restart the game.

**The window opens, but doesn't react.** Close it and open it again, which clears all input. If that doesn't help, send the log. Lines starting with `overlay:` say how the window was opened and whether the mouse had to be read directly.

**The game crashes when changing mods.** In Settings, Advanced, turn off **Swap loaded textures right away** and **Change your character's model right away**. The log says where the game crashed.

**The game crashes at the start since I changed my avatar.** Installing Cipher again keeps its settings, so it doesn't help. Open `cipher/settings.ini` with a text editor, change `customize = 1` to `customize = 0` and `avatar = 1` to `avatar = 0`, and save it. The first one turns off the avatar's customization, the second one stops playing as the avatar. Please report it with the log.

**Script mods ask for a restart although Infinite Heaven is on.** The game closed while a script was being loaded, so changing them live is off until the next start. If it happens again with the same mod, leave that one off.

**A look is gone after starting the game.** The game closed while it was loading, so it was turned off. You can pick it again.

**The game hangs on the way to the Aerial Command Center (ACC).** This can come from a side op whose files are missing. Cipher moves the ones that removed mods left behind to `cipher/leftover`, see [Files in the game folder](#files-in-the-game-folder). If a mod that is on has one, a line with **may hang** in the log names it: turn that mod off, or add the one it needs. With Infinite Heaven, its **Start offline** setting has also caused this.

**The weapon on the back is invisible.** Check the mods that change the camera or the view. FoxGlass, for example, has **Hide slung primary weapon**, which is on by default.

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

Scripts are the exception: the game reads most of them once. Those go [through Infinite Heaven](#scripts-through-infinite-heaven), which can load scripts later.

A look works in a similar way. The game turns the number of your outfit into file names in a few places. Cipher exchanges the number there, so the rest of the game still sees the outfit you selected. For **Effects of the outfit** it does the same where the game works out what an outfit does.

The window is drawn with Dear ImGui on the game's Direct3D 11. No code of the graphics library is changed, only entries in its function tables, as the game checks for that.

IHHook changes some of the same functions. The two are made to work side by side, whichever comes first.

## Source layout

| File | What it holds |
| --- | --- |
| `cipher.cpp` | Start-up, answering the game's file requests, restarting |
| `scan.h` | Finding the game's functions by their bytes |
| `mods.cpp` | The mod list, reading `.mgsv` files, the index of what mods change |
| `fpk.c` | Reading and merging packs |
| `list.h` | The order of the list, with its folders and separators |
| `gamedir.cpp` | Files in the game folder, `snakebite.xml`, conflicts, Zeta's menu, scripts through Infinite Heaven |
| `backup.cpp` | Backups of the list, with or without the mods |
| `updates.cpp` | Looking for new versions of Cipher and the mods |
| `live.cpp` | Swapping textures the game has loaded |
| `ihmenu.cpp` | Infinite Heaven's options: asking for them and changing them |
| `player.cpp` | Loading the player's character again when its files change |
| `gesture.cpp` | Finding the gestures in Metal Gear Online's files |
| `pose.cpp` | Holding a gesture |
| `blend.cpp` | Mixing the poses of gestures |
| `tone.cpp` | The sounds of gestures |
| `radio.cpp`, `menu.cpp`, `head.cpp` | The radio lines: the sounds and texts, the command menu, and its title and buttons |
| `chat.cpp` | The preset texts and their screen |
| `voice.cpp` | The voices of Ocelot, Quiet and the avatar |
| `extra.cpp` | The looks of Skull Face and Quiet's other outfits |
| `world.cpp` | Camera, time, weather and hiding weapons |
| `look.cpp` | Looks |
| `effect.cpp` | What the outfit of a look does |
| `gear.cpp`, `lips.cpp` | The avatar's gear, body and face from Metal Gear Online |
| `mgo_ui.h` | Names in the layouts of Metal Gear Online's customization screens |
| `gadget.cpp` | Metal Gear Online's gadgets |
| `ring.cpp` | The blue wave of the E. Locator |
| `plush.cpp` | What guards do about the plushie |
| `bank.cpp` | The sounds of the gadgets |
| `unfold.cpp` | The movements of the Fulton trap |
| `scope.cpp` | The row for markers in the Int-Scope |
| `marks.cpp` | The look of markers in the world |
| `away.cpp` | Keeping IHHook out of Metal Gear Online |
| `stealth.cpp` | The stealth camo on the avatar's vest and eyewear |
| `surface.cpp`, `swatch.cpp` | Metals and patterns of the gear, and their pictures in the window |
| `sliders.h` | The sliders for the shape of the face |
| `arms.cpp` | Keeps the female avatar's elbows bent |
| `freeze.cpp` | Keeps mods from stopping each other while the game starts |
| `points.cpp` | Adding the points that weapons and gear hang from to models without them |
| `ftex.c` | Reading the game's textures |
| `overlay.cpp` | The window |
| `input.cpp` | Keeping input from the game while the window is open |
| `crash.cpp` | Writing to the log where the game crashed |
| `settings.cpp`, `log.cpp` | `settings.ini`, the log and the activity list |
| `forward.c`, `msacm32.def` | Passing audio calls on to the real DLL |
