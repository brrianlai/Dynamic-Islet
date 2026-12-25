// Brightness
//
// A laptop panel goes through WMI (WmiMonitorBrightnessMethods); an external monitor through DDC/CI. With neither,
// the slider still moves but changes nothing. All of it runs in the background: DDC/CI calls take tens of ms.
namespace Devices {

namespace Brightness {
std::atomic<int> want{-1};         // a level waiting to be applied, -1 none
std::atomic<int> backend{0};       // 0 none, 1 laptop panel, 2 monitor over DDC/CI
std::atomic<bool> refresh{true};   // read the current level again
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

// The island's monitor, over DDC/CI.
struct Ddc {
    std::vector<PHYSICAL_MONITOR> monitors;
    DWORD low = 0, high = 100;
    Ddc() = default;
    Ddc(const Ddc&) = delete;
    Ddc& operator=(const Ddc&) = delete;
    ~Ddc() { Close(); }
    void Close() {
        if (!monitors.empty()) DestroyPhysicalMonitors(static_cast<DWORD>(monitors.size()), monitors.data());
        monitors.clear();
    }
    // Finds the monitor and reads its level, 0..100. Nothing if it doesn't answer.
    std::optional<int> Open() {
        Close();
        const HMONITOR monitor = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY);
        DWORD count = 0;
        if (!GetNumberOfPhysicalMonitorsFromHMONITOR(monitor, &count) || count == 0) return std::nullopt;
        std::vector<PHYSICAL_MONITOR> found(count);
        if (!GetPhysicalMonitorsFromHMONITOR(monitor, count, found.data())) return std::nullopt;
        monitors = std::move(found);
        DWORD now = 0;
        if (!GetMonitorBrightness(monitors[0].hPhysicalMonitor, &low, &now, &high) || high <= low || now < low) {
            Close();
            return std::nullopt;
        }
        return static_cast<int>((now - low) * 100 / (high - low));
    }
    void Set(int percent) const {
        const DWORD raw = low + (high - low) * static_cast<DWORD>(percent) / 100;
        for (const PHYSICAL_MONITOR& m : monitors) SetMonitorBrightness(m.hPhysicalMonitor, raw);
    }
};

// The laptop's own panel. The connection can go stale (the service starts anew, the panel comes and goes), so what worked
// before is tried once more on a new one.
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

Task<> Follow() {
    Panel panel;
    Ddc ddc;
    for (; !Tasks::Stopping(); co_await wake.Wait()) {   // reads the level once at the start
        if (refresh.exchange(false)) {
            ddc.Close();
            std::optional<int> current = panel.Read();
            backend = current ? 1 : 0;
            if (!current && (current = ddc.Open())) backend = 2;
            if (current && want.load() < 0) PostEvent(BrightnessReported{*current});
        }
        // Apply the newest level only; a drag sends many, and DDC/CI can't keep up with all of them.
        for (int v; (v = want.exchange(-1)) >= 0;) {
            if (backend == 1) panel.Set(v);
            else if (backend == 2) ddc.Set(v);
            if (want.load() < 0) PostEvent(BrightnessReported{v});
            if (co_await Pause(40)) break;
        }
    }
}

void Set(int v) {
    want = v;
    wake.Set();
}
void Refresh() {
    refresh = true;
    wake.Set();
}
}  // namespace Brightness

}  // namespace Devices
