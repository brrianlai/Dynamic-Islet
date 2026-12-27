namespace Alerts {

typedef LONG NTSTATUS;
typedef NTSTATUS (NTAPI *PWNF_USER_CALLBACK)(
    ULONG64 StateName,
    ULONG ChangeStamp,
    void* TypeId,
    void* CallbackContext,
    const void* Buffer,
    ULONG BufferSize
);

typedef NTSTATUS(NTAPI* PFN_RtlSubscribeWnfStateChangeNotification)(
    void** Subscription,
    ULONG64 StateName,
    ULONG ChangeStamp,
    PWNF_USER_CALLBACK Callback,
    void* CallbackContext,
    const void* TypeId,
    ULONG SerializationGroup,
    ULONG Unknown
);

typedef NTSTATUS(NTAPI* PFN_RtlUnsubscribeWnfStateChangeNotification)(
    void* Subscription
);

typedef NTSTATUS(NTAPI* PFN_NtQueryWnfStateData)(
    const ULONG64* StateName,
    const void* TypeId,
    const void* ExplicitScope,
    ULONG* ChangeStamp,
    void* Buffer,
    ULONG* BufferSize
);

constexpr ULONG64 kWnfQuietHoursActiveProfileChanged = 0xD83063EA3BF1C75ULL;
// A notification was sent, and the ones in the notification center changed.
constexpr ULONG64 kWnfToastPublished = 0xD83063EA3BD0035ULL, kWnfNotifications = 0xD83063EA3BC1035ULL;
std::atomic<bool> g_toastEvents{false};   // Windows says when one arrives

std::atomic<bool> g_dndInitialized{false};
void* g_wnfDndSubscription = nullptr;
void* g_wnfToastSubscriptions[2] = {};

void ShowMode(StatusKind kind, bool on) {
    const auto settings = CurrentSettings();
    const bool dnd = kind == StatusKind::DoNotDisturb;
    if (dnd ? settings->dndAlerts : settings->airplaneAlerts) PostEvent(StatusRaised{.kind = kind, .title = dnd ? L"Do Not Disturb" : L"Airplane mode", .on = on});
}

NTSTATUS NTAPI WnfDndCallback(
    ULONG64 stateName,
    ULONG,
    void*,
    void*,
    const void* buffer,
    ULONG bufferSize
) {
    if (stateName != kWnfQuietHoursActiveProfileChanged) return 0;
    if (!buffer || bufferSize < sizeof(int)) return 0;
    int val = 0;
    memcpy(&val, buffer, sizeof(val));
    const bool active = (val != 0);
    const bool prev = g_isDnDActive.exchange(active);
    if (!g_dndInitialized.exchange(true) || prev == active) return 0;

    if (active && g_respectDnd.load()) PostEvent(NotificationsCleared{});
    ShowMode(StatusKind::DoNotDisturb, active);
    return 0;
}

NTSTATUS NTAPI WnfToastCallback(ULONG64, ULONG, void*, void*, const void*, ULONG) {
    g_notificationsWake.Set();
    return 0;
}

void SubscribeDndNotification() {
    g_dndInitialized.store(false);
    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    if (!hNtdll) return;

    auto pfnQuery = reinterpret_cast<PFN_NtQueryWnfStateData>(
        GetProcAddress(hNtdll, "NtQueryWnfStateData"));
    if (pfnQuery) {
        ULONG stamp = 0;
        ULONG size = sizeof(int);
        int val = 0;
        ULONG64 stateName = kWnfQuietHoursActiveProfileChanged;
        if (pfnQuery(&stateName, nullptr, nullptr, &stamp, &val, &size) == 0 && size >= sizeof(int)) {
            g_isDnDActive.store(val != 0);
            g_dndInitialized.store(true);
        }
    }

    auto pfnSubscribe = reinterpret_cast<PFN_RtlSubscribeWnfStateChangeNotification>(
        GetProcAddress(hNtdll, "RtlSubscribeWnfStateChangeNotification"));
    if (!pfnSubscribe) return;

    pfnSubscribe(&g_wnfDndSubscription, kWnfQuietHoursActiveProfileChanged, 0,
                 WnfDndCallback, nullptr, nullptr, 0, 0);
    // Reading the notifications is slow work for Windows, so it waits for a new one.
    if (pfnSubscribe(&g_wnfToastSubscriptions[0], kWnfToastPublished, 0, WnfToastCallback, nullptr, nullptr, 0, 0) == 0) g_toastEvents = true;
    pfnSubscribe(&g_wnfToastSubscriptions[1], kWnfNotifications, 0, WnfToastCallback, nullptr, nullptr, 0, 0);
    g_notificationsWake.Set();
}

void UnsubscribeDndNotification() {
    const HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    const auto unsubscribe = hNtdll ? reinterpret_cast<PFN_RtlUnsubscribeWnfStateChangeNotification>(
        GetProcAddress(hNtdll, "RtlUnsubscribeWnfStateChangeNotification")) : nullptr;
    for (void** subscription : {&g_wnfDndSubscription, &g_wnfToastSubscriptions[0], &g_wnfToastSubscriptions[1]}) {
        void* const old = std::exchange(*subscription, nullptr);
        if (old && unsubscribe) unsubscribe(old);
    }
    g_toastEvents = false;
}

void RemoveNotifications(std::vector<uint32_t> ids) {
    g_slowWork.Post([ids = std::move(ids)] {
        for (const uint32_t id : ids) {
            try {
                winrt::Windows::UI::Notifications::Management::UserNotificationListener::Current().RemoveNotification(id);
            } catch (const winrt::hresult_error& e) {
                Wh_Log(L"Couldn't remove a notification (0x%08X).", static_cast<uint32_t>(e.code()));
            }
        }
    });
}

// How long until the notifications are read again when nothing says there is a new one. `followUp`: the event may come
// before the notification can be read, so look again shortly after.
int NotificationsWaitMs(bool followUp, bool eventsWork) { return followUp ? 200 : eventsWork ? 30000 : 1500; }

// Whether one came without Windows saying so. `waited`: it was there the last time too, still without its words.
bool CameUnannounced(bool woken, bool waited, winrt::Windows::Foundation::TimeSpan age) { return !woken && !waited && age > std::chrono::seconds(3); }

enum class Toast {
    Show,
    NotYet,   // Windows can tell of one before its words are there: read again next time
    Leave,
};

// Scripts and consoles send these by the dozen.
bool FromAConsole(const std::wstring& app) {
    const std::wstring name = ToLowerCopy(app);
    return std::ranges::any_of(std::array{L"powershell", L"pwsh", L"cmd.exe"}, [&](const wchar_t* console) { return name.contains(console); });
}
// With a list of apps, only theirs show. A part of the name or of the app's id is enough.
bool FromAChosenApp(const std::vector<std::wstring>& chosen, const std::wstring& app, const std::wstring& id) {
    if (chosen.empty()) return true;
    const std::wstring all = ToLowerCopy(app + L"\n" + id);
    return std::ranges::any_of(chosen, [&](const std::wstring& name) { return all.contains(name); });
}
constexpr const wchar_t* kNoName = L"Notification";   // stands in for an app that doesn't say who it is

// A title that is never empty, and text cut to what there is room for. NotYet if there is nothing to say.
Toast FinishText(NotificationSnapshot& toast) {
    const bool silent = toast.title.empty() && toast.body.empty();
    if (toast.title.empty()) toast.title = toast.app.empty() ? L"New notification" : toast.app;
    for (std::wstring* text : {&toast.title, &toast.body}) {
        constexpr size_t kMostLetters = 120;
        if (text->size() > kMostLetters) *text = text->substr(0, kMostLetters) + L"...";
    }
    return silent && toast.app == kNoName ? Toast::NotYet : Toast::Show;
}

// Reads the notifications of other apps through Windows' listener, and posts the new ones.
class NotificationWatch {
    using Listener = winrt::Windows::UI::Notifications::Management::UserNotificationListener;
    using UserNotification = winrt::Windows::UI::Notifications::UserNotification;
    using AppDisplayInfo = winrt::Windows::ApplicationModel::AppDisplayInfo;

   public:
    // They were off: what came meanwhile isn't news.
    void StartFromNow() { baseline_ = winrt::clock::now(); }

    // Reads them until they are turned off or something goes wrong. Returns how long to wait then, in ms.
    Task<int> Follow() {
        using Access = winrt::Windows::UI::Notifications::Management::UserNotificationListenerAccessStatus;
        try {
            const Listener listener = Listener::Current();
            const Access access = co_await listener.RequestAccessAsync();
            if (access != Access::Allowed) {
                if (!std::exchange(troubleLogged_, true)) {
                    if (access == Access::Denied) {
                        Wh_Log(L"Windows doesn't let apps read notifications. Turn on Settings > Privacy & security > Notifications > "
                               L"\"Let apps access your notifications\", then restart the mod. Trying again meanwhile.");
                    } else {
                        Wh_Log(L"No access to the notifications yet (%d); trying again.", static_cast<int>(access));
                    }
                }
                co_return 30000;
            }
            if (std::exchange(troubleLogged_, false)) Wh_Log(L"Reading the notifications works now.");
            co_await ReadUntilOff(listener);
            co_return 0;
        } catch (const winrt::hresult_error& e) {
            if (!std::exchange(troubleLogged_, true)) Wh_Log(L"Notifications: %s (0x%08X); connecting again.", e.message().c_str(), static_cast<uint32_t>(e.code()));
        } catch (...) {
            if (!std::exchange(troubleLogged_, true)) Wh_Log(L"Notifications: something went wrong; connecting again.");
        }
        co_return 3000;
    }

   private:
    Task<> ReadUntilOff(const Listener& listener) {
        // Some processes may read them but not be told of new ones. (Our own event in SubscribeDndNotification may work
        // then.)
        Listener::NotificationChanged_revoker subscription;
        bool subscribed = false;
        try {
            subscription = listener.NotificationChanged(winrt::auto_revoke, [](auto const&, auto const&) { g_notificationsWake.Set(); });
            subscribed = true;
        } catch (...) {
            static bool logged = false;
            if (!std::exchange(logged, true) && !g_toastEvents) Wh_Log(L"Windows doesn't tell of new notifications; they are looked for every moment.");
        }
        bool followUp = false, missed = false;   // one arrived and no event said so: don't count on them
        for (bool woken = true; g_bannersEnabled.load() && !Tasks::Stopping();) {
            missed |= co_await ReadNew(listener, woken);
            if (!g_bannersEnabled.load()) StartFromNow();
            const bool again = followUp;
            followUp = co_await g_notificationsWake.Wait(NotificationsWaitMs(followUp, (subscribed || g_toastEvents) && !missed));
            woken = followUp || again;
        }
    }

    // Posts the new ones. True if one of them came without an event.
    Task<bool> ReadNew(const Listener& listener, bool woken) {
        const auto all = co_await Answered(listener.GetNotificationsAsync(winrt::Windows::UI::Notifications::NotificationKinds::Toast));
        if (!all) co_return false;
        std::set<Key> now, wordless;
        std::vector<std::pair<int64_t, NotificationSnapshot>> fresh;   // by the time they came
        std::unordered_map<std::wstring, AppDisplayInfo> iconless;
        bool missed = false;
        for (uint32_t i = 0; i < all.Size(); ++i) {
            Key key{};
            Toast what = Toast::NotYet;
            try {
                const UserNotification notification = all.GetAt(i);
                if (!notification) continue;   // dismissed meanwhile
                const auto created = notification.CreationTime();
                key = {notification.Id(), created.time_since_epoch().count()};
                if (created < baseline_ || !now.insert(key).second || seen_.contains(key)) continue;
                const auto age = winrt::clock::now() - created;
                missed |= CameUnannounced(woken, wordless_.contains(key), age);
                // Old ones turn up after a change of permission or a long break.
                if (age > std::chrono::seconds(20) || Quiet()) continue;
                NotificationSnapshot toast;
                AppDisplayInfo app{nullptr};
                what = Read(notification, toast, app);
                if (what == Toast::Show) {
                    if (!toast.icon && toast.app != kNoName) iconless.emplace(toast.app, app);
                    fresh.emplace_back(key.second, std::move(toast));
                }
            } catch (const winrt::hresult_error& e) {
                if (!NotReady(e.code())) Wh_Log(L"Couldn't read a notification (0x%08X).", static_cast<uint32_t>(e.code()));
            } catch (...) {
                Wh_Log(L"Couldn't read a notification.");
            }
            if (what == Toast::NotYet && now.erase(key)) wordless.insert(key);
        }
        seen_ = std::move(now), wordless_ = std::move(wordless);
        if (!fresh.empty()) {
            std::ranges::stable_sort(fresh, {}, &std::pair<int64_t, NotificationSnapshot>::first);
            if (g_bannersEnabled.load() && !Quiet()) {
                NotificationsArrived arrived;
                for (auto& [when, toast] : fresh) arrived.items.push_back(std::move(toast));
                PostEvent(std::move(arrived));
            }
            co_await FindIcons(iconless);   // slow, so the words went ahead
        }
        co_return missed;
    }

    Toast Read(const UserNotification& from, NotificationSnapshot& toast, AppDisplayInfo& app) const {
        toast.active = true;
        toast.windowsIds = {from.Id()};
        toast.app = kNoName;
        try {
            if (const auto info = from.AppInfo()) {
                toast.aumid = info.AppUserModelId().c_str();
                app = info.DisplayInfo();
            }
            if (app) toast.app = app.DisplayName().c_str();
        } catch (...) {
            // Some desktop programs have no such information.
        }
        if (FromAConsole(toast.app) || !FromAChosenApp(CurrentSettings()->notificationApps, toast.app, toast.aumid)) return Toast::Leave;
        if (const auto icon = icons_.find(toast.app); icon != icons_.end()) toast.icon = icon->second;
        const auto notification = from.Notification();
        if (!notification) return Toast::NotYet;
        const auto visual = notification.Visual();
        if (!visual) return Toast::NotYet;
        auto binding = visual.GetBinding(winrt::Windows::UI::Notifications::KnownNotificationBindings::ToastGeneric());
        if (!binding && visual.Bindings().Size()) binding = visual.Bindings().GetAt(0);
        if (binding) {
            const auto texts = binding.GetTextElements();
            if (texts.Size() > 0) toast.title = texts.GetAt(0).Text().c_str();
            if (texts.Size() > 1) toast.body = texts.GetAt(1).Text().c_str();
        }
        return FinishText(toast);
    }

    Task<> FindIcons(const std::unordered_map<std::wstring, AppDisplayInfo>& apps) {
        for (const auto& [name, info] : apps) {
            if (!g_bannersEnabled.load() || Tasks::Stopping()) break;
            PixelsRef icon = co_await Logo(info);
            if (!icon && !name.empty()) icon = FindAppIconByName(name);
            if (!icon) continue;
            if (icons_.size() >= kMostIcons) icons_.clear();
            icons_.emplace(name, icon);
            PostEvent(NotificationIconFound{name, icon});
        }
    }
    static Task<PixelsRef> Logo(AppDisplayInfo app) {
        BitmapPixels pixels;
        try {
            if (app && DecodeImage(co_await ReadWinRtStreamBytes(app.GetLogo({32.0f, 32.0f})), 384, &pixels)) co_return PixelsRef(WithoutMargins(std::move(pixels)));
        } catch (...) {}
        co_return PixelsRef();
    }

    static bool Quiet() { return g_respectDnd.load() && g_isDnDActive.load(); }
    // Windows' own part isn't up yet, as just after signing in.
    static bool NotReady(winrt::hresult code) { return code == E_NOTIMPL || code == REGDB_E_CLASSNOTREG; }

    // An app can replace a notification and keep its number, so the time counts as well.
    using Key = std::pair<uint32_t, int64_t>;
    static constexpr size_t kMostIcons = 64;
    std::set<Key> seen_, wordless_;   // wordless_: their words may still come
    winrt::clock::time_point baseline_ = winrt::clock::now();
    std::unordered_map<std::wstring, PixelsRef> icons_;   // by app
    bool troubleLogged_ = false;
};

Task<> NotificationsTask() {
    NotificationWatch watch;
    while (!Tasks::Stopping()) {
        if (!g_bannersEnabled.load()) {
            co_await g_notificationsWake.Wait();
            watch.StartFromNow();
            continue;
        }
        const int retry = co_await watch.Follow();
        if (retry > 0 && co_await Pause(retry)) break;
    }
}

}
