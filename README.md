# Geometry Dash for Wii U

<p align="center">
  A demake / port of <b>Geometry Dash</b> for the Nintendo Wii U.<br>
  Un demake o port de <b>Geometry Dash</b> para la Nintendo Wii U.
</p>

<p align="center">
  <a href="#english">English</a> · <a href="#español">Español</a>
</p>

> **Geometry Dash** and its respective resources are by RobTop Games.<br>
> **Geometry Dash**, recursos y derechos van para RobTop Games.

---

## Screenshots / Capturas

| Title screen / Pantalla de inicio | Gameplay / Jugabilidad |
| --- | --- |
| ![Geometry Dash Wii U title screen](docs/screenshots/title-screen.png) | ![Geometry Dash Wii U gameplay](docs/screenshots/gameplay.png) |
| **Online search / Búsqueda en línea** | **Icon kit / Kit de iconos** |
| ![Online level search results](docs/screenshots/online-search.png) | ![Icon kit with the cube selected](docs/screenshots/icon-kit.png) |

## English

### About
This is a demake / port of **Geometry Dash** for the Nintendo Wii U, forked from the 3DS and PSP ports and using the OptiJuegos PS2 port as a base for the menus and the 2.0 content. It uses medium-resolution (HD) art, runs at 60 FPS on one 16:9 screen shown on both the TV and the GamePad, and includes Fingerdash with its GD 2.1 objects.

- **Online levels:** download any level by its ID, with its song.
- **Two menu themes:** in menus, one song plays on the TV and another on the GamePad. To hear the normal menu music on both, turn off **Settings → Misc → Wii U menu music**.
- **Level viewer:** from a custom level's popup, look around a level, search for an object ID and zoom.

It does not include the editor, accounts, or every GD 2.1+ object and trigger. The Pro Controller and Wii Remote are not supported yet.

### Installation
You need a Wii U with **Aroma** and about 220 MB of free space on the SD card.

1. Download `GeometryDashWiiU.wuhb` from [Releases](../../releases/latest).
2. Copy it to `sd:/wiiu/apps/` on your SD card.
3. Put the card back in the Wii U and open **Geometry Dash** from the Wii U Menu.

Saves, settings and the log go to `sd:/wiiu/apps/GeometryDashWiiU/`. The game also runs in **Cemu**.

### Controls (GamePad)
- **Tap the screen** or press **A** to jump. Tap buttons to press them.
- In menus, the **D-pad** moves between buttons and **A** presses. Moving the **stick** shows a cursor.
- **B** goes back, **+** pauses.

### Online levels
Open **Creator → Search**, type the level's ID with the Wii U keyboard and download it. Press **B** during a download to cancel it. Downloaded levels appear in **Saved**.

If a level's song can't be downloaded (some need HTTPS, which Cemu doesn't support), add it by hand as described below.

### Custom levels
1. Get the level as a `.gmd` file, and its song as an `.mp3`.
2. Rename the song to the song's Newgrounds ID number, for example `467339.mp3`.
3. On the SD card, put the level in `wiiu/apps/GeometryDashWiiU/external_levels/` and the song in `wiiu/apps/GeometryDashWiiU/saved_songs/`.
4. In the game, open **Creator → Custom** and play!

### Discord
Get in our Discord server to see about new updates, sneak peeks or support! [Discord server](https://discord.gg/57JQdATamU).

### Building
Everything the game needs is in this folder, including the HD art: you don't need a copy of Geometry Dash. You only need two free tools: **devkitPro** and **Python with Pillow**.

#### 1. Install devkitPro
1. Download the [devkitPro](https://devkitpro.org/wiki/Getting_Started) installer and run it.
2. Launch **devkitPro → MSYS2**.
3. In that terminal, type this and continue:

   ```sh
   pacman -Syu
   pacman -S --needed wiiu-dev wiiu-sdl2 ppc-mpg123 ppc-zlib
   ```

   If `pacman -Syu` asks you to close the window, close it, open **devkitPro → MSYS2** again and run both lines again.

#### 2. Install Python and Pillow
Python runs the script that converts the game's art into the Wii U's format, and Pillow is the image library it uses.

1. Download [Python](https://www.python.org/downloads/) and run the installer.
2. Remember to check **Add python.exe to PATH**.
3. Open a normal terminal window (PowerShell) and run:

   ```sh
   python -m pip install Pillow
   ```

#### 3. Compile the game
1. Open **devkitPro → MSYS2** again and go to the folder where the source is. For example:

   ```sh
   cd "/c/Users/YourName/Desktop/Geometry Dash Wii U"
   ```

2. Build it:

   ```sh
   make -j8
   ```

The first build takes a few minutes. Building again later is faster. The game appears as `out/GeometryDashWiiU.wuhb`, and everything you compile goes inside a folder called `out`.

#### Linux or WSL
On Ubuntu or Debian (also inside WSL), replace steps 1 and 2 with:

```sh
sudo apt update && sudo apt install -y make python3-pil wget
wget https://github.com/devkitPro/pacman/releases/latest/download/devkitpro-pacman.amd64.deb
sudo apt install -y ./devkitpro-pacman.amd64.deb
sudo dkp-pacman -S --noconfirm wiiu-dev wiiu-sdl2 ppc-mpg123 ppc-zlib
echo 'export DEVKITPRO=/opt/devkitpro DEVKITPPC=/opt/devkitpro/devkitPPC PATH=/opt/devkitpro/tools/bin:$PATH' >> ~/.bashrc
```

Then open a new terminal, go to the folder and run `make -j$(nproc)`. On macOS, the same should work with devkitPro's macOS installer and `brew install python pillow`, but it hasn't been tested.

### Troubleshooting
| Error | How to fix it |
| --- | --- |
| `make: command not found` | You are in the wrong terminal. Open **devkitPro → MSYS2**, not any other terminal or cmd. |
| `Please set DEVKITPPC in your environment` | devkitPro isn't installed properly. Run its installer again and reopen **devkitPro → MSYS2**. |
| `py: No such file or directory` or `No module named 'PIL'` | Either Python is missing, or Pillow isn't installed. Follow **2. Install Python and Pillow** again (keep the installer's default options: they include the `py` launcher the build uses), then build again. |
| `No such file or directory` after `cd` | The path is wrong. Check your user name and the folder name, and keep the quotes. |

### For developers
- `make rpx` builds only the executable, and `make assets` rebuilds only `out/content`.
- `source/` is the game (levels, physics, objects, menus). `compat/` is the 3DS graphics, audio and system interface it's written against, made for the Wii U. `src/` is the Wii U side (SDL2 graphics, AX audio, GamePad input).
- `tools/build_assets.py` builds `out/content`: the sprite sheets, menu layouts, levels, songs and sounds.
- `assets/` has one home for each kind of file:
  - `gfx/`: the art packed into sprite sheets (each `.t3s` lists one sheet's images), including the 2.0 sheets (`v2/`), the GD 2.1 objects (`v21/`) and the Wii U title logo.
  - `hd/`: the HD versions of that art.
  - `romfs/`: files copied into the game as they are: levels, songs, sound effects and menu layouts. The two Wii U menu themes are `songs/wiiu_tv.pcm` and `songs/wiiu_gamepad.pcm` (raw 48 kHz stereo big-endian audio). To replace one, convert an MP3 with ffmpeg: `ffmpeg -i new.mp3 -ac 2 -ar 48000 -f s16be assets/romfs/songs/wiiu_tv.pcm`.
  - `wiiu/`: how the app looks on the Wii U Menu: icon, splash screens, boot sound, banner, and the title templates `tools/make_title.py` uses.
- The HD art is bundled in `assets/hd/`. `tools/vendor_hd.py "/path/to/Geometry Dash/Resources"` copies it again from Geometry Dash 2.2, only needed if more sprites get upgraded.
- The GD 2.1 objects are generated by `tools/export_v21_frames.py`, `tools/mkobjects_v21.py` and `tools/mkanim_v21.py` from a copy of Geometry Dash 2.1 (only when changing them; the normal build doesn't need it).

### Credits
- **iPyle**: Wii U port and testing
- **My Brother**: Wii U testing
- **OptiJuegos**: creator of the PS2 port, the 2.0 assets and some menus
- **Claude**: help with very hard stuff
- **ChatGPT**: help with very hard stuff, x2
- **AleFunky**: original lead developer of the 3DS port, and WiiDash (2.0 animations)
- **rLeo2023**: creator of the PSP port
- **camila314**: Pathfinder mod's physics, and the gdp decompilation used for the moving-block physics
- **advexed**: menus and VFX
- **nittynatty**: VFX
- **orionconstel**: concepts and menus
- **Cloud54**: menus
- **novex**: optimization
- **DiegoWearden**: 240 Hz input

#### Licenses
- This unofficial Wii U port is a fork of rLeo2023's Geometry Dash PSP, which is based on AleFunky and contributors' GD3DS. The Wii U changes include SDL2 rendering on the TV and the GamePad, separate TV and GamePad audio, GamePad input, the HD art, online level downloads, the 2.0 objects and robots, and part of GD 2.1's objects (art from the OptiJuegos PS2 pack and GD itself).
  [PSP upstream](https://github.com/rLeo2023/geometrydash-psp)
  · [3DS upstream](https://github.com/AleFunky/gd3ds)
- GD3DS licenses its own code and original assets under Creative Commons Attribution-ShareAlike 4.0 (CC BY-SA 4.0), and this port's adaptation of them is shared under the same license (see `LICENSE`). When sharing adaptations of that material, credit the upstream authors, identify changes, and apply CC BY-SA 4.0 to the adapted material. The PSP repository does not list a separate license for PSP-specific additions. Confirm reuse terms with the PSP author before redistributing those additions.
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)
- The Geometry Dash game, its assets and music remain subject to the rights of RobTop Games and the respective rights holders. Verify permission before sharing asset files or builds containing them.
- Bundled libraries: cJSON uses the MIT license (`vendor/cjson/LICENSE`). The color library by Jake Besworth uses the Apache License 2.0 (see `libraries/color.c` and `libraries/color.h`).
  [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0)
- The Wii U executable also links wut, SDL2, mpg123 and zlib. Keep the license notices from your installed packages with any redistribution, as their terms require.

---

## Español

### Qué es
Este es un demake / port de **Geometry Dash** para la Nintendo Wii U, basado en los ports de 3DS y PSP, y que usa el port de PS2 de OptiJuegos como base para los menús y el contenido de la 2.0. Usa gráficos en resolución media (HD), corre a 60 FPS en una pantalla 16:9 que se ve en la TV y en el GamePad, e incluye Fingerdash con sus objetos de la 2.1.

- **Niveles online:** descarga cualquier nivel por su ID, con su canción.
- **Dos temas de menú:** en los menús suena una canción en la TV y otra en el GamePad. Para escuchar la música normal en ambos, apaga **Settings → Misc → Wii U menu music**.
- **Visor de niveles:** desde el popup de un nivel custom, recorre un nivel, busca un ID de objeto y haz zoom.

No incluye el editor, cuentas, ni todos los objetos y triggers de la 2.1 en adelante. Todavía no funcionan el Pro Controller ni el Wii Remote.

### Instalación
Necesitas una Wii U con **Aroma** y unos 220 MB libres en la tarjeta SD.

1. Descarga `GeometryDashWiiU.wuhb` desde [Releases](../../releases/latest).
2. Cópialo a `sd:/wiiu/apps/` en tu tarjeta SD.
3. Pon la tarjeta en la Wii U y abre **Geometry Dash** desde el Wii U Menu.

Las partidas, la configuración y el log se guardan en `sd:/wiiu/apps/GeometryDashWiiU/`. El juego también funciona en **Cemu**.

### Controles (GamePad)
- **Toca la pantalla** o presiona **A** para saltar. Toca los botones para presionarlos.
- En los menús, la **cruceta** se mueve entre botones y **A** presiona. Al mover el **stick** aparece un cursor.
- **B** vuelve atrás, **+** pausa.

### Niveles online
Abre **Creator → Search**, escribe el ID del nivel con el teclado de la Wii U y descárgalo. Presiona **B** durante la descarga para cancelarla. Los niveles descargados aparecen en **Saved**.

Si la canción de un nivel no se puede descargar (algunas necesitan HTTPS, que Cemu no soporta), agrégala a mano como se explica abajo.

### Niveles custom
1. Consigue el nivel como `.gmd`, y su canción como `.mp3`.
2. Renombra la canción con su número de ID de Newgrounds, algo como `467339.mp3`.
3. En la tarjeta SD, pon el nivel en `wiiu/apps/GeometryDashWiiU/external_levels/` y la canción en `wiiu/apps/GeometryDashWiiU/saved_songs/`.
4. En el juego, abre **Creator → Custom** y listo mixto

### Discord
Unete a nuestro servidor de Discord! Encontraras nuevos ports, adelantos y te podemos ayudar en algun problema que tengas [El servidorsillo](https://discord.gg/57JQdATamU).
