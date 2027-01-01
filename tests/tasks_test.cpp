// Tests for background work: tasks, signals and queues (see build/build.py --test).

bool Within(int ms, auto done) {
    for (int i = 0; i < ms && !done(); ++i) Sleep(1);
    return done();
}
Task<int> Add(int a, int b) {
    if (a % 20 == 0) co_await Pause(1);   // some finish later, most at once
    co_return a + b;
}
Task<int> Throws() {
    co_await Pause(1);
    throw std::runtime_error("no");
}
Signal g_ring;
std::atomic<int> g_sum{0}, g_caught{0}, g_rings{0}, g_quiet{0}, g_left{0};

Task<> Sums() {
    for (int i = 0; i < 1000; ++i) g_sum += co_await Add(i, 1);
    try {
        co_await Throws();
    } catch (const std::runtime_error&) {
        ++g_caught;
    }
}
Task<> Listens() {
    if (!co_await g_ring.Wait(10)) ++g_quiet;   // nobody rang
    while (co_await g_ring.Wait() && !Tasks::Stopping()) ++g_rings;
    ++g_left;
}
Task<> Sleeps() {
    if (co_await Pause(60000)) ++g_left;
}

void ResultsAndErrorsComeBack() {
    Tasks::Run(Sums());
    CHECK(Within(30000, [] { return g_caught == 1; }));
    CHECK(g_sum == 1000 * 999 / 2 + 1000);
}
void ASignalWakesOneWaiter() {
    Tasks::Run(Listens());
    CHECK(Within(5000, [] { return g_quiet == 1; }));
    g_ring.Set();
    CHECK(Within(5000, [] { return g_rings == 1; }));
}
// Rung before anyone listens, it is kept: a task never sleeps through news from just before.
void ASignalIsKept() {
    static Signal early;
    static std::atomic<int> heard{0};
    early.Set();
    Tasks::Run([]() -> Task<> { if (co_await early.Wait()) ++heard; }());
    CHECK(Within(1000, [] { return heard == 1; }));
}
void AQueueKeepsItsOrder() {
    static WorkQueue queue;
    static std::vector<int> done;   // no lock: the queue does one thing at a time
    static std::atomic<int> count{0};
    for (int i = 0; i < 200; ++i) {
        if (i % 3 == 0) queue.Post([i]() -> Task<> { co_await Pause(1); done.push_back(i); ++count; });
        else if (i % 3 == 1) queue.Post([i] { done.push_back(i); ++count; });
        else queue.Post([i]() -> Task<> { done.push_back(i); ++count; co_await Throws(); });   // the next one runs anyway
    }
	const bool finished = Within(30000, [] { return count == 200; });
	CHECK(finished);
	if (!finished) return;   // the queue may still be writing to it
	CHECK(std::ranges::equal(done, std::views::iota(0, 200)));
}
// One that never answers is waited for only so long, and what comes after it goes on.
// By hand: the ones that winrt makes need a function that the 32-bit import library doesn't have.
struct Operation : winrt::implements<Operation, winrt::Windows::Foundation::IAsyncOperation<bool>, winrt::Windows::Foundation::IAsyncInfo> {
    using Status_ = winrt::Windows::Foundation::AsyncStatus;
    using Handler = winrt::Windows::Foundation::AsyncOperationCompletedHandler<bool>;
    std::atomic<Status_> status{Status_::Started};
    Handler handler{nullptr};
    void Completed(const Handler& h) { handler = h; }
    Handler Completed() { return handler; }
    bool GetResults() { return true; }
    uint32_t Id() { return 1; }
    Status_ Status() { return status; }
    winrt::hresult ErrorCode() { return S_OK; }
    void Cancel() { status = Status_::Canceled; }
    void Close() {}
    Task<> AnswerIn(int ms) {
        const auto self = get_strong();
        co_await Pause(ms);
        status = Status_::Completed;
        handler(*this, Status_::Completed);
    }
};
void WhatHangsIsGivenUp() {
    static std::atomic<int> count{0}, answers{0};
    const auto ask = [](winrt::Windows::Foundation::IAsyncOperation<bool> asked, int ms) -> Task<> {
        if (co_await Answered(asked, ms)) ++answers;
        ++count;
    };
    const auto hangs = winrt::make_self<Operation>(), answered = winrt::make_self<Operation>();
    WorkQueue queue;
    const ULONGLONG at = GetTickCount64();
    queue.Post([=] { return ask(*hangs, 100); });
    queue.Post([=] {
        Tasks::Run(answered->AnswerIn(50));
        return ask(*answered, 5000);
    });
    queue.Post([ask] { return ask(nullptr, 100); });
    CHECK(Within(5000, [] { return count == 3; }) && answers == 1);
    CHECK(GetTickCount64() - at >= 90 && hangs->status == Operation::Status_::Canceled);
}
void StoppingEndsEverything() {
	WorkQueue pending;
	std::atomic<bool> started{false}, ran{false}, released{false};
	pending.Post([&]() -> Task<> {
		started = true;
		co_await Pause(60000);
	});
	CHECK(Within(5000, [&] { return started.load(); }));
	// Only the queued lambda owns this resource. Its deleter re-enters the queue.
	auto resourceInQueue = std::shared_ptr<int>(new int(0), [&](int* p) {
		delete p;
		pending.Post([&] { ran = true; });
		released = true;
	});
	pending.Post([held = std::move(resourceInQueue), &ran] { ran = true; });
    Tasks::Run(Sleeps());
    const ULONGLONG at = GetTickCount64();
    CHECK(Tasks::Stop(3000));
    CHECK(GetTickCount64() - at < 100);   // also the one that waits for good
    CHECK(g_left == 2);
	CHECK(released && !ran);
	// Late callbacks must not leave a captured resource in a queue that can no longer drain.
	WorkQueue queue;
	auto resource = std::make_shared<int>(1);
	queue.Post([resource] { ++*resource; });
	CHECK(resource.use_count() == 1);
	CHECK(Tasks::Stop(3000));
	Tasks::Run(Sums());   // too late: never starts
    Sleep(20);
    CHECK(g_caught == 1);
	// A stopped queue can start afresh without replaying cancelled work.
	Tasks::Start();
	std::atomic<bool> resumed{false};
	pending.Post([&] { resumed = true; });
	CHECK(Within(5000, [&] { return resumed.load(); }));
	CHECK(Tasks::Stop(3000) && !ran);
}
// How the click tests keep away from this PC, while what they post still arrives.
void RefusedWorkNeverStarts() {
    static WorkQueue queue;
    static std::atomic<int> ran{0};
    Tasks::refuseWork = true;
    queue.Post([] { ++ran; });
    CHECK(!Tasks::Run([]() -> Task<> { ++ran; co_return; }()));
    Tasks::refuseWork = false;
    Sleep(20);
    CHECK(ran == 0);
    queue.Post([] { ++ran; });
    CHECK(Within(5000, [] { return ran == 1; }));   // only this one
}
int main() {
    Tasks::Start();
    ResultsAndErrorsComeBack();
    ASignalWakesOneWaiter();
    ASignalIsKept();
    AQueueKeepsItsOrder();
    WhatHangsIsGivenUp();
    RefusedWorkNeverStarts();
    StoppingEndsEverything();
    if (!g_failures) std::printf("all task tests passed\n");
    return g_failures ? 1 : 0;
}
