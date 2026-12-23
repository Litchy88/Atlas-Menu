# 🌴 Atlas Menu — v1.0.0

[![Discord](https://img.shields.io/badge/Discord-Join%20our%20community-5865F2?style=for-the-badge&logo=discord&logoColor=white)](https://discord.gg/y5n4WAd8M)

**One in-game menu to install, update and set up Litchy's GTA VI mods. Powered by VODKA and VISE.**

Press **End** while playing. The game pauses, and your mods are one key away. This is not a trainer: it has no cheats.

![The main menu](images/menu.png)

*Images rendered outside the game by the mod's own drawing code.*

## ✨ Features

### 📦 My Mods

- See which mods are installed, up to date or out of date.
- Install or update them without leaving the game. The change applies the next time you launch it.
- Every download is checked before anything is replaced. If an update fails, the previous version comes back.
- Your settings files and your MP3 files are never overwritten.

![The My mods page](images/my-mods.png)

| Mod | What it does |
|---|---|
| [VI Speedometer](https://github.com/Litchy88/VI-Speedometer) | Customizable speedometer |
| [VI Ringtones](https://github.com/Litchy88/VI-Ringtones) | Your own ringtones and message sound |
| [VI Jukebox](https://github.com/Litchy88/VI-Jukebox) | Your own music on the radio and the phone |
| [Leonida Atlas](https://github.com/Litchy88/Leonida-Atlas) | Interactive map |

### ⚙️ Settings

- **Speedometer 1.1.0 or newer:** every setting, including its position.
- **Ringtones 1.1.0 or newer:** ringtone and message volumes.
- **Menu:** 7 colours, English and French. The first launch follows your Windows language.

### ⏸️ Real Pause

- The game is paused while the menu is open, and resumes when you close it or press Alt+Tab.

Atlas Menu is optional: every mod also works without it.

## 📋 Requirements

| Component | Version |
|---|---|
| Operating system | Windows 10 or 11 x64 |
| GTA VI | build 1.0.2.1 |
| VODKA | tested in game with 0.9.2 |
| VISE | tested in game with 0.9.7 |

## 📥 Installation

1. Download `Atlas-Menu-1.0.0.zip` from the [Releases](https://github.com/Litchy88/Atlas-Menu/releases) section.
2. Close the game and VODKA completely.
3. Extract the archive and copy the `plugins` folder into your main VODKA directory, next to `vodka.exe`.
4. Launch the game and press **End**.

Your file should be at `plugins/Atlas_Menu.asi`.

## 🎮 Controls

| Key | Action |
|---|---|
| **End** | Open / close the menu |
| **Up / Down** | Select a line |
| **Left / Right** | Change a setting (hold to go faster) |
| **Enter** | Open, confirm or install |
| **Backspace** or **Esc** | Go back |

## 🌐 Internet Use

Atlas Menu only goes online when you open **My mods**. It reads [mods.ini](mods.ini) in this repository, and downloads a mod only when you press Enter on it. A download continues if you close the menu. Everything comes from GitHub. It sends no personal data and has no telemetry, but GitHub sees your IP address, as with any website.

**VI Jukebox:** after installing it, close the game and run `connexion.exe`, next to `vodka.exe`, to link your account. Please read [its page](https://github.com/Litchy88/VI-Jukebox) first: Spotify's rules do not allow this kind of use.

**Leonida Atlas** is a 344 MB download, for the first install and for every update.

## 🧪 Testing

The last development version (0.3.0) was played on the developer's PC with VODKA 0.9.2 and VISE 0.9.7 at 2560×1440: opening, pausing, the Speedometer and Ringtones pages, and placing the speedometer from a vehicle, with no error in the log.

Installing and updating from **My mods** was tested outside the game only, with the real downloads of VI Jukebox 1.0.0 and Leonida Atlas 1.1.2.

Automated tests also cover cut connections, damaged files, a full disk and the game being closed in the middle of an update. They do not replace real gameplay testing, so feedback is welcome.

## ⚠️ Known Limitations

- Use borderless or windowed mode. The menu is a separate transparent window, so it may not appear in exclusive fullscreen, or in "game capture" recordings.
- Keyboard only. Controllers are not supported in the menu yet.
- The Leonida Atlas line, which opens the map, needs a Leonida Atlas version newer than 1.1.2. **F8** always works.
- A mod turned off in the VODKA launcher is shown as disabled, and is not updated.
- My mods is hidden when `enable_plugin_watch` is on in `vise.ini`.
- Atlas Menu does not update itself, and cannot remove mods.

## 💬 Join our Discord Community

Questions, ideas or bugs? Join us on [Discord](https://discord.gg/y5n4WAd8M)!

## 🐛 Bug Reports

Please open an [Issue](https://github.com/Litchy88/Atlas-Menu/issues) with:

- Your Atlas Menu, VODKA and VISE versions, and your other mods.
- What happened, and how to reproduce it.
- `plugins/Atlas_Menu.log`, and the `[Atlas_Menu]` lines from `vise.log`. Copy both before restarting the game, because they are erased at every launch.

Please remove personal information from your logs before uploading them.

## 🗑️ Uninstallation

Close the game and VODKA, then delete `plugins/Atlas_Menu.asi`, `plugins/Atlas_Menu.ini`, `plugins/Atlas_Menu.log` and the `plugins/Atlas_Menu` folder. Your other mods keep working.

Do not delete the entire `plugins` directory, as other mods depend on it.

## 🛠️ Source Code

The full source is in `src`. See [BUILD.md](BUILD.md) to compile it and run the tests.

## 🤝 Credits

- **Litchy** — Atlas Menu project, design and in-game testing.
- **Claude (Anthropic)** — Programming assistance.
- **VISE developers** — Modding framework (MIT).
- **VODKA developers** — Runtime and game compatibility.

Original code is under the [MIT license](LICENSE). Third-party licenses are in [CREDITS.txt](CREDITS.txt).

## 📜 Disclaimer

Atlas Menu is an unofficial, community-created project. It is not affiliated with, endorsed by or sponsored by Rockstar Games, Take-Two Interactive or Spotify. It contains no game files. All trademarks belong to their respective owners.

This project is intended for single-player use.

## ❤️ Support

If you enjoy the mod, consider leaving a ⭐ on the repository.

**See you in Leonida! 🌴**
