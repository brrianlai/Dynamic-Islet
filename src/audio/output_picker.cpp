// Audio output picker
//
// The player's output button lists the active playback devices; picking one makes
// it Windows' default output. Windows has no public call for that, so this uses
// IPolicyConfig, the interface the Sound control panel itself uses (as do
// SoundSwitch and EarTrumpet).
struct IPolicyConfig : public IUnknown {
   public:
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, WAVEFORMATEX*, WAVEFORMATEX*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, PINT64, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
};
constexpr CLSID kClsidPolicyConfigClient = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
constexpr IID kIidPolicyConfig = {0xf8679f50, 0x850a, 0x41cf, {0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8}};

// PKEY_Device_FriendlyName {a45c254e-df1c-4efd-8020-67d146a850e0}, 14. The user gives the part of it in number 2.
constexpr PROPERTYKEY kFriendlyName = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};
bool IsNameOfDevice(const PROPERTYKEY& key) { return IsEqualGUID(key.fmtid, kFriendlyName.fmtid) && (key.pid == 2 || key.pid == 14); }

std::vector<AudioOutput> ListAudioDevices(EDataFlow flow) {
    std::vector<AudioOutput> out;
    const ComPtr<IMMDeviceEnumerator> enumerator = DeviceEnumerator();
    if (!enumerator) return out;
    std::wstring defaultId;
    {
        ComPtr<IMMDevice> def;
        wil::unique_cotaskmem_string id;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(flow, eConsole, &def)) && SUCCEEDED(def->GetId(&id))) {
            defaultId = id.get();
        }
    }
    ComPtr<IMMDeviceCollection> devices;
    if (FAILED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &devices))) return out;
    UINT count = 0;
    devices->GetCount(&count);
    for (UINT i = 0; i < count && out.size() < 30; ++i) {
        ComPtr<IMMDevice> device;
        wil::unique_cotaskmem_string id;
        if (FAILED(devices->Item(i, &device)) || FAILED(device->GetId(&id))) continue;
        AudioOutput o;
        o.id = id.get();
        ComPtr<IPropertyStore> store;
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store))) {
            unique_prop v;
            if (SUCCEEDED(store->GetValue(kFriendlyName, &v)) && v.vt == VT_LPWSTR && v.pwszVal) o.name = v.pwszVal;
        }
        if (o.name.empty()) o.name = L"Audio device";
        o.isDefault = o.id == defaultId;
        out.push_back(std::move(o));
    }
    return out;
}

// When the island itself switched the device (its Output and Input buttons): no pill
// for a change you just made. Windows can report an input switch as an output change too.
std::atomic<double> g_selfAudioSwitchAt{-10.0};

bool SetDefaultSoundDevice(const std::wstring& id) {
    g_selfAudioSwitchAt.store(NowSeconds(), std::memory_order_relaxed);
    ComPtr<IPolicyConfig> policy;
    if (FAILED(CoCreateInstance(kClsidPolicyConfigClient, nullptr, CLSCTX_ALL, kIidPolicyConfig,
                                reinterpret_cast<void**>(policy.GetAddressOf())))) {
        return false;
    }
    bool ok = true;
    for (ERole role : {eConsole, eMultimedia, eCommunications}) {
        ok &= SUCCEEDED(policy->SetDefaultEndpoint(id.c_str(), role));
    }
    return ok;
}

