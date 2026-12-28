// Windows Notification Facility entry points used by the notification watches.
namespace Alerts::Wnf {

using Status = LONG;
using Callback = Status(NTAPI*)(ULONG64, ULONG, void*, void*, const void*, ULONG);
using SubscribeFn = Status(NTAPI*)(void**, ULONG64, ULONG, Callback, void*, const void*, ULONG, ULONG);
using UnsubscribeFn = Status(NTAPI*)(void*);
using QueryFn = Status(NTAPI*)(const ULONG64*, const void*, const void*, ULONG*, void*, ULONG*);

struct Functions {
    SubscribeFn subscribe = nullptr;
    UnsubscribeFn unsubscribe = nullptr;
    QueryFn query = nullptr;
};

const Functions& Native() {
    static const Functions functions = [] {
        const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (!ntdll) return Functions{};
        return Functions{
            reinterpret_cast<SubscribeFn>(GetProcAddress(ntdll, "RtlSubscribeWnfStateChangeNotification")),
            reinterpret_cast<UnsubscribeFn>(GetProcAddress(ntdll, "RtlUnsubscribeWnfStateChangeNotification")),
            reinterpret_cast<QueryFn>(GetProcAddress(ntdll, "NtQueryWnfStateData")),
        };
    }();
    return functions;
}

void Unsubscribe(void* subscription) { Native().unsubscribe(subscription); }
using Subscription = wil::unique_any<void*, decltype(&Unsubscribe), Unsubscribe>;

bool CanSubscribe() { return Native().subscribe && Native().unsubscribe; }

Subscription Subscribe(ULONG64 stateName, Callback callback) {
    Subscription subscription;
    if (CanSubscribe() && Native().subscribe(subscription.put(), stateName, 0, callback, nullptr, nullptr, 0, 0) != 0) subscription.reset();
    return subscription;
}

}
