namespace System {

enum { kCpu, kGpu, kMem, kDisk, kNet, kBattery, kStats };
constexpr int kCells = 10, kBack = kCells + kStats;   // what can be clicked besides a PageHit: the pages from 0, the stats from kCells, the arrow back
constexpr double kMinute = 60.0;   // in a graph
constexpr double kPastSec = kMinute + 5.0;   // how long readings are kept: a little more, so the line runs on to the edge
// %, and in bytes/s what the network brings and the rates of the disk and the upload. `drive`: whose reading the disk's is.
struct Past { double at = 0.0; std::array<float, kStats> level{}; float diskRate = 0.0f, netUp = 0.0f; std::wstring drive; };
// Where the line of a graph begins: with the last one that is too old, because the line comes from there. At the end if all
// of them are.
auto LineFrom(const std::vector<Past>& past, double now) {
	const auto recent = std::ranges::find_if(past, [now](const Past& p) { return now - p.at <= kPastSec; });
	return recent == past.begin() || recent == past.end() ? recent : recent - 1;
}

// One sample, and the ones before it.
struct Readings {
	bool named = false;               // the processor and the graphics card have been looked up
	bool valid = false;               // two samples taken, so the rates mean something
	float cpu = 0, cpuGhz = 0, gpu = -1, mem = 0, disk = 0, net = 0;   // %; gpu -1 = none found
	double memUsedGB = 0, memTotalGB = 0;
	std::optional<float> gpuTempC;             // not every driver reports it
	double vramUsedGB = -1, vramTotalGB = 0;
	std::wstring drive;                        // the busiest one, which the disk's readings are of: "C:"
	bool severalDrives = false;
	std::optional<int> diskTempC;
	double diskReadBps = 0, diskWriteBps = 0;  // bytes/s
	double netDownBps = 0, netUpBps = 0;       // bytes/s on the busiest adapter
	int battery = -1;                          // %, -1 = no battery (desktop)
	bool plugged = false, charging = false, saver = false;   // plugged in, it need not be charging
	int batterySecondsLeft = -1;
	std::wstring cpuName, gpuName;            // "i5-13600K", "RTX 3060 Ti"
	std::vector<Past> past;                    // the last minute, as long as the page was open; this one is the last
};
// Without a battery, there is one less.
constexpr int StatCount(const Readings& r) { return r.battery >= 0 ? kStats : kStats - 1; }

constexpr PageName kStatNames[kStats] = {{L"processor", L"CPU"}, {L"graphics", L"GPU"}, {L"memory", L"Memory"},
										 {L"disk", L"Disk"}, {L"network", L"Network"}, {L"battery", L"Battery"}};
std::vector<int> StatsThere(const Readings& r) {
	std::vector<int> all(static_cast<size_t>(StatCount(r)));
	std::ranges::generate(all, [i = 0]() mutable { return i++; });
	return all;
}

// Hit indices also encode the overview cells and back arrow. Only page numbers reach the grid.
enum class Page : int { Overview = 0 };
constexpr Page DetailPage(int stat) { return static_cast<Page>(stat + 1); }
constexpr Page PageForHit(int hit) {
	if (hit == kBack) return Page::Overview;
	return hit >= kCells ? DetailPage(hit - kCells) : static_cast<Page>(hit);
}
Drawn<int> shown{0};

// What there is to go to: all of them, and each one. A single one has only its own page.
std::vector<int> ViewsOf(const std::vector<int>& stats) {
	std::vector<int> views;
	views.reserve(stats.size() + 1);
	if (stats.size() != 1) views.push_back(static_cast<int>(Page::Overview));
	for (const int stat : stats) views.push_back(static_cast<int>(DetailPage(stat)));
	return views;
}
int ShownView(const std::vector<int>& views) { return std::ranges::contains(views, shown.Value()) ? shown.Value() : views.front(); }
void PagesChanged(const std::vector<int>& before, const std::vector<int>& now) { shown = PageAfter(shown, ViewsOf(before), ViewsOf(now)); }

void Click(int hit);   // module.cpp

struct Sampled { Readings readings; };   // the first one has only the names
using Event = std::variant<Sampled>;

}
