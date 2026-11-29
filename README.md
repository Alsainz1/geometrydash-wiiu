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

NOTE: THIS GAME WILL ONLY WORK FOR AROMA, DONT TRY TO USE WITH TIRAMISU!
## Screenshots / Capturas

<img width="1460" height="480" alt="Main Menu" src="https://github.com/user-attachments/assets/d802266b-2eb9-4115-870c-0073ed5a50ff" />

<img width="1460" height="480" alt="Icon Kit" src="https://github.com/user-attachments/assets/d55b2434-4f4b-4136-bab8-668f5e8e62c7" />

<img width="1460" height="480" alt="Gameplay" src="https://github.com/user-attachments/assets/cec39d8a-0326-4924-a8f0-20c90dc403fa" />

<img width="1460" height="480" alt="Pause Menu" src="https://github.com/user-attachments/assets/05b43079-c36e-4ce9-a433-61bd6dbfb9c8" />

## English

### About
This is a demake / port of **Geometry Dash** for the Nintendo Wii U, forked from the 3DS and PSP ports and using the OptiJuegos PS2 port as a base for the menus and the 2.0 content.

It does not include the editor, accounts, or every GD 2.1+ object and trigger. The Pro Controller and Wii Remote are not supported yet.

### Installation
You need a Wii U with **Aroma** and about 220 MB of free space on the SD card.
1. Download the GeometryDashWiiu-v1.0.zip from [Releases](../../releases/latest).
2. Extract it at `sd:/wiiu/apps/` on your SD card.
3. Open **Geometry Dash** from the Wii U Menu.

### Online levels
Open **Creator → Search**, type the level's ID with the Wii U keyboard and download it. Press **B** during a download to cancel it. Downloaded levels appear in **Saved**.

You can also just add custom levels, as shown in **Custom Levels**.

### Custom levels
1. Get the level as a `.gmd` file, and its song as an `.mp3`.
2. Rename the song to the song's Newgrounds ID number, for example `467339.mp3`.
3. On the SD card, put the level in `wiiu/apps/GeometryDashWiiU/external_levels/` and the song in `wiiu/apps/GeometryDashWiiU/saved_songs/`.

### Discord
Get in our Discord server to see about new updates, sneak peeks or support! [Discord server](https://discord.gg/57JQdATamU).

### Building
You need **devkitPro** and **Python with Pillow** to build an wuhb of this game.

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
1. Download [Python](https://www.python.org/downloads/) and run the installer.
2. Remember to check **Add python.exe to PATH**.
3. Open a normal terminal window (PowerShell) and run:

   ```sh
   python -m pip install Pillow
   ```

#### 3. Compile the game
1. Open **devkitPro → MSYS2** again and go to the folder where the source is. For example:

   ```sh
   cd "/c/Users/"sixseven"/Desktop/Geometry Dash Wii U"
   ```

2. Build it:

   ```sh
   make -j8
   ```

Building for the first time takes time, but only for like 3 or 5 minutes, when it builds, the wuhb will appear in `out/GeometryDashWiiU.wuhb`.

#### Linux or WSL
On Ubuntu or Debian (also inside WSL), replace steps 1 and 2 with:

```sh
sudo apt update && sudo apt install -y make python3-pil wget
wget https://github.com/devkitPro/pacman/releases/latest/download/devkitpro-pacman.amd64.deb
sudo apt install -y ./devkitpro-pacman.amd64.deb
sudo dkp-pacman -S --noconfirm wiiu-dev wiiu-sdl2 ppc-mpg123 ppc-zlib
echo 'export DEVKITPRO=/opt/devkitpro DEVKITPPC=/opt/devkitpro/devkitPPC PATH=/opt/devkitpro/tools/bin:$PATH' >> ~/.bashrc
```

Then open a new terminal, go to the folder and run `make -j$(nproc)`. On macOS, the same should work with devkitPro's macOS installer and `brew install python pillow`, but it havent tested it yet.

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

## Español
### Qué es
Este es un demake / port de **Geometry Dash** para la Nintendo Wii U, basado en los ports de 3DS y PSP, y que usa el port de PS2 de OptiJuegos (optichad) como base para los menús y el contenido de la 2.0.

No incluye el editor, cuentas, ni todos los objetos y triggers de la 2.1 en adelante. Todavía no funcionan el Pro Controller ni el Wii Remote.

### Instalación
Necesitas una Wii U con **Aroma** y unos buenos 220 MB libres en la tarjeta SD.

1. Descarga el zip "GeometryDashWiiu-v1.0.zip" desde [Releases](../../releases/latest).
2. Extralo en `sd:/wiiu/apps/` en tu tarjeta SD.
3. Abre **Geometry Dash** desde el Wii U Menu.

### Niveles online
Abre **Creator → Search**, escribe el ID del nivel con el teclado de la Wii U y descárgalo. Presiona **B** durante la descarga para cancelarla. Los niveles descargados aparecen en **Saved**.

Puede tambien optar por usar niveles custom, abajo se explica como hacerlo.

### Niveles custom
1. Consigue el nivel como `.gmd`, y su canción como `.mp3`.
2. Renombra la canción con su número de ID de Newgrounds, algo como `467339.mp3`.
3. En la tarjeta SD, pon el nivel en `wiiu/apps/GeometryDashWiiU/external_levels/` y la canción en `wiiu/apps/GeometryDashWiiU/saved_songs/`.

### Discord
Unete a nuestro servidor de Discord! Encontraras nuevos ports, adelantos y te podemos ayudar en algun problema que tengas [El servidorsillo](https://discord.gg/57JQdATamU).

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
