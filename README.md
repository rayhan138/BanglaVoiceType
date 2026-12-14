# Bangla Voice Typing Keyboard (বাংলা ভয়েস টাইপিং)

![](https://komarev.com/normal-badge/?username=rayhan138-BanglaVoiceType&label=Repository+Views&color=blue)

A lightweight native Windows desktop app for dictating Bangla or English into the active application.

## Features

- **Two dictation modes:** Bangla and English.
- **Global shortcuts:** `Alt+X` starts/stops dictation; `Alt+Z` switches language.
- **Automatic output:** paste into the active app, or copy to the clipboard when auto-paste is disabled.
- **Quiet completion cues:** choose from three short sounds, preview them, or turn the cue off.
- **Floating window:** always-on-top panel, live recording state, system-tray controls.
- **Launch at sign-in:** optional per-user Windows startup setting.
- **Installable distribution:** Inno Setup definition creates a normal Windows installer; the app is not distributed as a portable bundle.

Speech recognition requires an internet connection. Audio is processed in memory and sent to the selected speech provider over HTTPS; it is not written to a local audio file.

## Install and first run

Install `BanglaVoiceTyping-Setup-1.0.2.exe`, then launch the app from the Start Menu. Add the Groq key for English and, optionally, a Gemini key for Bangla in Settings. The app can fall back to Google's speech service when Gemini is disabled.

API keys are stored in Windows Credential Manager. Preferences are stored under `%LOCALAPPDATA%\BanglaVoiceTyping\config.txt`. **Never commit API keys or include them in screenshots.**

## Build from source

### Requirements

- Windows 10/11 x64
- Visual Studio 2022 with the **Desktop development with C++** workload
- CMake 3.15 or later
- Inno Setup 6 to compile the installer

### Build the application

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The executable is written to `bin/Release/BanglaVoiceTyping.exe`.

### Build the installer

After building the app, run `build_installer.bat`. It compiles `installer/BanglaVoiceTyping.iss` with Inno Setup 6 and writes the installer to `dist/`.

## Project structure

```text
├── CMakeLists.txt             # Windows C++ build configuration
├── build.bat                  # One-click application build
├── build_installer.bat        # Builds the Windows installer
├── installer/
│   └── BanglaVoiceTyping.iss  # Installable Windows setup definition
├── docs/                      # Architecture and implementation notes
├── fonts/                     # Embedded Bangla and Latin fonts
├── include/                   # Header-only third-party libraries
├── resources/                 # Windows icon, manifest and resource script
└── src/
    ├── app.cpp / app.h        # Application state and workflow
    ├── config.cpp / config.h  # Preferences and credential-store access
    ├── notification_sound.*   # Completion cue generation and playback
    ├── recorder.*             # Microphone capture via miniaudio
    ├── transcriber.*           # Groq, Gemini and Google speech services
    ├── paster.*                # Clipboard and auto-paste
    └── ui.cpp / ui.h          # Floating Win32/GDI+ interface
```

The current application is Windows-only. A future macOS build will use `Option+X` to start/stop dictation and `Option+Z` to switch language (the Mac name for the same modifier); it will require a separate platform implementation for the UI, global shortcuts, clipboard/paste, settings storage and packaging.
