# DeskBand Playback 
![](/.res/tQaRrxI8gg.png)

A Windows taskbar desk band that shows what is currently playing, styled as a
small "now playing" card: album art, track title, artist, a progress line tinted
with the cover's dominant colour, and transport controls.

It replaces the plain Microsoft DeskBand SDK sample and uses the modern
System Media Transport Controls API, so it works with any player that integrates
with Windows media controls (Spotify, browsers, foobar2000, VLC, etc.).

<div style="width:300px">

![](/.res/explorer_A3jBvSlWpI.png)

</div>

## Installation
Build it by yourself or get a latest release from [Releases](https://github.com/Dim1xs/DeskBandPlayback/releases)

## Features

- Current track title, artist (falls back to album title) and album art.
- Cover art fetched from SMTC, decoded with GDI+, rounded and scaled per DPI.
- Accent colour extracted from the artwork and used for the progress line and
  play button.
- Live progress bar with position extrapolation for players that update the
  timeline only on state changes.
- Transport controls: **previous**, **play/pause**, **next** — with hover
  feedback and hand cursor.
- Dark rounded card, ClearType text, per-monitor DPI aware layout.
- WinRT runs on a dedicated MTA worker thread, so Explorer's STA UI thread is
  never blocked and the shell stays responsive.

## Themes

- Midnight

![](/.res/tQaRrxI8gg.png)

- Win9x

![](/.res/jI0pMrPbS9.png)

- Liquid Glass ( pseudo lmao )

![](/.res/9erwjRa40Z.png)

- UWP

![](/.res/TXefsdesCi.png)

- Black

![](/.res/KN4RCWcWbD.png)

- Taskbar ( seems to support TransculentTB )

![](/.res/l2L4crIivX.png)
![](/.res/NDdPeNABQy.png)

- Neon

![](/.res/zORTTXqiiw.png)

- Paper

![](/.res/qVRMeulPHB.png)

## Requirements

- Windows 10 ( Windows 11 wasn't tested, as internet says `DeskBand` api was removed due to fully rewritten task bar )
- Visual Studio with the "Desktop development with C++" workload.
- Windows SDK that ships C++/WinRT projection headers
  (`Include\<version>\cppwinrt\winrt\Windows.Media.Control.h`).
  The build finds them automatically; override with
  `-DCPPWINRT_INCLUDE_DIR=<sdk>/Include/<version>/cppwinrt` if needed.
- CMake 3.20+.

## Build

```powershell
cmake --preset x64
cmake --build build/x64 --config Debug
```

The DLL is produced at `build/x64/Debug/DeskBandPlayback.dll`.
Release: `cmake --build build/x64 --config Release`.

## Install

The DLL registers itself per user (HKCU), so run `install.bat` or 

```powershell
regsvr32 build\x64\Debug\DeskBandPlayback.dll
```

## Run

Right-click the taskbar, open **Toolbars** and enable **DeskBand Playback**.
The band may only appear after opening the Toolbars menu a second time.

If nothing is playing, the band shows "Nothing playing" with a music-note
placeholder.

## Controls

| Area                | Action              |
| ------------------- | ------------------- |
| Left arrow button   | Previous track      |
| Centre button       | Play / pause        |
| Right arrow button  | Next track          |

## Reload after rebuilding

Explorer keeps the DLL loaded while the toolbar is enabled, so the linker
cannot overwrite it. Either:

1. Disable the toolbar, rebuild, then enable it again, or
2. Restart Explorer: `taskkill /f /im explorer.exe & start explorer.exe`.

## Uninstall

```powershell
regsvr32 /u build\x64\Debug\DeskBandPlayback.dll
```

or `uninstall.bat`

Then disable the toolbar in the taskbar menu.

## Project layout

| File               | Purpose                                                        |
| ------------------ | -------------------------------------------------------------- |
| `DeskBand.h/.cpp`  | COM desk band object, window, painting, input and hit testing. |
| `MediaSession.h/.cpp` | SMTC polling worker (C++/WinRT) and playback snapshots.    |
| `Renderer.h/.cpp`  | GDI+ card rendering, album art, text and controls.             |
| `ClassFactory.*`   | COM class factory.                                             |
| `DllMain.cpp`      | DLL exports and per-user COM registration.                     |
| `CMakeLists.txt`   | Build, C++/WinRT include discovery and linking.                |

# todo
- custom themes creation
- edit layout
- ( maybe ? ) integrate discord rpc
- localization
