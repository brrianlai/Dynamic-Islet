// System stats
//
// CPU, GPU, memory, disk and network use (and the battery on laptops), read through
// the same counters Task Manager uses. A background task samples once a second,
// and only while the System tab is on screen; the rest of the time it sleeps.
// Each sample is posted as an event, like everything else the workers find out.
namespace System {

struct StatsSampler {
    std::atomic<double> wantedAt{-10.0};       // window thread: when the tab was last drawn
    std::atomic<bool> started{false};
    Signal wake;
};
StatsSampler g_statsSampler;

// "13th Gen Intel(R) Core(TM) i5-13600K" is "i5-13600K", "NVIDIA GeForce RTX 3060 Ti" is "RTX 3060 Ti".
std::wstring ShortHardwareName(std::wstring name) {
    for (const wchar_t* mark : {L"(R)", L"(TM)", L"(C)", L"\u00AE", L"\u2122"}) {
        for (size_t at; (at = name.find(mark)) != std::wstring::npos;) name.replace(at, wcslen(mark), L" ");
    }
    if (const size_t gen = name.find(L" Gen "); gen != std::wstring::npos) name.erase(0, gen + 5);
    for (const wchar_t* extra : {L" @", L" w/", L" with ", L" - "}) name = name.substr(0, name.find(extra));   // what follows is about something else
    constexpr std::wstring_view kDrop[] = {L"Intel", L"AMD", L"NVIDIA", L"GeForce", L"Core", L"Graphics", L"Laptop", L"CPU", L"GPU", L"Processor"};
    std::wstring out;
    for (size_t at = 0; at < name.size();) {
        const size_t end = std::min(name.find(L' ', at), name.size());
        const std::wstring_view word = std::wstring_view(name).substr(at, end - at);
        at = end + 1;
        if (word.empty() || word.ends_with(L"-Core") || std::ranges::find(kDrop, word) != std::end(kDrop)) continue;
        if (!out.empty()) out += L' ';
        out += word;
    }
    return out;
}
std::wstring ProcessorName() {
    wchar_t name[128] = {};
    DWORD size = sizeof(name);
    RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &size);
    return ShortHardwareName(name);
}

// The chosen adapter: its LUID as GPU counter instances spell it, plus its name,
// LUID and dedicated memory.
std::wstring FindGpuLuid(const std::wstring& want, std::wstring* name, LUID* luidOut, double* vramGB) {
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(factory.GetAddressOf())))) return {};
    const std::wstring wanted = ToLowerCopy(want);
    std::wstring chosen;
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 d = {};
        if (FAILED(adapter->GetDesc1(&d)) || (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) continue;
        const bool match = !wanted.empty() && ToLowerCopy(d.Description).contains(wanted);
        if (chosen.empty() || match) {
            chosen = std::format(L"luid_0x{:08X}_0x{:08X}", static_cast<uint32_t>(d.AdapterLuid.HighPart),
                                 static_cast<uint32_t>(d.AdapterLuid.LowPart));
            *name = d.Description;
            *luidOut = d.AdapterLuid;
            *vramGB = double(d.DedicatedVideoMemory) / (1024.0 * 1024.0 * 1024.0);
        }
        if (match) break;
    }
    return chosen;
}

// The GPU's own sensors, the way Task Manager gets its temperature: the driver's
// adapter performance data (D3DKMTQueryAdapterInfo, KMTQAITYPE_ADAPTERPERFDATA = 62).
// Not every driver fills it in (integrated graphics often doesn't).
struct GpuSensors {
    struct OpenFromLuid { LUID luid; UINT adapter; };
    struct QueryInfo { UINT adapter; int type; void* data; UINT size; };
    struct CloseInfo { UINT adapter; };
    struct PerfData { UINT32 physicalIndex; ULONGLONG memFreq, maxMemFreq, maxMemFreqOC, memBandwidth, pcieBandwidth;
                      ULONG fanRpm, power, temperature; UCHAR powerStateOverride; };
    using OpenFn = LONG(WINAPI*)(OpenFromLuid*);
    using QueryFn = LONG(WINAPI*)(QueryInfo*);
    using CloseFn = LONG(WINAPI*)(CloseInfo*);
    OpenFn open = nullptr;
    QueryFn query = nullptr;
    CloseFn close = nullptr;
    UINT adapter = 0;

    GpuSensors() {
        if (HMODULE gdi = GetModuleHandleW(L"gdi32.dll")) {
            open = reinterpret_cast<OpenFn>(GetProcAddress(gdi, "D3DKMTOpenAdapterFromLuid"));
            query = reinterpret_cast<QueryFn>(GetProcAddress(gdi, "D3DKMTQueryAdapterInfo"));
            close = reinterpret_cast<CloseFn>(GetProcAddress(gdi, "D3DKMTCloseAdapter"));
        }
    }
    ~GpuSensors() { Unbind(); }
    GpuSensors(const GpuSensors&) = delete;
    void Bind(LUID luid) {
        Unbind();
        OpenFromLuid o = {luid, 0};
        if (open && open(&o) == 0) adapter = o.adapter;
    }
    void Unbind() {
        if (adapter && close) { CloseInfo c = {adapter}; close(&c); }
        adapter = 0;
    }
    bool Read(PerfData* pd) const {
        if (!adapter || !query) return false;
        *pd = {};
        QueryInfo qi = {adapter, 62, pd, sizeof(*pd)};
        return query(&qi) == 0;
    }
};

// The system drive's temperature sensor (NVMe and most SATA SSDs), in °C.
struct DriveThermometer {
    wil::unique_hfile drive;
    DriveThermometer() {
        wchar_t sysDir[MAX_PATH] = {};
        if (!GetSystemDirectoryW(sysDir, MAX_PATH)) return;
        const std::wstring volPath = std::format(L"\\\\.\\{}:", sysDir[0]);
        const wil::unique_hfile vol(CreateFileW(volPath.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
        if (!vol) return;
        STORAGE_DEVICE_NUMBER dn = {};
        DWORD got = 0;
        const BOOL ok = DeviceIoControl(vol.get(), IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &dn, sizeof(dn), &got, nullptr);
        if (!ok) return;
        const std::wstring path = std::format(L"\\\\.\\PhysicalDrive{}", dn.DeviceNumber);
        drive.reset(CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
    }
    int ReadC() const {
        if (!drive) return -1000;
        STORAGE_PROPERTY_QUERY q = {};
        q.PropertyId = StorageDeviceTemperatureProperty;
        q.QueryType = PropertyStandardQuery;
        alignas(8) BYTE buf[512] = {};
        DWORD got = 0;
        if (!DeviceIoControl(drive.get(), IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), buf, sizeof(buf), &got, nullptr)) return -1000;
        const auto* t = reinterpret_cast<const STORAGE_TEMPERATURE_DATA_DESCRIPTOR*>(buf);
        if (t->InfoCount == 0) return -1000;
        const int c = t->TemperatureInfo[0].Temperature;
        return c > -40 && c < 150 ? c : -1000;
    }
};

// Windows' own counters, the ones that Task Manager shows.
class Counters {
   public:
    Counters() {
        if (PdhOpenQueryW(nullptr, 0, &query_) != ERROR_SUCCESS) query_ = nullptr;
        cpu = Add(L"\\Processor Information(_Total)\\% Processor Utility");
        if (!cpu) cpu = Add(L"\\Processor(_Total)\\% Processor Time");
        cpuSpeed = Add(L"\\Processor Information(_Total)\\% Processor Performance");
        cpuMhz = Add(L"\\Processor Information(_Total)\\Processor Frequency");
        diskIdle = Add(L"\\PhysicalDisk(_Total)\\% Idle Time");
        diskRead = Add(L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec");
        diskWrite = Add(L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec");
        gpu = Add(L"\\GPU Engine(*)\\Utilization Percentage");
        gpuMemory = Add(L"\\GPU Adapter Memory(*)\\Dedicated Usage");
        netDown = Add(L"\\Network Interface(*)\\Bytes Received/sec");
        netUp = Add(L"\\Network Interface(*)\\Bytes Sent/sec");
        netSpeed = Add(L"\\Network Interface(*)\\Current Bandwidth");
    }
    ~Counters() {
        if (query_) PdhCloseQuery(query_);
    }
    Counters(const Counters&) = delete;

    explicit operator bool() const { return query_ != nullptr; }
    bool Collect() { return PdhCollectQueryData(query_) == ERROR_SUCCESS; }

    static double Value(PDH_HCOUNTER counter, double unknown) {
        PDH_FMT_COUNTERVALUE value = {};
        return counter && PdhGetFormattedCounterValue(counter, kFormat, nullptr, &value) == ERROR_SUCCESS && Good(value) ? value.doubleValue : unknown;
    }
    // For a counter with a "*": fn(name, value) for each of them.
    template <class Fn>
    void Each(PDH_HCOUNTER counter, Fn&& fn) {
        DWORD size = 0, count = 0;
        if (!counter || PdhGetFormattedCounterArrayW(counter, kFormat, &size, &count, nullptr) != static_cast<PDH_STATUS>(PDH_MORE_DATA)) return;
        buffer_.resize(size);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer_.data());
        if (PdhGetFormattedCounterArrayW(counter, kFormat, &size, &count, items) != ERROR_SUCCESS) return;
        for (const auto& item : std::span(items, count)) if (Good(item.FmtValue)) fn(std::wstring_view(item.szName), item.FmtValue.doubleValue);
    }

    PDH_HCOUNTER cpu, cpuSpeed, cpuMhz, diskIdle, diskRead, diskWrite, gpu, gpuMemory, netDown, netUp, netSpeed;

   private:
    static constexpr DWORD kFormat = PDH_FMT_DOUBLE | PDH_FMT_NOCAP100;
    static bool Good(const PDH_FMT_COUNTERVALUE& value) { return value.CStatus == PDH_CSTATUS_VALID_DATA || value.CStatus == PDH_CSTATUS_NEW_DATA; }
    PDH_HCOUNTER Add(const wchar_t* path) {
        PDH_HCOUNTER counter = nullptr;
        return query_ && PdhAddEnglishCounterW(query_, path, 0, &counter) == ERROR_SUCCESS ? counter : nullptr;
    }
    PDH_HQUERY query_ = nullptr;
    std::vector<BYTE> buffer_;
};

// Reads everything the tab shows, once a second.
class Sampler {
   public:
    explicit operator bool() const { return static_cast<bool>(counters_); }
    // The next reading starts fresh, so nothing counts from before the pause. It looks for the card again too: a driver
    // update gives it another number.
    void Rest() {
        collected_ = 0;
        wantedGpu_.reset();
    }
    // Nothing the first time: most counters need two to compare.
    std::optional<Readings> Read() {
        FindGpu(CurrentSettings()->systemGpu);
        if (!counters_.Collect() || ++collected_ < 2) return std::nullopt;
        Readings r;
        ReadProcessor(r);
        ReadGpu(r);
        ReadMemory(r);
        ReadDisk(r);
        ReadNetwork(r);
        ReadBattery(r);
        r.valid = true;
        return r;
    }

   private:
    static constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
    static float Percent(double value) { return static_cast<float>(Clamp(value, 0.0, 100.0)); }

    void FindGpu(const std::wstring& wanted) {
        if (wantedGpu_ == wanted) return;
        wantedGpu_ = wanted;
        LUID luid = {};
        gpuName_.clear();
        const std::wstring before = std::exchange(gpu_, FindGpuLuid(wanted, &gpuName_, &luid, &gpuMemory_));
        gpuName_ = ShortHardwareName(gpuName_);
        if (gpu_.empty()) sensors_.Unbind();
        else if (gpu_ != before) sensors_.Bind(luid);
    }
    void ReadProcessor(Readings& r) const {
        r.cpuName = processor_;
        r.cpu = Percent(Counters::Value(counters_.cpu, 0.0));
        r.cpuGhz = static_cast<float>(Counters::Value(counters_.cpuMhz, 0.0) * Counters::Value(counters_.cpuSpeed, 100.0) / 100.0 / 1000.0);
    }
    // As Task Manager does: the busiest part of the chosen card, over all programs.
    void ReadGpu(Readings& r) {
        r.gpuName = gpuName_;
        r.vramTotalGB = gpuMemory_;
        r.gpu = gpu_.empty() ? -1.0f : 0.0f;
        r.gpuTempC = -1.0f;
        r.vramUsedGB = -1.0;
        if (gpu_.empty()) return;
        std::unordered_map<std::wstring, double> parts;
        counters_.Each(counters_.gpu, [&](std::wstring_view name, double value) {
            const size_t part = name.find(L"_eng_");
            if (part != name.npos && name.contains(gpu_)) parts[std::wstring(name.substr(part))] += value;
        });
        for (const auto& [part, value] : parts) r.gpu = std::max(r.gpu, Percent(value));
        counters_.Each(counters_.gpuMemory, [&](std::wstring_view name, double value) {
            if (name.contains(gpu_)) r.vramUsedGB = std::max(0.0, r.vramUsedGB) + value / kGiB;
        });
        GpuSensors::PerfData data;
        if (sensors_.Read(&data) && data.temperature > 0 && data.temperature < 1500) r.gpuTempC = static_cast<float>(data.temperature) / 10.0f;
    }
    void ReadMemory(Readings& r) const {
        MEMORYSTATUSEX memory = {.dwLength = sizeof(memory)};
        GlobalMemoryStatusEx(&memory);
        r.mem = static_cast<float>(memory.dwMemoryLoad);
        r.memUsedGB = static_cast<double>(memory.ullTotalPhys - memory.ullAvailPhys) / kGiB;
        r.memTotalGB = installedKB_ ? std::round(static_cast<double>(installedKB_) / (1024.0 * 1024.0)) : static_cast<double>(memory.ullTotalPhys) / kGiB;
    }
    void ReadDisk(Readings& r) const {
        r.disk = Percent(100.0 - Counters::Value(counters_.diskIdle, 100.0));
        r.diskReadBps = Counters::Value(counters_.diskRead, 0.0);
        r.diskWriteBps = Counters::Value(counters_.diskWrite, 0.0);
        r.diskTempC = drive_.ReadC();
    }
    // The busiest adapter, against the speed of its link.
    void ReadNetwork(Readings& r) {
        std::unordered_map<std::wstring, double> speed, up;
        counters_.Each(counters_.netSpeed, [&](std::wstring_view name, double value) { speed[std::wstring(name)] = value; });
        counters_.Each(counters_.netUp, [&](std::wstring_view name, double value) { up[std::wstring(name)] = value; });
        double most = -1.0;
        counters_.Each(counters_.netDown, [&](std::wstring_view name, double down) {
            const std::wstring adapter(name);
            const double total = down + up[adapter], link = speed[adapter];
            if (total <= most) return;
            most = total;
            r.netDownBps = down;
            r.net = link > 0.0 ? Percent(total * 8.0 / link * 100.0) : 0.0f;
        });
    }
    static void ReadBattery(Readings& r) {
        SYSTEM_POWER_STATUS power = {};
        constexpr BYTE kCharging = 8, kNone = 128, kUnknown = 255;
        const bool there = ReadPower(power) && power.BatteryFlag != kUnknown && !(power.BatteryFlag & kNone) && power.BatteryLifePercent <= 100;
        r.saver = CurrentState()->alerts->battery.saver;
        r.battery = there ? power.BatteryLifePercent : -1;
        r.plugged = there && power.ACLineStatus == 1;
        r.charging = there && (power.BatteryFlag & kCharging) != 0;
        r.batterySecondsLeft = there && power.BatteryLifeTime != static_cast<DWORD>(-1) ? static_cast<int>(power.BatteryLifeTime) : -1;
    }

    Counters counters_;
    int collected_ = 0;
    const std::wstring processor_ = ProcessorName();
    const ULONGLONG installedKB_ = [] {
        ULONGLONG kb = 0;
        GetPhysicallyInstalledSystemMemory(&kb);
        return kb;
    }();
    std::optional<std::wstring> wantedGpu_;   // as in the settings; empty until it was looked for
    std::wstring gpu_, gpuName_;              // its part of the counters' names, and what it is called
    double gpuMemory_ = 0.0;                  // GB
    GpuSensors sensors_;
    DriveThermometer drive_;
};

Task<> Follow() {
    Sampler sampler;
    while (sampler && !Tasks::Stopping()) {
        if (NowSeconds() - g_statsSampler.wantedAt.load(std::memory_order_relaxed) >= 1.5) {   // nobody looks
            sampler.Rest();
            co_await g_statsSampler.wake.Wait();
            continue;
        }
        if (auto readings = sampler.Read()) PostEvent(Sampled{std::move(*readings)});
        co_await g_statsSampler.wake.Wait(1000);
    }
}

// Window thread: the System tab is on screen, so keep (or start) sampling.
void Want(double now) {
    const double last = g_statsSampler.wantedAt.exchange(now, std::memory_order_relaxed);
    if (!g_statsSampler.started.exchange(true)) {
        Tasks::Run(Follow());
    } else if (now - last >= 1.5) {
        g_statsSampler.wake.Set();
    }
}

// "0", "0.4", "124": a disk's rate in MB/s.
std::wstring FormatMegabytes(double bytesPerSec) {
    const double mb = bytesPerSec / 1e6;
    return std::format(L"{:.{}f}", mb, mb >= 0.05 && mb < 9.95 ? 1 : 0);
}

// "1.2 Mbps", "26 Mbps": a network rate, from bytes per second.
std::wstring FormatBitRate(double bytesPerSec) {
    const double b = bytesPerSec * 8.0;
    if (b >= 1e9) return std::format(L"{:.1f} Gbps", b / 1e9);
    if (b >= 1e6) return std::format(L"{:.{}f} Mbps", b / 1e6, b >= 1e7 ? 0 : 1);
    return std::format(L"{:.0f} Kbps", b / 1e3);
}

}  // namespace System
