# Leet Loader

Installs and updates a fan-made mod for Schedule I on Windows. You need your own copy of the game on Steam.

1. Download [Lloader.exe](https://github.com/thumbcache/schedule1-loader/releases/download/files/Lloader.exe).
2. Open it. It finds the game by itself, or press **Choose game** and pick `Schedule I.exe`.
3. Press **Play**.

It looks for updates every time you open it. **Remove** takes the mod out again and keeps your saves and settings.

Everybody who plays together needs the same version.

## Source

- `mod/src` is the code of the mod, built as `version.dll`. It uses [Dear ImGui](https://github.com/ocornut/imgui) and [MinHook](https://github.com/TsudaKageyu/minhook), which are not included here.
- `loader/src` is the code of Leet Loader.

Build files and the tools that make the models and textures are not included.

Not made by or connected to the developer of Schedule I. Credits for models and textures are in [CREDITS.md](CREDITS.md). The Loader uses the font Nunito, see [OFL.txt](OFL.txt). The mod uses [Open Sans](https://github.com/googlefonts/opensans) and [Roboto](https://github.com/googlefonts/roboto).
