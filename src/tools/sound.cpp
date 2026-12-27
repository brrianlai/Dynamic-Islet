// Timer and reminder sound
//
// Windows' PlaySound has no volume, so below 100% the sound file is read, made quieter, and played from memory.
namespace Tools {

// A sound file can be large, and a stop must not overtake the sound it is for. Nothing else holds up an alarm here.
WorkQueue g_soundWork;

// In place. False if it isn't plain PCM or float audio, or is cut short.
bool ScaleWav(std::vector<uint8_t>& wav, float gain) {
    auto u16 = [&](size_t at) { return static_cast<uint32_t>(wav[at] | (wav[at + 1] << 8)); };
    auto u32 = [&](size_t at) { return u16(at) | (u16(at + 2) << 16); };
    if (wav.size() < 12 || std::memcmp(wav.data(), "RIFF", 4) != 0 || std::memcmp(wav.data() + 8, "WAVE", 4) != 0) return false;
    uint32_t format = 0, bits = 0;
    for (size_t at = 12; at + 8 <= wav.size();) {
        const size_t body = at + 8, left = wav.size() - body;
        const size_t size = u32(at + 4);
        if (std::memcmp(wav.data() + at, "fmt ", 4) == 0) {
            if (size < 16 || size > left) return false;
            format = u16(body);
            bits = u16(body + 14);
            if (format == 0xFFFE && size >= 26) format = u16(body + 24);   // "extensible": the real one is in its id
        } else if (std::memcmp(wav.data() + at, "data", 4) == 0) {
            const bool pcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
            const bool floats = format == 3 && bits == 32;
            if (!pcm && !floats) return false;
            const size_t step = bits / 8, end = body + std::min(size, left) / step * step;
            for (size_t i = body; i < end; i += step) {
                uint8_t* p = wav.data() + i;
                if (floats) {
                    float v;
                    std::memcpy(&v, p, 4);
                    v *= gain;
                    std::memcpy(p, &v, 4);
                } else if (bits == 8) {
                    *p = static_cast<uint8_t>(128 + std::lround((*p - 128) * gain));   // 8-bit audio rests at 128
                } else {
                    // Read into the top bytes of an int32, so the sign comes along.
                    uint32_t raw = 0;
                    for (size_t b = 0; b < step; ++b) raw |= static_cast<uint32_t>(p[b]) << (8 * (4 - step + b));
                    raw = static_cast<uint32_t>(static_cast<int32_t>(static_cast<double>(static_cast<int32_t>(raw)) * gain));
                    for (size_t b = 0; b < step; ++b) p[b] = static_cast<uint8_t>(raw >> (8 * (4 - step + b)));
                }
            }
            return true;
        }
        if (size > left) break;
        at = body + size + (size & 1);   // chunks are padded to an even length
    }
    return false;
}

// From Windows' sound settings; empty for "(None)".
std::wstring SoundFileFor(const wchar_t* alias) {
    const std::wstring key = std::format(L"AppEvents\\Schemes\\Apps\\.Default\\{}\\.Current", alias);
    wchar_t path[1024] = {};
    DWORD size = sizeof(path);
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, path, &size) != ERROR_SUCCESS) return {};
    return path;
}

std::vector<uint8_t> ReadSoundFile(const std::wstring& path) {
    const auto bytes = ReadWholeFile(path, 64 * 1024 * 1024);
    return bytes ? std::vector<uint8_t>(bytes->begin(), bytes->end()) : std::vector<uint8_t>();
}

void StopToolSound() { PlaySoundW(nullptr, nullptr, 0); }

// One of the sounds that come with Windows, by the name of its file. Empty for "windows", or if it isn't there.
std::wstring WindowsSound(const std::wstring& name) {
    if (name.empty() || name == L"windows") return {};
    wchar_t folder[MAX_PATH] = {};
    if (!GetWindowsDirectoryW(folder, MAX_PATH)) return {};
    const std::wstring path = std::format(L"{}\\Media\\{}.wav", folder, name);
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ? path : std::wstring();
}

// The sound chosen in the settings: one of Windows', or the one Windows itself has set for alarms or reminders
// (Settings > System > Sound > More sound settings > Sounds), or else its default notification sound. Silent when
// turned off, or during Do Not Disturb when asked to be. On g_soundWork only.
void PlayToolSound(const Settings& settings, bool timer) {
    if (!settings.toolSound || settings.toolVolume <= 0) return;
    if (settings.notificationRespectDnD && g_isDnDActive.load()) return;
    // A reminder doesn't interrupt a timer's alarm.
    const DWORD how = SND_ASYNC | SND_NODEFAULT | (timer ? 0 : SND_NOSTOP);
    const std::wstring chosen = WindowsSound(timer ? settings.timerSound : settings.reminderSound);
    const wchar_t* aliases[] = {timer ? L"Notification.Looping.Alarm" : L"Notification.Reminder", L"Notification.Default"};
    if (settings.toolVolume < 100) {
        static std::vector<uint8_t> s_playing;   // Windows reads from it for as long as the sound plays
        if (timer) StopToolSound();
        const float level = settings.toolVolume / 100.0f;
        for (const std::wstring& file : {chosen, SoundFileFor(aliases[0]), SoundFileFor(aliases[1])}) {
            std::vector<uint8_t> next = ReadSoundFile(file);
            // Squared, because loudness isn't heard in a straight line: 50% should sound about half as loud.
            if (next.empty() || !ScaleWav(next, level * level)) continue;
            if (PlaySoundW(reinterpret_cast<LPCWSTR>(next.data()), nullptr, SND_MEMORY | how)) s_playing = std::move(next);
            return;
        }
        Wh_Log(L"Couldn't change the volume of the sound; playing it as it is");
    }
    if (!chosen.empty() && PlaySoundW(chosen.c_str(), nullptr, SND_FILENAME | how)) return;
    for (const wchar_t* alias : aliases) {
        if (PlaySoundW(alias, nullptr, SND_ALIAS | how)) return;
    }
}

}
