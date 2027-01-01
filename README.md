# Memorialise

Automatic game recording for KDE Plasma on Wayland, in C++20 and Qt 6. It runs in the background, finds games from
Steam, Lutris, Heroic and Prism Launcher, and records only the game window.

## Build (CachyOS / Arch)

```bash
sudo pacman -S --needed cmake ninja qt6-base qt6-declarative qt6-multimedia qt6-multimedia-ffmpeg qt6-tools wayland plasma-wayland-protocols gpu-screen-recorder
cmake -G Ninja -B build && ninja -C build
./build/memorialise-tests
```

Or as a package: `cd packaging && makepkg -si`. Open Memorialise from the application menu once; that also adds it to
autostart and replaces the entries of an earlier `memorialise install`.

## Use

| Command | What it does |
| --- | --- |
| `memorialise install` | Adds Memorialise to the applications and to autostart. The shortcut needs this |
| `memorialise` | Runs in the background |
| `memorialise shot` | Saves the last seconds of the current game |
| `memorialise status` | Shows whether a game is being recorded |
| `memorialise quit` | Finishes the recording and ends the program |

- The first time a game runs, the system asks which window to record. Later runs reuse the choice.
- The default shortcut for a shot is Alt+F10. Plasma asks to confirm it once, and it does not work until then. You can
  change it in System Settings.
- Recordings go to `Memorialise/sessions` and `Memorialise/shots` in the videos folder.
- The video keeps the size the window had at the start, so a new session file begins when the game changes size, such
  as going fullscreen. Only the first file of a game is deleted, when the
  change comes within 30 seconds, because it shows the start window.
- A shot saved soon after such a change also holds the time before it: that part comes from the session file, and FFmpeg
  joins both in the background. Until it is done, which takes a few seconds, the shot has only the new part.
- On NVIDIA the video width is rounded down to a multiple of 64 (862 becomes 832), because other widths come out garbled
  with gpu-screen-recorder 6.2.5 and NVENC.
- Audio tracks: mix, game, microphone, Discord clients.

## Window

`./build/memorialise-ui` (or "Memorialise" in the application menu after `install`) shows the library, plays sessions
and shots, and changes the settings. It also starts the background recorder when that is off. Closing the window does not
stop recording: use the tray icon for that.

- **Save clip** writes the selected part to `shots/<game>/Clip_*.mkv` with all audio tracks. The original stays. A quick
  cut copies the video, so it can start up to one key frame (about 2 s) early; "Exact cut" encodes it again.
- **Export for Discord** writes an MP4 under the chosen size to `exports/`, with the mix as its only audio track.
- Keys in the player: Space plays and pauses, the arrows jump 5 s, I and O set the start and the end, Esc goes back.
- A session appears in the library once its recording has ended. Deleted files go to the trash.
- When the game window changes its size, the recording goes on in a new file. The library shows such files as one session
  with parts; each part is played and cut on its own, and deleting the session deletes all of them.

The texts are in English in the code. After changing them run `ninja -C build memorialise-ui_lupdate` and translate
`i18n/memorialise_pl.ts`.

## Settings

`~/.config/memorialise/memorialise.conf` is created at the first start. Restart Memorialise after a change.

| Key | Default | Meaning |
| --- | --- | --- |
| `limit_gb` | 0 | Your limit in GB. Above it, the oldest sessions are **deleted for good**. Shots count but are never deleted. 0 means no limit |
| `replay_seconds` | 60 | Length of a shot |
| `fps` | 60 | Frames per second |
| `max_height` | 0 | Output resolution: 720 for 720p, 1080 for 1080p. Keeps the aspect ratio and never enlarges. 0 records the size of the game window |
| `microphone` | true | Records the microphone |
| `shot_shortcut` | ALT+F10 | Suggested shortcut |
| `voice_apps` | Discord clients | Apps on the voice track |
| `extra_games` | | Executable names of games that are not found, separated by commas |
| `ignored_games` | | Games to skip, for example `steam-250900` |

## Diagnostics

`memorialise-proto detect` lists running games and `memorialise-proto report` shows versions, the game window and its
audio. `memorialise-proto capture-window` records the window through KWin without any dialog, video only. It needs
GStreamer (`gst-plugin-pipewire`, `gst-plugins-good`, `gst-plugins-bad`) and, where KWin restricts the protocol,
`memorialise-proto install-permission`. That permission lets the program capture any window; delete
`~/.local/share/applications/memorialise-proto.desktop` to take it back.
