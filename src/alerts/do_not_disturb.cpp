// Watches Windows' active Do Not Disturb profile.
namespace Alerts {

void ShowMode(StatusKind kind, bool on) {
    const auto settings = CurrentSettings();
    const bool dnd = kind == StatusKind::DoNotDisturb;
    if (dnd ? settings->dndAlerts : settings->airplaneAlerts) PostEvent(StatusRaised{.kind = kind, .title = dnd ? L"Do Not Disturb" : L"Airplane mode", .on = on});
}

namespace DoNotDisturbWatch {
constexpr ULONG64 kActiveProfileChanged = 0xD83063EA3BF1C75ULL;
std::atomic<bool> initialized{false};

Wnf::Status NTAPI Changed(ULONG64 stateName, ULONG, void*, void*, const void* buffer, ULONG bufferSize) {
    if (stateName != kActiveProfileChanged || !buffer || bufferSize < sizeof(int)) return 0;
    int val = 0;
    std::memcpy(&val, buffer, sizeof(val));
    const bool active = val != 0;
    const bool prev = g_isDnDActive.exchange(active);
    if (!initialized.exchange(true) || prev == active) return 0;

    if (active && g_respectDnd.load()) PostEvent(NotificationsCleared{});
    ShowMode(StatusKind::DoNotDisturb, active);
    return 0;
}

Wnf::Subscription Subscribe(const Wnf::Functions& functions) {
    ULONG stamp = 0, size = sizeof(int);
    int val = 0;
    const bool queried = functions.query && functions.query(&kActiveProfileChanged, nullptr, nullptr, &stamp, &val, &size) == 0 && size >= sizeof(int);
    g_isDnDActive.store(queried && val != 0);
    initialized.store(queried);
    return Wnf::Subscribe(functions, kActiveProfileChanged, Changed);
}

}
}
