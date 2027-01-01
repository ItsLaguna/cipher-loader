<p align="center"><img src="docs/cipher.png" alt="Cipher" width="700"></p>

# Cipher

Cipher is a runtime mod loader and manager for METAL GEAR SOLID V: THE PHANTOM PAIN. It reads `.mgsv` mods straight from a folder and gives their files to the game while it runs. Nothing has to be unpacked or repacked, the game's archives are never written to, and SnakeBite isn't needed.

[IHHook](https://www.nexusmods.com/metalgearsolidvtpp/mods/1226), [Infinite Heaven](https://www.nexusmods.com/metalgearsolidvtpp/mods/45) and [Zeta](https://www.nexusmods.com/metalgearsolidvtpp/mods/1309) work through it: put their `.mgsv` files in the mods folder and start the game.

> **DISCLAIMER:** The code of this repository is completely AI-generated. However, I thoroughly test everything as much as I physically can to make sure everything works properly.
>
> I can't code, so this was the next best option to materialize something I wanted to have. If you're against AI, this might not be for you, but I'd ask you to try it before judging.

## Why this over SnakeBite?

SnakeBite was a product of its time, and it carried MGSV's modding for years. It has always been a bit of a hassle, though: every mod you install or remove means unpacking the game's files and packing them again.

Cipher skips that step completely. Your mods stay as they are, and the game gets their files while it runs.

I've also tried to keep it as compatible as possible with what already existed, so that important pieces such as Infinite Heaven and Zeta keep working without issues.

## Features

- **No installing:** `.mgsv` files are read in place. Adding or removing a mod is copying or deleting one file.
- **In-game window** (F9, or Back + Start on a controller): turn mods on and off, order them, rename them, delete them, and group them in folders and separators. Several can be selected and moved at once.
- **Backups:** save your mod list with its order and folders, with or without the mods themselves, and bring it back with a click.
- **Changes apply while you play:** textures change on the spot, and your character's model is loaded again when a mod for it changes. Most other files change when you go to another area.
- **Scripts without a restart:** with Infinite Heaven installed, its add-ons, Zeta mods, side ops, camera mods and staff mods can be turned on and off while you play. See [Scripts through Infinite Heaven](docs/cipher.md#scripts-through-infinite-heaven).
- **Infinite Heaven's options in Cipher's window:** search, sliders, lists and tick boxes, with help on every option. Works with a controller too.
- **Looks:** wear one outfit and show another, with the effects of the one you see or just for show. Skull Face and the hospital patient are in there too.
- **Field of view, camera distance, time, weather and hidden weapons** in the Tweaks tab, without needing Infinite Heaven.
- **No-clip camera:** leave your character and fly anywhere, through walls too.
- **Customization for your avatar** with Metal Gear Online's outfits, headgear, vests and colours, as a man or a woman, with faces, hair, voices and presets. It is all in the game's own avatar editor, on Metal Gear Online's screens. It needs Metal Gear Online to be installed.
- **Metal Gear Online's gestures** on a wheel, and playing as your avatar, Ocelot or Quiet.
- **Metal Gear Online's gadgets** as support weapons: the E. Locator, the Fulton trap and the plushie.
- **Metal Gear Online's radio lines** in the game's own command menu, for your avatar, Snake and Ocelot.
- **Packs are merged:** when several mods change different files in the same `.fpk` or `.fpkd`, all of them work together.
- **Conflicts:** see which mods change the same file and which one wins. Move a mod up to let it win, or set it to **Always win**.
- **IHHook, Infinite Heaven and Zeta support:** files they need in the game folder are put there and taken out again for you, and your changed settings are kept.
- **Zeta's menu:** the mods in Cipher show up in it, where they can be turned on and off and moved.
- **Updates:** Cipher can update itself, and tells you when a mod has a new version on Nexus Mods. Both only when you ask for it.
- **Controller support** in the window, including moving mods in the list, with a shortcut you can change.
- **Themes, fonts, size, opacity and your own colours**, a list of recent activity, and a button that restarts the game.

## Installing

1. If you use SnakeBite, uninstall your mods in it first, so the game's files are clean.
2. Download `msacm32.dll` from the [latest release](https://github.com/ItsLaguna/cipher-loader/releases/latest) and put it in the game folder, next to `mgsvtpp.exe`.
3. **Linux (Steam/Proton):** set the game's launch options to

   ```
   WINEDLLOVERRIDES="msacm32=n,b" %command%
   ```

   **Windows:** nothing else is needed. This should work but hasn't been tested yet.
4. Start the game once, then press **F9** to open the window.

Tested with version 1.0.15.4 (English) of the Steam release.

## Adding mods

Use **Add mods** in the window, drop the files onto the game window, or put them in `cipher/mods` in the game folder and press **Rescan**. A `.zip` can be added as downloaded: Cipher takes the `.mgsv` out of it. Other archives, such as `.7z` and `.rar`, have to be extracted first.

To update a mod, add the new version the same way. It takes the old one's place in the list.

For Infinite Heaven, add **IHHook** and **Infinite Heaven**, plus **Zeta** if you want it, and restart the game.

Mods higher in the list win when two of them change the same file.

## Uninstalling

Turn every mod off, start the game once so Cipher takes out what it had put in the game folder, then close it and delete `msacm32.dll` and the `cipher` folder. On Linux, also clear the launch options.

## Good to know

- A few things still need a restart: DLLs such as IHHook, Infinite Heaven add-ons with their own menu, the parts of Zeta mods that Zeta only reads at the start, and scripts when Infinite Heaven isn't on. Cipher marks those mods **(restart to apply)**.
- Cipher is made for playing offline. Turn your mods off before FOB missions. It doesn't run in METAL GEAR ONLINE.
- If something goes wrong, `cipher/cipher.log` says what happened.

## Building

Cross-compiled on Linux for 64-bit Windows.

```
sudo dnf install mingw64-gcc-c++ mingw64-zlib-static mingw64-winpthreads-static
make                                  # msacm32.dll
```

## Documentation

- [Cipher documentation](docs/cipher.md): every feature, how it works, and what to do when something doesn't.
- [Changelog](CHANGELOG.md): what is new in each version.

## Credits

Cipher's code is its own. These people's work is credited because Cipher works together with it, reads the formats it uses, or was tested with it. None of their code or files are included, apart from the one exception below.

- **topher-au, TinManTex, Morbidslinky and ZipfsLaw:** SnakeBite and the `.mgsv` format, which made modding this game possible for everyone.
- **TinManTex:** Infinite Heaven and IHHook. **caplag** keeps Infinite Heaven up to date. The two small files that ask the game for Ocelot's and Quiet's voices are adapted from Infinite Heaven's own.
- **ZipfsLaw:** Zeta.
- **Yazed0071:** V_Framework (MIT licence). Its public work showed where the game decides what an outfit does.
- **Atvaark:** GzsTool and FtexTool, whose public work on the game's formats helped in checking Cipher's own readers.
- **Morbidslinky:** More Animals and the Megalodon Swimsuit Revamp textures, used for testing.
- **Holdfing:** DualShock4 NATIVE button icons, used to build and test live textures.
- **ChoomRaider:** FoxPhysics, used for testing.

And honestly, the whole MGSV modding community.

Included third-party code, under its own licence:

- **Dear ImGui** (`imgui/`), MIT licence, by Omar Cornut. Draws the window.
- **Roboto** Medium font (built into `src/font_roboto.h`), Apache License 2.0, by Christian Robertson (Google). See `licenses/Roboto.txt`.
- **zlib**, zlib licence, by Jean-loup Gailly and Mark Adler. Not in this repository, but built into the DLL.

## Licence

MIT, see `LICENSE`. Not affiliated with Konami.
