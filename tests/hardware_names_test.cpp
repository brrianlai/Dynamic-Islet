// Tests for the hardware names in src/system/stats.cpp (see build/build.py --test).
// What the waveform listens to can be opened, on a PC that has a sound output. It only starts and stops here.
bool TheOutputCanBeListenedTo() {
    bool heard = true;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        const auto devices = DeviceEnumerator();
        ComPtr<IMMDevice> output;
        if (devices && SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &output)) && Activate<IAudioClient>(output.Get(), __uuidof(IAudioClient))) {
            heard = Loopback::Open().has_value();
        }
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return heard;
}

int main() {
    int failures = 0;
    if (!TheOutputCanBeListenedTo()) ++failures, std::puts("  FAILED: the sound output can't be listened to");
    auto check = [&](const wchar_t* given, std::wstring_view expected) {
        const std::wstring got = System::ShortHardwareName(given);
        if (got != expected) { ++failures; std::printf("  FAILED %ls: %ls\n", given, got.c_str()); }
    };
    check(L"13th Gen Intel(R) Core(TM) i5-13600K", L"i5-13600K");
    check(L"Intel(R) Core(TM) i7-8700K CPU @ 3.70GHz", L"i7-8700K");
    check(L"Intel(R) Core(TM) Ultra 7 155H", L"Ultra 7 155H");
    check(L"Intel(R) Core(TM) Ultra 7 135H", L"Ultra 7 135H");
    check(L"Intel(R) Core(TM) Ultra 7 270K Plus", L"Ultra 7 270K Plus");
    check(L"AMD Ryzen 7 5800X 8-Core Processor             ", L"Ryzen 7 5800X");
    check(L"AMD Ryzen 7 7840HS w/ Radeon 780M Graphics", L"Ryzen 7 7840HS");
    check(L"Snapdragon(R) X Elite - X1E80100 - Qualcomm(R) Oryon(TM) CPU", L"Snapdragon X Elite");
    check(L"NVIDIA GeForce RTX 3060 Ti", L"RTX 3060 Ti");
    check(L"NVIDIA GeForce RTX 4070 Laptop GPU", L"RTX 4070");
    check(L"AMD Radeon RX 6800 XT", L"Radeon RX 6800 XT");
    check(L"Intel(R) UHD Graphics 770", L"UHD 770");
    check(L"", L"");
    std::printf("this computer: %ls\n", System::ProcessorName().c_str());
    std::puts(failures ? "hardware name tests failed" : "all hardware name tests passed");
    return failures ? 1 : 0;
}
