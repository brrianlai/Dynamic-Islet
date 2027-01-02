// Brightness
//
// A laptop panel goes through WMI (WmiMonitorBrightnessMethods); an external monitor through DDC/CI. It is
// the screen the island is on that changes. It runs in the background: DDC/CI calls take tens of ms.
namespace Devices {

namespace Brightness {
// The level to set next. Only the newest: a drag sends many, and DDC/CI can't keep up.
class Wanted {
   public:
	struct Level { int level = 0; HMONITOR screen = nullptr; };   // the screen the island was on
	void Ask(Level level) {
		std::lock_guard lock(mutex_);
		next_ = level;
	}
	std::optional<Level> Take() {
		std::lock_guard lock(mutex_);
		return std::exchange(next_, std::nullopt);
	}
	bool Waiting() {
		std::lock_guard lock(mutex_);
		return next_.has_value();
	}

   private:
	std::mutex mutex_;
	std::optional<Level> next_;
} wanted;
std::atomic<bool> refresh{true};
Signal wake;

wil::unique_bstr Bstr(const wchar_t* s) { return wil::unique_bstr(SysAllocString(s)); }

ComPtr<IWbemServices> ConnectWmi() {
	ComPtr<IWbemLocator> locator;
	ComPtr<IWbemServices> services;
	if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator,
								reinterpret_cast<void**>(locator.GetAddressOf())))) {
		return nullptr;
	}
	if (FAILED(locator->ConnectServer(Bstr(L"ROOT\\WMI").get(), nullptr, nullptr, nullptr, WBEM_FLAG_CONNECT_USE_MAX_WAIT, nullptr, nullptr, &services))) {
		return nullptr;
	}
	CoSetProxyBlanket(services.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
					  RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
	return services;
}

ComPtr<IWbemClassObject> FirstOf(IWbemServices* services, const wchar_t* query) {
	ComPtr<IEnumWbemClassObject> e;
	if (FAILED(services->ExecQuery(Bstr(L"WQL").get(), Bstr(query).get(), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
								   nullptr, &e)) || !e) {
		return nullptr;
	}
	ComPtr<IWbemClassObject> obj;
	ULONG got = 0;
	if (FAILED(e->Next(2000, 1, &obj, &got)) || got == 0) return nullptr;
	return obj;
}

bool WmiRead(IWbemServices* services, int* out) {
	ComPtr<IWbemClassObject> obj = FirstOf(services, L"SELECT CurrentBrightness FROM WmiMonitorBrightness");
	if (!obj) return false;
	wil::unique_variant v;
	const bool ok = SUCCEEDED(obj->Get(L"CurrentBrightness", 0, &v, nullptr, nullptr)) && (v.vt == VT_UI1 || v.vt == VT_I4);
	if (ok) *out = v.vt == VT_UI1 ? v.bVal : v.lVal;
	return ok;
}

bool WmiWrite(IWbemServices* services, int value) {
	ComPtr<IWbemClassObject> instance = FirstOf(services, L"SELECT * FROM WmiMonitorBrightnessMethods");
	if (!instance) return false;
	wil::unique_variant path;
	if (FAILED(instance->Get(L"__PATH", 0, &path, nullptr, nullptr)) || path.vt != VT_BSTR) return false;
	ComPtr<IWbemClassObject> cls, inSig, in;
	bool ok = SUCCEEDED(services->GetObject(Bstr(L"WmiMonitorBrightnessMethods").get(), 0, nullptr, &cls, nullptr)) &&
			  SUCCEEDED(cls->GetMethod(L"WmiSetBrightness", 0, &inSig, nullptr)) && inSig &&
			  SUCCEEDED(inSig->SpawnInstance(0, &in));
	if (ok) {
		wil::unique_variant timeout, level;
		timeout.vt = VT_I4;
		timeout.lVal = 1;
		level.vt = VT_UI1;
		level.bVal = static_cast<BYTE>(std::clamp(value, 0, 100));
		ok = SUCCEEDED(in->Put(L"Timeout", 0, &timeout, 0)) && SUCCEEDED(in->Put(L"Brightness", 0, &level, 0)) &&
			 SUCCEEDED(services->ExecMethod(path.bstrVal, Bstr(L"WmiSetBrightness").get(), 0, nullptr, in.Get(), nullptr, nullptr));
	}
	return ok;
}

// A monitor's own steps, and percent of them.
struct Steps {
	DWORD low = 0, high = 100;
	int Percent(DWORD raw) const { return static_cast<int>(((raw - low) * 100 + (high - low) / 2) / (high - low)); }
	DWORD Raw(int percent) const { return low + ((high - low) * static_cast<DWORD>(percent) + 50) / 100; }
};
// An external monitor, over DDC/CI.
class Ddc {
   public:
	Ddc() = default;
	Ddc(const Ddc&) = delete;
	Ddc& operator=(const Ddc&) = delete;
	~Ddc() { Close(); }
	void Close() {
		if (!monitors_.empty()) DestroyPhysicalMonitors(static_cast<DWORD>(monitors_.size()), monitors_.data());
		monitors_.clear();
	}
	// 0..100. Nothing if it doesn't answer.
	std::optional<int> Read(HMONITOR monitor) {
		if (!monitors_.empty()) {
			if (const auto level = Ask()) return level;
		}
		Open(monitor);   // what was open may be from before the screens changed
		const auto level = Ask();
		if (!level) Close();
		return level;
	}
	void Set(int percent) const {
		for (const PHYSICAL_MONITOR& m : monitors_) SetMonitorBrightness(m.hPhysicalMonitor, steps_.Raw(percent));
	}

   private:
	void Open(HMONITOR monitor) {
		Close();
		DWORD count = 0;
		if (!GetNumberOfPhysicalMonitorsFromHMONITOR(monitor, &count) || count == 0) return;
		std::vector<PHYSICAL_MONITOR> found(count);
		if (GetPhysicalMonitorsFromHMONITOR(monitor, count, found.data())) monitors_ = std::move(found);
	}
	std::optional<int> Ask() {
		DWORD now = 0;
		if (monitors_.empty() || !GetMonitorBrightness(monitors_[0].hPhysicalMonitor, &steps_.low, &now, &steps_.high)) return std::nullopt;
		if (steps_.high <= steps_.low || now < steps_.low) return std::nullopt;
		return steps_.Percent(now);
	}
	std::vector<PHYSICAL_MONITOR> monitors_;
	Steps steps_;
};

// The laptop's own panel. The connection can go stale, so what worked before is tried once more on a new one.
class Panel {
   public:
	std::optional<int> Read() {
		int percent = 0;
		if (!Twice([&](IWbemServices* services) { return WmiRead(services, &percent); })) return std::nullopt;
		return percent;
	}
	bool Set(int percent) {
		return Twice([&](IWbemServices* services) { return WmiWrite(services, percent); });
	}

   private:
	template <class Work>
	bool Twice(const Work& work) {
		if (!services_) services_ = ConnectWmi();
		if (services_ && work(services_.Get())) return worked_ = true;
		if (!worked_) return false;   // there is none, as on most desktops
		services_ = ConnectWmi();
		return worked_ = services_ && work(services_.Get());
	}
	ComPtr<IWbemServices> services_;
	bool worked_ = false;
};

enum class Way { Panel, Monitor };
// How a screen may be reached, the likelier way first. The laptop's panel is never changed in place of another screen. With
// only one, Windows may just not say that it is built in.
std::vector<Way> WaysTo(bool builtIn, bool onlyOne) {
	if (builtIn) return {Way::Panel, Way::Monitor};
	return onlyOne ? std::vector{Way::Monitor, Way::Panel} : std::vector{Way::Monitor};
}

// `known`: how many screens Windows gave details of. `listed`: how many it has, where two that show the same are one. Either can
// fail, and then it isn't sure.
bool IsOnlyScreen(size_t known, size_t listed) { return known == 1 && listed == 1; }

// The brightness of one screen at a time.
class Dimmer {
   public:
	// 0..100. Nothing if there is no way to change it.
	std::optional<int> Read(HMONITOR screen) {
		if (std::exchange(screen_, screen) != screen) {
			ddc_.Close();
			way_.reset(), worked_ = false, nextTry_ = 0.0;
		}
		if (!worked_ && NowSeconds() < nextTry_) return std::nullopt;
		const auto screens = ScreensByTheirId();
		const auto facts = screens.find(ToLowerCopy(ScreenId(screen)));
		way_.reset();
		for (const Way way : WaysTo(facts != screens.end() && facts->second.builtIn, IsOnlyScreen(screens.size(), Screens().size()))) {
			if (const auto level = way == Way::Panel ? panel_.Read() : ddc_.Read(screen)) {
				way_ = way, worked_ = true;
				return level;
			}
		}
		constexpr double kTryAgainSec = 30.0;   // asking a monitor that has never answered takes it long to say nothing
		nextTry_ = NowSeconds() + kTryAgainSec;
		return std::nullopt;
	}
	void Set(HMONITOR screen, int percent) {
		if ((screen != screen_ || !way_) && !Read(screen)) return;
		if (way_ == Way::Panel) panel_.Set(percent);
		else ddc_.Set(percent);
	}
	bool Worked() const { return worked_; }

   private:
	Panel panel_;
	Ddc ddc_;
	HMONITOR screen_ = nullptr;
	std::optional<Way> way_;
	bool worked_ = false;   // on this screen
	double nextTry_ = 0.0;
};

// What the screen really has, which needn't be what it was asked for.
Task<> Report(Dimmer& dimmer) {
	const HMONITOR screen = GetAnchorMonitor();
	auto level = dimmer.Read(screen);
	if (!level && dimmer.Worked()) {   // it may have been busy
		if (co_await Pause(200)) co_return;
		level = dimmer.Read(screen);
	}
	if (!wanted.Waiting() && screen == GetAnchorMonitor()) PostEvent(BrightnessReported{level.value_or(-1)});
}

Task<> Follow() {
	Dimmer dimmer;
	for (; !Tasks::Stopping(); co_await wake.Wait()) {   // reads the level once at the start
		if (refresh.exchange(false)) co_await Report(dimmer);
		while (const auto asked = wanted.Take()) {
			dimmer.Set(asked->screen, asked->level);
			if (co_await Pause(40)) co_return;
			if (!wanted.Waiting()) co_await Report(dimmer);
		}
	}
}

void Set(int level) {
	wanted.Ask({level, GetAnchorMonitor()});
	wake.Set();
}
void Refresh() {
	refresh = true;
	wake.Set();
}
}

}
