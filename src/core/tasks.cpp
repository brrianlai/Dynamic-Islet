// Background work
//
// Coroutines on Windows' thread pool. One that waits holds no thread. Only drawing, input hooks, and audio capture have
// threads of their own.

// A coroutine that gives back a T. It starts when it is awaited, and then carries on in whoever awaited it.
template <class T = void>
class [[nodiscard]] Task {
    using Result = std::expected<T, std::exception_ptr>;
    struct PromiseBase {
        std::coroutine_handle<> next;
        std::optional<Result> result;
        struct Final {
            bool await_ready() noexcept { return false; }
            template <class P>
            std::coroutine_handle<> await_suspend(std::coroutine_handle<P> self) noexcept { return self.promise().next; }
            void await_resume() noexcept {}
        };
        std::suspend_always initial_suspend() noexcept { return {}; }
        Final final_suspend() noexcept { return {}; }
        void unhandled_exception() noexcept { result.emplace(std::unexpected(std::current_exception())); }
    };
    struct ValuePromise : PromiseBase {
        Task get_return_object() { return Task(std::coroutine_handle<ValuePromise>::from_promise(*this)); }
        template <class V>
        void return_value(V&& value) { this->result.emplace(std::forward<V>(value)); }
    };
    struct VoidPromise : PromiseBase {
        Task get_return_object() { return Task(std::coroutine_handle<VoidPromise>::from_promise(*this)); }
        void return_void() { this->result.emplace(); }
    };

   public:
    using promise_type = std::conditional_t<std::is_void_v<T>, VoidPromise, ValuePromise>;
    Task(Task&& other) noexcept : self_(std::exchange(other.self_, {})) {}
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    Task& operator=(Task&&) = delete;
    ~Task() { if (self_) self_.destroy(); }

    bool await_ready() const noexcept { return false; }
    std::coroutine_handle<> await_suspend(std::coroutine_handle<> next) noexcept {
        self_.promise().next = next;
        return self_;
    }
    T await_resume() {
        Result& result = *self_.promise().result;
        if (!result) std::rethrow_exception(result.error());
        if constexpr (!std::is_void_v<T>) return std::move(*result);
    }

   private:
    explicit Task(std::coroutine_handle<promise_type> self) : self_(self) {}
    std::coroutine_handle<promise_type> self_;
};

namespace Tasks {
std::atomic<bool> stopping{false};
std::mutex mutex;   // for `running` and `idle`, which go together
int running = 0;
winrt::handle idle{CreateEventW(nullptr, TRUE, TRUE, nullptr)};   // nothing is running
winrt::handle stopped{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
CO_MTA_USAGE_COOKIE mta = nullptr;
// Two functions that Windows has since 8, but the 32-bit import library Windhawk builds with doesn't.
template <class Function>
Function* FromCombase(const char* name) {
    const HMODULE combase = GetModuleHandleW(L"combase.dll");
    return combase ? reinterpret_cast<Function*>(GetProcAddress(combase, name)) : nullptr;
}
bool Stopping() { return stopping.load(); }

winrt::fire_and_forget RunRegistered(Task<> task) {
    co_await winrt::resume_background();
    try {
		// Destroy the task frame and its captures before signalling idle.
		Task<> own = std::move(task);
		co_await own;
    } catch (const winrt::hresult_error& e) {
        Wh_Log(L"A background task failed: %s (0x%08X)", e.message().c_str(), static_cast<uint32_t>(e.code()));
    } catch (...) {
        Wh_Log(L"A background task failed");
    }
    std::lock_guard lock(mutex);
    if (--running == 0) SetEvent(idle.get());
}

// Registration and Stop share a lock. Once accepted, Stop waits for this task
// even if the pool has not yet begun executing it.
bool Run(Task<> task) {
	{
		std::lock_guard lock(mutex);
		if (Stopping()) return false;
		if (running++ == 0) ResetEvent(idle.get());
	}
	RunRegistered(std::move(task));
	return true;
}
}

// Waits for Windows, a player, or a device. If what was asked has just gone, there may be nothing to wait for, without
// any error: the answer is then nothing or false. The same after `ms` without an answer, so that what hangs holds up
// nothing.
constexpr int kAnswerMs = 5000;
template <class T>
Task<T> Answered(winrt::Windows::Foundation::IAsyncOperation<T> asked, int ms = kAnswerMs) {
    using winrt::Windows::Foundation::AsyncStatus;
    if (asked) {
        const auto done = std::make_shared<winrt::handle>(CreateEventW(nullptr, TRUE, FALSE, nullptr));   // the answer may come when nobody waits any more
        asked.Completed([done](const auto&, AsyncStatus) { SetEvent(done->get()); });
        if (co_await winrt::resume_on_signal(done->get(), std::chrono::milliseconds(ms))) co_return asked.GetResults();
        asked.Cancel();
    }
    if constexpr (std::is_base_of_v<winrt::Windows::Foundation::IUnknown, T>) co_return T{nullptr};
    else co_return T{};
}

// Holds no thread. True if the mod is being unloaded: time to give up.
Task<bool> Pause(int ms) {
    if (!Tasks::Stopping() && ms > 0) co_await winrt::resume_on_signal(Tasks::stopped.get(), std::chrono::milliseconds(ms));
    co_return Tasks::Stopping();
}

// Wakes one waiting task. Set before anyone waits, it is kept for the next one who does. Unloading wakes them all.
class Signal {
   public:
    Signal() {
        next_ = first;
        first = this;
    }
    void Set() { SetEvent(event_.get()); }
    void Clear() { ResetEvent(event_.get()); }
    HANDLE Handle() const { return event_.get(); }   // for Windows to set
    static constexpr int kForGood = 0;
    // False when the time ran out.
    Task<bool> Wait(int ms = kForGood) {
        if (Tasks::Stopping()) co_return true;
        co_return co_await winrt::resume_on_signal(event_.get(), std::chrono::milliseconds(ms));
    }
    static void SetAll() { for (Signal* s = first; s; s = s->next_) s->Set(); }

   private:
    static inline Signal* first = nullptr;   // they are all globals
    Signal* next_ = nullptr;
    winrt::handle event_{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
};

// Work done in order, one thing at a time.
class WorkQueue {
   public:
    // `work` is a plain function or one that returns a Task<>. Any thread.
    template <class F>
    void Post(F work) {
        std::function<Task<>()> step;
        if constexpr (std::is_same_v<std::invoke_result_t<F&>, Task<>>) step = std::move(work);
        else step = [work = std::move(work)]() mutable { return Plain(work); };
		std::lock_guard lock(mutex_);
		if (Tasks::Stopping()) return;
		// Register the drain before accepting its first item. The drain runs
		// on the pool and takes this same lock before inspecting the queue.
		if (!busy_) {
			if (!Tasks::Run(Drain())) return;
			busy_ = true;
		}
		work_.push_back(std::move(step));
    }

   private:
    template <class F>
    static Task<> Plain(F& work) {
        work();
        co_return;
    }
    Task<> Drain() {
        for (;;) {
            std::function<Task<>()> step;
            {
				std::unique_lock lock(mutex_);
				if (Tasks::Stopping()) {
					busy_ = false;
					// Destructors can post back to this queue. Release captures
					// after unlocking, while Stop is still waiting for the drain.
					decltype(work_) cancelled;
					cancelled.swap(work_);
					lock.unlock();
					co_return;
				}
				if (work_.empty()) {
					busy_ = false;
					co_return;
				}
                step = std::move(work_.front());
                work_.pop_front();
            }
            try {
                co_await step();
            } catch (const winrt::hresult_error& e) {
                Wh_Log(L"Background work failed: %s (0x%08X)", e.message().c_str(), static_cast<uint32_t>(e.code()));
            } catch (...) {
                Wh_Log(L"Background work failed");
            }
        }
    }
    std::mutex mutex_;
    std::deque<std::function<Task<>()>> work_;
    bool busy_ = false;
};

namespace Tasks {
void Start() {
    // Keeps the pool's threads in the multithreaded COM apartment.
    if (const auto keep = FromCombase<decltype(CoIncrementMTAUsage)>("CoIncrementMTAUsage")) keep(&mta);
    ResetEvent(stopped.get());
    stopping = false;
}
// Asks every task to finish and waits for them, up to `ms`. `cancel` ends what they may be waiting for.
bool Stop(DWORD ms, void (*cancel)() = nullptr) {
    {
        std::lock_guard lock(mutex);
        stopping = true;
    }
    SetEvent(stopped.get());
    Signal::SetAll();
    if (cancel) cancel();
    if (WaitForSingleObject(idle.get(), ms) != WAIT_OBJECT_0) return false;
    const auto letGo = FromCombase<decltype(CoDecrementMTAUsage)>("CoDecrementMTAUsage");
    if (mta && letGo) letGo(std::exchange(mta, nullptr));
    return true;
}
}
