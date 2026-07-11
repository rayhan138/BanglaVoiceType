# Bangla Voice Typing Keyboard (বাংলা ভয়েস টাইপিং)

![](https://komarev.com/normal-badge/?username=rayhan138-BanglaVoiceType&label=Repository+Views&color=blue)

A ultra-lightweight native Windows desktop application (~2-5MB) that converts spoken Bangla into text and automatically pastes it into **any** active application.

## ✨ Features

- 🎤 **Voice to Bangla Text** — Speak in Bangla, get accurate text
- 📋 **Auto-paste anywhere** — Text auto-pastes into WhatsApp, Discord, Google, Notepad, etc.
- ⌨️ **Global Hotkey** — Press `Alt+X` from anywhere to start/stop recording
- 🚀 **Ultra-lightweight** — ~2-5MB native binary, < 10MB RAM
- 🌐 **Dual STT Engine** — Groq Whisper (primary) + Google (fallback)
- 🔒 **Secure** — API key stored locally, audio never saved to disk

## 🚀 Quick Start

### 1. Setup
1. Get a free Groq API key from [console.groq.com](https://console.groq.com)
2. Paste your key in `config.txt`:
   ```
   GROQ_API_KEY=gsk_your_key_here
   ```

### 2. Run
1. Double-click `BanglaVoiceTyping.exe`
2. A small floating window appears (always on top)
3. Click on any app (WhatsApp, Discord, Notepad, etc.)
4. Press `Alt+X` → speak in Bangla → press `Alt+X` again
5. Text auto-pastes into the active app! 🎉

## 🔨 Build from Source

### Requirements
- Windows 10/11 (x64)
- Visual Studio 2022 (with "Desktop development with C++" workload)
- CMake 3.15+

### Build
```bash
# Option 1: One-click build
build.bat

# Option 2: CMake
mkdir build && cd build
cmake .. -G "Visual Studio 17 2022" -A x64
cmake --build . --config Release
```

### Output
```
bin/Release/BanglaVoiceTyping.exe
```

## 📁 Project Structure

```
├── CMakeLists.txt          # Build configuration
├── build.bat               # One-click build script
├── config.txt              # User settings (API key, hotkey)
├── README.md               # This file
├── docs/
│   ├── IMPLEMENTATION.md   # How it works (STT pipeline, APIs)
│   └── ARCHITECTURE.md     # Code structure (classes, threading)
├── src/                    # Source code
│   ├── main.cpp            # Entry point
│   ├── app.h/cpp           # Application controller
│   ├── ui.h/cpp            # Win32 floating window
│   ├── recorder.h/cpp      # Microphone capture (miniaudio)
│   ├── transcriber.h/cpp   # STT engine (Groq + Google)
│   ├── paster.h/cpp        # Clipboard + auto-paste
│   ├── config.h/cpp        # Configuration loader
│   └── wav_utils.h         # WAV encoder (header-only)
├── include/                # Third-party (header-only)
│   ├── miniaudio.h         # Audio I/O library
│   └── json.hpp            # JSON parser
└── resources/              # Windows resources
    ├── app.rc              # Resource script
    └── app.manifest        # DPI-awareness manifest
```

## ⚙️ Configuration

Edit `config.txt`:

| Key | Default | Description |
|-----|---------|-------------|
| `GROQ_API_KEY` | (none) | Your Groq API key |
| `HOTKEY` | `Alt+X` | Global hotkey |
| `AUTO_PASTE` | `true` | Auto-paste into active app |
| `STT_ENGINE` | `auto` | `groq`, `google`, or `auto` |

## 📄 License

MIT License — Free for personal and commercial use.