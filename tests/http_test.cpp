// Requests to servers on this PC: what an answer comes to, and what ends one that waits.

// A server on this PC that takes a call and says nothing. Winsock is loaded by hand: the mod itself doesn't need it.
struct SilentServer {
    using Socket = UINT_PTR;
    struct Address { short family; unsigned short port; unsigned long ip; char zero[8]; };
    HMODULE dll = LoadLibraryW(L"ws2_32.dll");
    Socket socket = ~Socket{0};
    unsigned short port = 0;
    template <class F> F* Find(const char* name) { return reinterpret_cast<F*>(GetProcAddress(dll, name)); }
    SilentServer() {
        BYTE data[1024]{};
        Find<int WINAPI(WORD, void*)>("WSAStartup")(0x0202, data);
        socket = Find<Socket WINAPI(int, int, int)>("socket")(2, 1, 6);
        Address at{2, 0, 0x0100007F, {}};   // 127.0.0.1, any port
        int size = sizeof(at);
        const bool ok = Find<int WINAPI(Socket, const void*, int)>("bind")(socket, &at, size) == 0 && Find<int WINAPI(Socket, int)>("listen")(socket, 5) == 0 &&
                        Find<int WINAPI(Socket, void*, int*)>("getsockname")(socket, &at, &size) == 0;
        if (ok) port = static_cast<unsigned short>(at.port >> 8 | at.port << 8);
    }
    ~SilentServer() { Find<int WINAPI(Socket)>("closesocket")(socket); }
};

std::atomic<int> g_answers{0};
Task<> Ask(unsigned short port) {
    const HttpResult answer = co_await HttpGet(L"127.0.0.1", L"/", port);
    if (!answer.ok && !answer.IsDefinitive()) ++g_answers;
}

void UnloadingEndsARequest() {
    const SilentServer server;
    CHECK(server.port != 0);
    for (int i = 0; i < 40; ++i) {
        Tasks::Start();
        for (int k = 0; k < 3; ++k) Tasks::Run(Ask(server.port));
        Sleep(i == 0 ? 300 : i % 8);   // also while it is only just starting
        const double at = NowSeconds();
        const bool ended = Tasks::Stop(3000, HttpRequest::CancelAll);
        CHECK(ended);
        CHECK(NowSeconds() - at < 1.0);
        if (!ended) return;
    }
    CHECK(g_answers > 0);
}
void NothingIsAskedOnceItStops() {
    const SilentServer server;
    Tasks::Start();
    Tasks::Stop(3000);
    const double at = NowSeconds();
    winrt::handle done{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    [](unsigned short port, HANDLE done) -> winrt::fire_and_forget {
        co_await Ask(port);
        SetEvent(done);
    }(server.port, done.get());
    CHECK(WaitForSingleObject(done.get(), 1000) == WAIT_OBJECT_0 && NowSeconds() - at < 0.5);
}

// A server on this PC that answers, and counts who calls. Without encryption, which is the only difference to a real one.
class TalkingServer {
   public:
    TalkingServer() : thread_([this] { Listen(); }) {}
    ~TalkingServer() {
        stop_ = true;
        net_.Find<int WINAPI(Socket)>("closesocket")(std::exchange(net_.socket, ~Socket{0}));
        thread_.join();
        for (std::thread& call : calls_) call.join();
    }
    unsigned short Port() const { return net_.port; }
    std::atomic<int> connections{0}, requests{0};

   private:
    using Socket = SilentServer::Socket;
    void Listen() {
        const auto accept = net_.Find<Socket WINAPI(Socket, void*, int*)>("accept");
        while (!stop_) {
            const Socket call = accept(net_.socket, nullptr, nullptr);
            if (call == ~Socket{0}) return;
            ++connections;
            calls_.emplace_back([this, call] { Talk(call); });
        }
    }
    void Talk(Socket call) {
        const auto recv = net_.Find<int WINAPI(Socket, char*, int, int)>("recv");
        const auto send = net_.Find<int WINAPI(Socket, const char*, int, int)>("send");
        const DWORD patience = 1500;
        net_.Find<int WINAPI(Socket, int, int, const char*, int)>("setsockopt")(call, 0xFFFF, 0x1006, reinterpret_cast<const char*>(&patience), sizeof(patience));
        std::string asked;
        char part[2048];
        for (int got; (got = recv(call, part, sizeof(part), 0)) > 0;) {
            asked.append(part, static_cast<size_t>(got));
            if (!asked.contains("\r\n\r\n")) continue;
            ++requests;
            const bool zipped = asked.contains("GET /zipped") && asked.contains("gzip"), silent = asked.contains("GET /silent"), last = asked.contains("GET /last");
            asked.clear();
            if (silent) break;
            const std::string body = zipped ? std::string(kZipped, sizeof(kZipped) - 1) : "hello";
            const std::string answer = std::format("HTTP/1.1 200 OK\r\nContent-Length: {}\r\n{}\r\n", body.size(), zipped ? "Content-Encoding: gzip\r\n" : "") + body;
            send(call, answer.data(), static_cast<int>(answer.size()), 0);
            if (last) break;   // without having said so
        }
        net_.Find<int WINAPI(Socket)>("closesocket")(call);
    }
    static constexpr char kZipped[] = "\x1f\x8b\x08\x00\x00\x00\x00\x00\x02\x0a\x2b\xcf\x2f\x4a\x29\x56\x28\x1f\x25\x47\xc9\x51\x72\x94\x1c\xf4\x24\x00\x73\xeb\xc9\xfb\xb0\x04\x00\x00";   // "words " 200 times
    SilentServer net_;
    std::atomic<bool> stop_{false};
    std::vector<std::thread> calls_;
    std::thread thread_;
};
HttpResult Get(const TalkingServer& server, const wchar_t* path) {
    HttpResult answer;
    winrt::handle done{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    [](unsigned short port, const wchar_t* path, HttpResult& answer, HANDLE done) -> winrt::fire_and_forget {
        answer = co_await HttpGet(L"127.0.0.1", path, port, false);
        SetEvent(done);
    }(server.Port(), path, answer, done.get());
    CHECK(WaitForSingleObject(done.get(), 20000) == WAIT_OBJECT_0);
    return answer;
}
void TheNextRequestUsesTheSameConnection() {
    TalkingServer server;
    for (int i = 0; i < 3; ++i) CHECK(Get(server, L"/").body == "hello");
    CHECK(server.requests == 3 && server.connections == 1);
}
void ACompressedAnswerIsUnpacked() {
    TalkingServer server;
    const HttpResult answer = Get(server, L"/zipped");
    CHECK(answer.ok && answer.status == 200 && answer.body.size() == 1200 && answer.body.starts_with("words words "));
}
void AClosedConnectionIsTriedAgain() {
    TalkingServer server;
    CHECK(Get(server, L"/last").body == "hello");
    Sleep(100);
    CHECK(Get(server, L"/").body == "hello");
}
void AServerThatHangsUpIsNoAnswer() {
    TalkingServer server;
    const double at = NowSeconds();
    const HttpResult answer = Get(server, L"/silent");
    CHECK(!answer.ok && !answer.IsDefinitive() && NowSeconds() - at < 2.0);
}
// The answer can be there before the call that asked for it has returned. Closing then must not carry on a second time.
void QuickAnswersAreCountedOnce() {
    TalkingServer server;
    for (int i = 0; i < 300; ++i) if (Get(server, L"/").body != "hello") CHECK(!"an answer");
    CHECK(server.requests == 300);
}

// What the settings tell besides, for sources that aren't here.
void NotifyInputThreadSettingChanged() {}
namespace Weather { void SettingsChanged() {} }

// "Block network access" is turned on or off, as LoadSettings does it.
void Block(bool on) {
    Settings next = *CurrentSettings();
    next.blockNetwork = on;
    const auto before = std::exchange(g_publishedSettings, std::make_shared<const Settings>(std::move(next)));
    TellWhatChanged(*before, *CurrentSettings());
}
void NothingIsAskedWithTheNetworkBlocked() {
    TalkingServer server;
    Block(true);
    const HttpResult answer = Get(server, L"/");
    CHECK(!answer.ok && !answer.IsDefinitive() && server.connections == 0 && server.requests == 0);
    Block(false);
    CHECK(Get(server, L"/").body == "hello" && server.requests == 1);
}
// What had begun before that ends too, however far it has come.
void BlockingEndsARequest() {
    const SilentServer server;
    for (int i = 0; i < 40; ++i) {
        winrt::handle done{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
        [](unsigned short port, HANDLE done) -> winrt::fire_and_forget {
            co_await winrt::resume_background();
            const HttpResult answer = co_await HttpGet(L"127.0.0.1", L"/", port);
            CHECK(!answer.ok && !answer.IsDefinitive());
            SetEvent(done);
        }(server.port, done.get());
        Sleep(i == 0 ? 300 : i % 8);
        Block(true);
        const bool ended = WaitForSingleObject(done.get(), 1000) == WAIT_OBJECT_0;
        CHECK(ended);
        if (!ended) WaitForSingleObject(done.get(), 60000);
        Block(false);
        if (!ended) return;
    }
}
int main() {
    Tasks::Start();
    TheNextRequestUsesTheSameConnection();
    ACompressedAnswerIsUnpacked();
    AClosedConnectionIsTriedAgain();
    AServerThatHangsUpIsNoAnswer();
    QuickAnswersAreCountedOnce();
    NothingIsAskedWithTheNetworkBlocked();
    BlockingEndsARequest();
    Tasks::Stop(3000);
    UnloadingEndsARequest();
    NothingIsAskedOnceItStops();
    std::printf(g_failures ? "%d check(s) failed\n" : "all http tests passed\n", g_failures);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_failures ? 1 : 0);   // a request may still be out
}
