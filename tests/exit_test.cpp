// Test for how the process ends (see build/build.py --test). It is built as a DLL, like the mod: what a DLL holds is let go
// while the process ends, when all of its other threads are gone already. Letting go of a media session then waited for
// Windows' media service, which was waiting for one of those threads, and neither ever ended.
namespace {   // the shutdown code before it has closed this one

struct Held {
    ~Held() { TerminateProcess(GetCurrentProcess(), 3); }
} g_held;

int main() {
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    Tasks::Start();
    WhTool_ModUninit();
    return 0;
}
