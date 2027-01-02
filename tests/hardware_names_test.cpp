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

// The drive that shows stays until another is clearly busier, and is named by its letters.
void TheBusiestDriveShows() {
    using System::BusiestDrive, System::DriveUse;
    const DriveUse c{L"0 C:", 30.0}, d{L"1 D: E:", 33.0}, bare{L"2", 90.0};
    CHECK(c.Name() == L"C:" && d.Name() == L"D: E:" && bare.Name() == L"2" && d.Number() == 1);
    const auto shows = [](const std::vector<DriveUse>& drives, const wchar_t* shown) { return BusiestDrive(drives, shown)->counter; };
    CHECK(shows({c, d}, L"") == d.counter && shows({c, d}, L"0 C:") == c.counter && shows({c, d}, L"1 D: E:") == d.counter);
    CHECK(shows({c, d, bare}, L"0 C:") == bare.counter);
    CHECK(shows({c, d}, L"2") == d.counter);   // it was unplugged
    CHECK(!BusiestDrive({}, L"0 C:"));
}
int main() {
    TheBusiestDriveShows();
    if (!TheOutputCanBeListenedTo()) ++g_failures, std::puts("  FAILED: the sound output can't be listened to");
    auto check = [&](const wchar_t* given, std::wstring_view expected) {
        const std::wstring got = System::ShortHardwareName(given);
        if (got != expected) { ++g_failures; std::printf("  FAILED %ls: %ls\n", given, got.c_str()); }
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
    std::puts(g_failures ? "hardware name tests failed" : "all hardware name tests passed");
    return g_failures ? 1 : 0;
}
