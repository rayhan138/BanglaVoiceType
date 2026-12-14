/// @file config.cpp
/// @brief Loads per-user preferences and securely stored API credentials.
/// @details Preferences use a key-value file under Local AppData. API keys are
///          kept in Windows Credential Manager and are never written to that file.

#include "config.h"

#include <fstream>
#include <string>
#include <algorithm>
#include <cctype>
#include <iterator>
#include <exception>

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <Windows.h>
#include <wincred.h>

namespace {
constexpr wchar_t GROQ_CREDENTIAL_TARGET[] = L"BanglaVoiceTyping/GroqApiKey";
constexpr wchar_t GEMINI_CREDENTIAL_TARGET[] = L"BanglaVoiceTyping/GeminiApiKey";
constexpr int CURRENT_WELCOME_VERSION = 5;

bool ReadCredential(const wchar_t* target, std::string& value) {
    PCREDENTIALW credential = nullptr;
    if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &credential)) {
        return false;
    }

    if (credential->CredentialBlob && credential->CredentialBlobSize > 0) {
        const char* bytes = reinterpret_cast<const char*>(credential->CredentialBlob);
        value.assign(bytes, credential->CredentialBlobSize);
    } else {
        value.clear();
    }
    CredFree(credential);
    return true;
}

bool WriteCredential(const wchar_t* target, const std::string& value) {
    if (value.empty()) {
        if (CredDeleteW(target, CRED_TYPE_GENERIC, 0)) {
            return true;
        }
        return GetLastError() == ERROR_NOT_FOUND;
    }

    CREDENTIALW credential = {};
    credential.Type = CRED_TYPE_GENERIC;
    credential.TargetName = const_cast<LPWSTR>(target);
    credential.CredentialBlobSize = static_cast<DWORD>(value.size());
    credential.CredentialBlob = reinterpret_cast<LPBYTE>(
        const_cast<char*>(value.data()));
    credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
    credential.UserName = const_cast<LPWSTR>(L"API key");
    return CredWriteW(&credential, 0) != FALSE;
}
}

/// @brief Loads preferences and API keys from their user-scoped stores.
/// @param filePath Absolute path to the preferences file.
/// @return true if preferences or credentials were loaded, false otherwise.
/// @note This method should be called from the main thread during app startup.
///       Missing keys retain their default values. A missing file is logged
///       but not treated as a fatal error — the app will use defaults.
bool Config::LoadFromFile(const std::wstring& filePath) {
    m_filePath = filePath;
    std::ifstream file(filePath);
    bool loadedFile = file.is_open();

    if (!loadedFile) {
        OutputDebugStringW(L"[Config] No settings file found yet; using defaults.\n");
    } else {
        std::string line;
        int lineNumber = 0;

        while (std::getline(file, line)) {
            ++lineNumber;
            if (lineNumber == 1 && line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF) {
                line = line.substr(3);
            }

            line = Trim(line);
            if (!line.empty() && line[0] != '#') {
                ParseLine(line);
            }
        }
    }

    const bool hasStoredGroq = ReadCredential(GROQ_CREDENTIAL_TARGET, m_groqApiKey);
    const bool hasStoredGemini = ReadCredential(GEMINI_CREDENTIAL_TARGET, m_geminiApiKey);

    // Migrate legacy plaintext keys from config.txt into Windows Credential Manager.
    bool migratedLegacyKeys = false;
    if (!hasStoredGroq && !m_groqApiKey.empty()) {
        migratedLegacyKeys |= WriteCredential(GROQ_CREDENTIAL_TARGET, m_groqApiKey);
    }
    if (!hasStoredGemini && !m_geminiApiKey.empty()) {
        migratedLegacyKeys |= WriteCredential(GEMINI_CREDENTIAL_TARGET, m_geminiApiKey);
    }
    if (migratedLegacyKeys) {
        Save();
    }

    OutputDebugStringW(L"[Config] Settings loaded. API key values are not logged.\n");
    return loadedFile || hasStoredGroq || hasStoredGemini;
}

/// @brief Gets the default per-user preferences path.
/// @return Absolute path under the current user's Local AppData directory.
std::wstring Config::GetDefaultConfigPath() {
    wchar_t localAppData[MAX_PATH] = {};
    const DWORD length = GetEnvironmentVariableW(
        L"LOCALAPPDATA", localAppData, static_cast<DWORD>(std::size(localAppData)));

    if (length > 0 && length < std::size(localAppData)) {
        std::wstring directory(localAppData, length);
        directory += L"\\BanglaVoiceTyping";
        if (!CreateDirectoryW(directory.c_str(), nullptr) &&
            GetLastError() != ERROR_ALREADY_EXISTS) {
            OutputDebugStringW(L"[Config] Could not create the per-user settings folder.\n");
        }
        return directory + L"\\config.txt";
    }

    OutputDebugStringW(L"[Config] LOCALAPPDATA unavailable; falling back beside the executable.\n");
    wchar_t exePath[MAX_PATH] = {};
    const DWORD exeLength = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (exeLength == 0 || exeLength >= MAX_PATH) {
        return L"config.txt";
    }

    std::wstring path(exePath, exeLength);
    const size_t lastSlash = path.find_last_of(L"\\/");
    if (lastSlash != std::wstring::npos) {
        path.resize(lastSlash + 1);
    }
    return path + L"config.txt";
}

// --- Accessors ---

/// @brief Gets the Groq API key.
/// @return The API key string, or empty string if not configured.
std::string Config::GetGroqApiKey() const {
    return m_groqApiKey;
}

/// @brief Gets the configured hotkey string.
/// @return Hotkey string like "Alt+X".
std::wstring Config::GetHotkey() const {
    return m_hotkey;
}

/// @brief Checks if auto-paste is enabled.
/// @return true if text should be auto-pasted after transcription.
bool Config::IsAutoPasteEnabled() const {
    return m_autoPaste;
}

/// @brief Gets the configured STT engine preference.
/// @return "groq", "google", or "auto".
std::string Config::GetSTTEngine() const {
    return m_sttEngine;
}

/// @brief Checks if a valid Groq API key is configured.
/// @return true if the API key is non-empty and starts with "gsk_".
bool Config::HasGroqApiKey() const {
    // Groq API keys always start with "gsk_" and have significant length
    if (m_groqApiKey.size() < 5) {
        return false;
    }
    return m_groqApiKey.substr(0, 4) == "gsk_";
}

/// @brief Gets the Gemini API key.
/// @return The API key string, or empty string if not configured.
std::string Config::GetGeminiApiKey() const {
    return m_geminiApiKey;
}

/// @brief Checks if a valid Gemini API key is configured.
/// @return true if the API key is non-empty.
bool Config::HasGeminiApiKey() const {
    return !m_geminiApiKey.empty();
}

bool Config::IsCompletionSoundEnabled() const {
    return m_completionSoundEnabled;
}

int Config::GetCompletionSound() const {
    return m_completionSound;
}

void Config::SetCompletionSoundEnabled(bool enabled) {
    m_completionSoundEnabled = enabled;
}

void Config::SetCompletionSound(int preset) {
    if (preset == 0) {
        m_completionSound = 0;
    }
}

// --- Private Helpers ---

/// @brief Trims leading and trailing whitespace from a string.
/// @param str The input string.
/// @return A new string with whitespace removed from both ends.
std::string Config::Trim(const std::string& str) {
    auto start = std::find_if_not(str.begin(), str.end(), [](unsigned char ch) {
        return std::isspace(ch);
    });

    auto end = std::find_if_not(str.rbegin(), str.rend(), [](unsigned char ch) {
        return std::isspace(ch);
    }).base();

    if (start >= end) {
        return "";
    }

    return std::string(start, end);
}

/// @brief Parses a single "KEY=VALUE" line from the configuration file.
/// @param line A trimmed, non-empty, non-comment line from config.txt.
/// @note Recognized keys: GROQ_API_KEY, HOTKEY, AUTO_PASTE, STT_ENGINE.
///       Unrecognized keys are silently ignored (forward-compatible).
void Config::ParseLine(const std::string& line) {
    // Find the '=' delimiter
    size_t eqPos = line.find('=');
    if (eqPos == std::string::npos) {
        OutputDebugStringW(L"[Config] WARNING: Skipping malformed line (no '=')\n");
        return;
    }

    std::string key   = Trim(line.substr(0, eqPos));
    std::string value = Trim(line.substr(eqPos + 1));

    if (key.empty()) {
        OutputDebugStringW(L"[Config] WARNING: Skipping line with empty key.\n");
        return;
    }

    // --- Match known configuration keys ---

    if (key == "GROQ_API_KEY") {
        m_groqApiKey = value;
    }
    else if (key == "GEMINI_API_KEY") {
        m_geminiApiKey = value;
    }
    else if (key == "HOTKEY") {
        // Convert narrow ASCII value to wide string for hotkey storage
        if (!value.empty()) {
            m_hotkey = std::wstring(value.begin(), value.end());
        }
    }
    else if (key == "AUTO_PASTE") {
        // Case-insensitive comparison for boolean value
        std::string lower = value;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (lower == "true" || lower == "1" || lower == "yes") {
            m_autoPaste = true;
        } else if (lower == "false" || lower == "0" || lower == "no") {
            m_autoPaste = false;
        } else {
            OutputDebugStringW(L"[Config] WARNING: Invalid AUTO_PASTE value, using default (true).\n");
        }
    }
    else if (key == "STT_ENGINE") {
        // Validate engine name
        std::string lower = value;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (lower == "groq" || lower == "google" || lower == "gemini" || lower == "auto") {
            m_sttEngine = lower;
        } else {
            OutputDebugStringW(L"[Config] WARNING: Invalid STT_ENGINE value, using default (auto).\n");
        }
    }
    else if (key == "USE_GEMINI_API") {
        std::string lower = value;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (lower == "true" || lower == "1" || lower == "yes") {
            m_useGemini = true;
        } else if (lower == "false" || lower == "0" || lower == "no") {
            m_useGemini = false;
        }
    }
    else if (key == "WELCOME_SHOWN") {
        std::string lower = value;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        m_welcomeShown = lower == "true" || lower == "1" || lower == "yes";
    }
    else if (key == "WELCOME_VERSION") {
        try {
            m_welcomeVersion = (std::max)(0, std::stoi(value));
        } catch (const std::exception&) {
            m_welcomeVersion = 0;
        }
    }
    else if (key == "COMPLETION_SOUND_ENABLED") {
        std::string lower = value;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == "true" || lower == "1" || lower == "yes") {
            m_completionSoundEnabled = true;
        } else if (lower == "false" || lower == "0" || lower == "no") {
            m_completionSoundEnabled = false;
        }
    }
    else if (key == "COMPLETION_SOUND") {
        if (value == "0" || value == "1" || value == "2") {
            m_completionSound = 0;
        }
    }
    // Unrecognized keys are silently ignored for forward-compatibility
}

void Config::SetGroqApiKey(const std::string& key) {
    m_groqApiKey = key;
}

void Config::SetGeminiApiKey(const std::string& key) {
    m_geminiApiKey = key;
}

bool Config::IsGeminiEnabled() const {
    return m_useGemini;
}

void Config::SetGeminiEnabled(bool enable) {
    m_useGemini = enable;
}

bool Config::HasSeenWelcome() const {
    return m_welcomeVersion >= CURRENT_WELCOME_VERSION;
}

void Config::SetWelcomeShown(bool shown) {
    m_welcomeShown = shown;
    m_welcomeVersion = shown ? CURRENT_WELCOME_VERSION : 0;
}

bool Config::Save() {
    if (m_filePath.empty()) return false;
    if (!WriteCredential(GROQ_CREDENTIAL_TARGET, m_groqApiKey) ||
        !WriteCredential(GEMINI_CREDENTIAL_TARGET, m_geminiApiKey)) {
        OutputDebugStringW(L"[Config] Could not save API keys to Windows Credential Manager.\n");
        return false;
    }

    std::ofstream out(m_filePath);
    if (!out.is_open()) return false;

    out << "# Bangla Voice Typing Keyboard preferences\n";
    out << "# API keys are stored separately in Windows Credential Manager.\n\n";
    out << "STT_ENGINE=" << m_sttEngine << "\n";
    out << "USE_GEMINI_API=" << (m_useGemini ? "true" : "false") << "\n";
    out << "WELCOME_SHOWN=" << (m_welcomeShown ? "true" : "false") << "\n";
    out << "WELCOME_VERSION=" << m_welcomeVersion << "\n";
    out << "HOTKEY=Alt+X\n";
    out << "AUTO_PASTE=" << (m_autoPaste ? "true" : "false") << "\n";
    out << "COMPLETION_SOUND_ENABLED=" << (m_completionSoundEnabled ? "true" : "false") << "\n";
    out << "COMPLETION_SOUND=" << m_completionSound << "\n";

    return out.good();
}
