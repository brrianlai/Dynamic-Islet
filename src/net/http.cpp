// HTTP
//
// HTTP GET that distinguishes "the server answered" from "the transport failed".
struct HttpResult {
    bool ok = false;     // headers received AND the body was read to the end
    DWORD status = 0;    // HTTP status, valid only when ok
    std::string body;

    // A real answer: lyrics (200 with a body) or "no such track" (404). Anything
    // else (timeout, 429, 5xx, empty 200) is a failure that must never be cached.
    bool IsDefinitive() const {
        return ok && ((status == 200 && !body.empty()) || status == 404);
    }
};

// One request. WinHTTP answers each call on a thread of its own, through Answered; a call is awaited with Do.
class HttpRequest {
   public:
    // `handle` is closed by Close. False with the network blocked, or if the mod is being unloaded: then nothing is asked any more.
    // It looks while CancelAll has to wait, so a request that begins just then either sees that or is ended.
    explicit HttpRequest(HINTERNET handle) : handle_(handle) {
        DWORD_PTR context = reinterpret_cast<DWORD_PTR>(this);
        WinHttpSetOption(handle, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context));
        std::lock_guard lock(mutex);
        all.insert(this);
        ok_ = !Tasks::Stopping() && !CurrentSettings()->blockNetwork;
    }
    HttpRequest(const HttpRequest&) = delete;
    explicit operator bool() const { return ok_; }

    // Starts a WinHTTP call and carries on when it has finished. False if it failed.
    template <class Start>
    auto Do(DWORD until, Start start) {
        struct Call {
            HttpRequest& request;
            Start start;
            bool await_ready() const noexcept { return false; }
            bool await_suspend(std::coroutine_handle<> next) {
                request.next_ = next;
                if (!start()) {
                    request.ok_ = false;
                    return false;
                }
                // The answer can come before the call that asked for it returns. Then there is nothing to wait for, and it
                // mustn't look as if there were: closing would carry on from here a second time.
                At asking = At::Asking;
                return request.at_.compare_exchange_strong(asking, At::Waiting);
            }
            bool await_resume() const noexcept { return request.ok_; }
        };
        until_ = until;
        at_ = At::Asking;
        return Call{*this, std::move(start)};
    }
    // To be awaited before this goes: until then WinHTTP still knows about it.
    Task<> Close() {
        {
            std::lock_guard lock(mutex);
            all.erase(this);
        }
        CloseHandleOnce();
        co_await winrt::resume_on_signal(closed_.get());
    }
    static void CALLBACK Answered(HINTERNET, DWORD_PTR context, DWORD status, void*, DWORD length) {
        auto* self = reinterpret_cast<HttpRequest*>(context);
        if (!self) return;
        const bool closing = status == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING, failed = closing || status == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR;
        if (status == self->until_ || failed) {
            self->length = length;
            if (failed) self->ok_ = false;
            if (self->at_.exchange(At::Answered) == At::Waiting) self->next_.resume();
        }
        if (closing) SetEvent(self->closed_.get());   // always the last word
    }
    // Once the network is blocked, and for unloading: a server that is slow to answer must not hold it up.
    static void CancelAll() {
        std::lock_guard lock(mutex);
        while (!all.empty()) all.extract(all.begin()).value()->CloseHandleOnce();
    }
    DWORD length = 0;   // what the last call read

   private:
    void CloseHandleOnce() {
        if (HINTERNET handle = handle_.exchange(nullptr)) WinHttpCloseHandle(handle);
    }
    static inline std::recursive_mutex mutex;   // for `all`. Closing can call back at once, on the same thread
    static inline std::set<HttpRequest*> all;
    enum class At { Asking, Waiting, Answered };
    std::atomic<HINTERNET> handle_;
    winrt::handle closed_{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    std::coroutine_handle<> next_;
    std::atomic<At> at_{At::Answered};
    std::atomic<DWORD> until_ = 0;
    std::atomic<bool> ok_ = false;
};

constexpr wchar_t kUserAgent[] = L"DynamicIslet/" WH_MOD_VERSION;

// Windows keeps the connection for the next request to the same server, though each has a session of its own.
// `secure`: only the tests' own server does without. The only way out to the network, so "Block network access" ends here.
Task<HttpResult> HttpGet(std::wstring host, std::wstring path, INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT, bool secure = true) {
    HttpResult result;
    const unique_internet session(WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                              WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC));
    if (!session) co_return result;
    // Resolve, connect, send, receive (ms), so a dead network can't hold a request forever.
    WinHttpSetTimeouts(session.get(), 8000, 8000, 10000, 15000);
    DWORD packed = WINHTTP_DECOMPRESSION_FLAG_ALL;   // Windows asks for it, and unpacks it
    WinHttpSetOption(session.get(), WINHTTP_OPTION_DECOMPRESSION, &packed, sizeof(packed));
    WinHttpSetStatusCallback(session.get(), HttpRequest::Answered, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES, 0);
    const unique_internet connection(WinHttpConnect(session.get(), host.c_str(), port, 0));
    HINTERNET request = connection ? WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                                        WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (request) {
        HttpRequest call(request);
        bool ok = call && co_await call.Do(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE, [&] {
            return WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, reinterpret_cast<DWORD_PTR>(&call));
        });
        ok = ok && co_await call.Do(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE, [&] { return WinHttpReceiveResponse(request, nullptr); });
        DWORD status = 0, statusSize = sizeof(status);
        ok = ok && WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                       &status, &statusSize, WINHTTP_NO_HEADER_INDEX);
        std::vector<char> buffer(16 * 1024);
        while (ok) {
            ok = co_await call.Do(WINHTTP_CALLBACK_STATUS_READ_COMPLETE, [&] {
                return WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), nullptr);
            });
            if (!ok || call.length == 0) break;
            result.body.append(buffer.data(), call.length);
            if (result.body.size() > 4u * 1024u * 1024u) ok = false;   // sanity cap
        }
        result.ok = ok;
        result.status = ok ? status : 0;
        co_await call.Close();
    }
    co_await winrt::resume_background();   // off WinHTTP's thread
    co_return result;
}

// Text as a part of an address.
std::wstring UrlEncode(const std::wstring& text) {
    std::wstring out;
    for (const unsigned char c : SharedJson::ToUtf8(text)) {
        const bool plain = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr("-_.~", c);
        if (plain && c) out.push_back(c);
        else out += std::format(L"%{:02X}", c);
    }
    return out;
}
