// Tests for src/core/state_store.cpp: events applied at once, and events that wait (see build/build.py --test).

void ShowPlayerTab() {}
void RunEffect(const Effect&) {}

void WhatWasPostedEarlierGoesFirst() {
	Send(Alerts::OutputChanged{L"Headset"});
	CHECK(CurrentState()->alerts->output.name == L"Headset");   // at once
	PostEvent(System::Sampled{{.cpu = 40.0f}});
    PostEvent(Alerts::OutputChanged{L"Old"});
    CHECK(CurrentState()->alerts->output.name == L"Headset");   // still waiting
    Send(Alerts::OutputChanged{L"New"});
    CHECK(CurrentState()->alerts->output.name == L"New");
	CHECK(CurrentState()->system->cpu == 40.0f);   // what waited isn't lost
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
    WhatWasPostedEarlierGoesFirst();
    AReaderKeepsItsCopy();
    std::printf(g_failures ? "%d check(s) failed\n" : "all state store tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
