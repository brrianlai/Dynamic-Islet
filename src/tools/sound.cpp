// Timer and reminder sound
//
// Windows' PlaySound has no volume, so the sound file is read, made quieter, and played from memory.
namespace Tools {

// A sound file can be large, and a stop must not overtake the sound it is for. Nothing else holds up an alarm here.
WorkQueue g_soundWork;
// @testing
int (*g_pretendSound)(bool timer) = nullptr;   // plays nothing, and says how long it takes
// @end testing

// Where the audio is in a .wav file, and what it is.
struct WavAudio {
	uint32_t format = 0, bits = 0, bytesPerSecond = 0;
	size_t at = 0, size = 0;
	int LengthMs() const { return bytesPerSecond ? static_cast<int>(size * 1000ull / bytesPerSecond) : 0; }
};
std::optional<WavAudio> FindAudio(const std::vector<uint8_t>& wav) {
	auto u16 = [&](size_t at) { return static_cast<uint32_t>(wav[at] | (wav[at + 1] << 8)); };
	auto u32 = [&](size_t at) { return u16(at) | (u16(at + 2) << 16); };
	if (wav.size() < 12 || std::memcmp(wav.data(), "RIFF", 4) != 0 || std::memcmp(wav.data() + 8, "WAVE", 4) != 0) return {};
	WavAudio found;
	for (size_t at = 12; at + 8 <= wav.size();) {
		const size_t body = at + 8, left = wav.size() - body;
		const size_t size = u32(at + 4);
		if (std::memcmp(wav.data() + at, "fmt ", 4) == 0) {
			if (size < 16 || size > left) return {};
			found.format = u16(body);
			found.bytesPerSecond = u32(body + 8);
			found.bits = u16(body + 14);
			if (found.format == 0xFFFE && size >= 26) found.format = u16(body + 24);   // "extensible": the real one is in its id
		} else if (std::memcmp(wav.data() + at, "data", 4) == 0) {
			found.at = body;
			found.size = std::min(size, left);
			return found;
		}
		if (size > left) break;
		at = body + size + (size & 1);   // chunks are padded to an even length
	}
	return {};
}

// In place. False if it isn't plain PCM or float audio, or is cut short.
bool ScaleWav(std::vector<uint8_t>& wav, float gain) {
	const auto found = FindAudio(wav);
	if (!found) return false;
	const bool pcm = found->format == 1 && (found->bits == 8 || found->bits == 16 || found->bits == 24 || found->bits == 32);
	const bool floats = found->format == 3 && found->bits == 32;
	if (!pcm && !floats) return false;
	const size_t step = found->bits / 8, end = found->at + found->size / step * step;
	for (size_t i = found->at; i < end; i += step) {
		uint8_t* p = wav.data() + i;
		if (floats) {
			float v;
			std::memcpy(&v, p, 4);
			v *= gain;
			std::memcpy(p, &v, 4);
		} else if (found->bits == 8) {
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
	// As a string: std::format takes all of an array, with the zeros after its text.
	const std::wstring path = std::format(L"{}\\Media\\{}.wav", std::wstring(folder), name);
	return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ? path : std::wstring();
}

// The sound chosen in the settings: one of Windows', or the one Windows itself has set for alarms or reminders
// (Settings > System > Sound > More sound settings > Sounds), or else its default notification sound. Silent when
// turned off, or during Do Not Disturb when asked to be. Returns how long it plays, or 0 if it is silent or nobody knows.
int PlayToolSound(const Settings& settings, bool timer) {
	// @testing
	if (g_pretendSound) return g_pretendSound(timer);
	// @end testing
	if (!settings.toolSound || settings.toolVolume <= 0) return 0;
	if (settings.notificationRespectDnD && g_isDnDActive.load()) return 0;
	static std::vector<uint8_t> s_playing;   // Windows reads from it for as long as the sound plays
	// A reminder doesn't interrupt a timer's alarm.
	const DWORD how = SND_ASYNC | SND_NODEFAULT | (timer ? 0 : SND_NOSTOP);
	const wchar_t* aliases[] = {timer ? L"Notification.Looping.Alarm" : L"Notification.Reminder", L"Notification.Default"};
	if (timer) StopToolSound();
	const float level = settings.toolVolume / 100.0f;
	for (const std::wstring& file : {WindowsSound(timer ? settings.timerSound : settings.reminderSound), SoundFileFor(aliases[0]), SoundFileFor(aliases[1])}) {
		std::vector<uint8_t> next = ReadSoundFile(file);
		// Squared, because loudness isn't heard in a straight line: 50% should sound about half as loud.
		if (next.empty() || (settings.toolVolume < 100 && !ScaleWav(next, level * level))) continue;
		if (!PlaySoundW(reinterpret_cast<LPCWSTR>(next.data()), nullptr, SND_MEMORY | how)) continue;
		s_playing = std::move(next);
		const auto audio = FindAudio(s_playing);
		return audio ? audio->LengthMs() : 0;
	}
	Wh_Log(L"Couldn't play the sound from memory; leaving it to Windows");
	for (const wchar_t* alias : aliases) {
		if (PlaySoundW(alias, nullptr, SND_ALIAS | how)) break;
	}
	return 0;
}

// A timer's alarm, which plays its sound again for as long as the settings say. The last one plays to its end.
// On g_soundWork only.
struct Alarm {
	bool on = false;
	int number = 0;   // of the newest one, as one that was stopped may still be waiting to play again
	double since = 0.0;
} g_alarm;

void RingAlarm();
Task<> RingAgain(int alarm, int ms) {
	if (co_await Pause(ms)) co_return;
	g_soundWork.Post([alarm] {
		if (!g_alarm.on || g_alarm.number != alarm) return;
		const int most = CurrentSettings()->alarmSec;
		g_alarm.on = most < 0 || NowSeconds() - g_alarm.since < most;
		if (g_alarm.on) RingAlarm();
	});
}
void RingAlarm() {
	constexpr int kStartsLateMs = 150;   // so that the next one doesn't cut the end off
	const int ms = PlayToolSound(*CurrentSettings(), true);
	g_alarm.on = ms > 0 && Tasks::Run(RingAgain(g_alarm.number, ms + kStartsLateMs));
}

void StartSound(bool timer) {
	if (timer) {
		++g_alarm.number;
		g_alarm.since = NowSeconds();
		RingAlarm();
	} else if (!g_alarm.on) {
		PlayToolSound(*CurrentSettings(), false);
	}
}
void Silence() {
	g_alarm.on = false;
	StopToolSound();
}

}
