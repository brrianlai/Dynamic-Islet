// Test for how the process ends (see build/build.py --test). It is built as a DLL, like the mod: what a DLL holds is let go
// while the process ends, when all of its other threads are gone already. Letting go of a media session then waited for
// Windows' media service, which was waiting for one of those threads, and neither ever ended.
namespace {   // the shutdown code before it has closed this one

struct Held {
    ~Held() { TerminateProcess(GetCurrentProcess(), 3); }
} g_held;

int main() {
	// A failed render thread creation leaves just the stop event. Uninit can follow cleanup.
	g_stopOwner.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
	g_stopEvent = g_stopOwner.get();
	Tasks::Start();
	StopThreads();
	if (g_stopEvent || g_stopOwner) return 4;
	PostEvent(Alerts::LockKeyPressed{true});
	if (!StateStore::events.empty()) return 5;
	WhTool_ModUninit();
	return 0;
}
