// Tests for src/core/state_store.cpp: events applied at once, and events that wait (see build/build.py --test).
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

void ShowPlayerTab() {}
void RunEffect(const Effect&) {}

void SendShowsAtOnce() {
    Send(Alerts::OutputChanged{L"Headset"});
    CHECK(CurrentState()->alerts->output.name == L"Headset");
}
void WhatWasPostedEarlierGoesFirst() {
    PostEvent(Alerts::OutputChanged{L"Old"});
    CHECK(CurrentState()->alerts->output.name == L"Headset");   // still waiting
    Send(Alerts::OutputChanged{L"New"});
    CHECK(CurrentState()->alerts->output.name == L"New");
    ApplyEvents();
    CHECK(CurrentState()->alerts->output.name == L"New");
}
void AReaderKeepsItsCopy() {
    const auto before = CurrentState();
    Send(System::Sampled{{.valid = true, .cpu = 5.0f}});
    CHECK(!before->system->valid && CurrentState()->system->valid);
    CHECK(&*before->alerts == &*CurrentState()->alerts);        // the pieces that didn't change are shared
}

int main() {
    SendShowsAtOnce();
    WhatWasPostedEarlierGoesFirst();
    AReaderKeepsItsCopy();
    std::printf(g_failures ? "%d check(s) failed\n" : "all state store tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
