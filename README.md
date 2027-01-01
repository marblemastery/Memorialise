# Memorialise

Automatic game recording for Linux, in C++20 and Qt 6. This branch holds a prototype without UI. It answers one
question: can recording start by itself and capture only the game window on KDE Plasma (Wayland)?

## Build (CachyOS / Arch)

```bash
sudo pacman -S --needed cmake ninja qt6-base wayland plasma-wayland-protocols \
    gpu-screen-recorder gst-plugin-pipewire gst-plugins-good gst-plugins-bad gst-plugins-ugly ffmpeg
cmake -G Ninja -B build && ninja -C build
./build/memorialise-tests
```

## Commands

| Command | What it does |
| --- | --- |
| `memorialise-proto detect` | Lists running games from Steam, Lutris, Heroic and Prism |
| `memorialise-proto report` | Shows versions, the game window and the game's audio names |
| `memorialise-proto install-permission` | Writes a `.desktop` file that lets this program capture windows without a dialog |
| `memorialise-proto capture-window` | Waits for a game and records its window for 10 s, video only, without a dialog |
| `memorialise-proto record` | Waits for a game, then records the session, a replay buffer and separate audio tracks through gpu-screen-recorder |

`record` uses the system dialog the first time a game runs and asks the portal to remember the choice for that game.
Audio tracks: mix, game, microphone, other apps (`--app`, by default Discord and clients such as Vesktop).

`capture-window` may work without `install-permission`: KWin 6.8.4 on CachyOS offered the protocol to every program.
KWin 5.27 refused without it.

`install-permission` gives the program at its current path access to any window on the screen. To take it back, delete
`~/.local/share/applications/memorialise-proto.desktop`.
