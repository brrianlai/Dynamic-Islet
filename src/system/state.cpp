// The System tab: how busy the computer is.
namespace System {

enum { kCpu, kGpu, kMem, kDisk, kNet, kBattery, kStats };
constexpr int kCells = 10, kBack = kCells + kStats;   // what can be clicked: the switch's segments from 0, the stats from kCells, the arrow back
constexpr double kMinute = 60.0;   // how much of it a graph shows
struct Past { double at = 0.0; std::array<float, kStats> level{}; float diskRate = 0.0f; };   // %, and the network and the disk's rate in bytes/s

// One sample of the System tab's numbers, and the ones before it.
struct Readings {
    bool valid = false;               // two samples taken, so the rates mean something
    float cpu = 0, cpuGhz = 0, gpu = -1, mem = 0, disk = 0, net = 0;   // %; gpu -1 = none found
    double memUsedGB = 0, memTotalGB = 0;
    float gpuTempC = -1;                       // -1 when the driver doesn't report it
    double vramUsedGB = -1, vramTotalGB = 0;
    int diskTempC = -1000;                     // the system drive's sensor; -1000 = none
    double diskReadBps = 0, diskWriteBps = 0;  // bytes/s, all drives
    double netDownBps = 0;                     // bytes/s on the busiest adapter
    int battery = -1;                          // %, -1 = no battery (desktop)
    bool plugged = false, charging = false, saver = false;   // plugged in, it need not be charging
    int batterySecondsLeft = -1;
    std::wstring cpuName, gpuName;            // "i5-13600K", "RTX 3060 Ti"
    std::vector<Past> past;                    // the last minute, as long as the page was open; this one is the last
};
// Without a battery, there is one less.
constexpr int StatCount(const Readings& r) { return r.battery >= 0 ? kStats : kStats - 1; }

// What the page shows: 0 all of them, then one each, in the order above.
Drawn<int> shown{0};

struct Sampled { Readings readings; };
using Event = std::variant<Sampled>;

}  // namespace System
