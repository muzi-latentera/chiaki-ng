# chiaki-ng for CreteOS (Windows), branch `crete`

This is chiaki-ng (PS5/PS4 Remote Play) with a **CreteOS mode**, so PS5 streaming feels built into CreteOS on Windows. It is the same design as the CreteOS builds of moonlight-qt (`crete`) and OpenNOW (`crete-desktop`). On Android, CreteOS uses Momiji, which is built on chiaki-ng's library. Without `--crete-ipc` nothing here runs, and chiaki-ng behaves as upstream.

## How CreteOS starts it

```
chiaki.exe stream <nickname> <console address> --fullscreen
           --crete-ipc <pipe> --crete-title <game> --crete-icon <creteos.exe>
```

## CreteOS mode

- **`gui/include/creteipc.h`, `gui/src/creteipc.cpp`:** the channel (newline JSON, protocol 1).
  - The window is DWM-cloaked until the first frame (`hasVideoChanged`).
  - The window takes the game's title and CreteOS's icon.
- **`gui/src/qmlmainwindow.cpp`** (the stream constructor) reports:
  - hello (stats, mute), stage, connected, first-frame;
  - the passcode prompt, as attention, which shows the window;
  - session end, mapped to `ended` (error, cancelled, disconnected, rest, ended).

  It takes these commands:
  - `cancel`;
  - `disconnect`: `quitHost:true` puts the console in rest mode, otherwise it only disconnects;
  - `set` stats and mute.
- **`gui/src/qml/StreamView.qml`:** no stream menu and no shortcut hints; CreteOS's game menu replaces them.
- **`gui/src/main.cpp`:** the `--crete-*` options, and the window is attached before it is shown.

## Build

`.github/workflows/crete-windows.yml` runs upstream's Windows x64 release job (MSYS2) on each push to `crete` and uploads the portable ZIP. CreteOS installs it to `%LOCALAPPDATA%\CreteOS\clients\chiaki\`.
