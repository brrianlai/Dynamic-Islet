// Opens the app a notification came from: its window if one is open (matched by app id or exe name), otherwise it is
// started by app id.
namespace Alerts {

std::wstring AppIdOf(HWND hwnd) {
	static constexpr PROPERTYKEY kAppId = {{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5};
	ComPtr<IPropertyStore> store;
	unique_prop id;
	if (FAILED(SHGetPropertyStoreForWindow(hwnd, IID_PPV_ARGS(&store))) || !store || FAILED(store->GetValue(kAppId, &id))) return {};
	return id.vt == VT_LPWSTR && id.pwszVal ? id.pwszVal : L"";
}

// By the app id, or else by a program with the app's name.
HWND FindNotificationApp(const std::wstring& aumid, const std::wstring& appName) {
	const std::wstring name = AppKey(appName);
	HWND named = nullptr;
	const HWND found = FindWindowThat([&](HWND hwnd) {
		if (GetWindow(hwnd, GW_OWNER) || (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return false;
		if (!aumid.empty() && EqualsNoCase(AppIdOf(hwnd), aumid)) return true;
		if (!named && name.size() >= 3 && AppKey(ProgramName(ProgramPath(hwnd))) == name) named = hwnd;
		return false;
	});
	return found ? found : named;
}

// In the background: it looks at every window, and starting an app can take a while. False when there is none to open, or
// when it stays behind the others.
bool OpenNotificationApp(const std::wstring& aumid, const std::wstring& appName) {
	if (const HWND target = FindNotificationApp(aumid, appName)) return BringToFront(target);
	if (aumid.empty()) return false;
	// Not running: Store apps (and others with a registered app id) start by id.
	static const CLSID kClsidActivationManager = {0x45BA127D, 0x10A8, 0x46EA, {0x8A, 0xB7, 0x56, 0xEA, 0x90, 0x78, 0x94, 0x3C}};
	static const IID kIidActivationManager = {0x2e941141, 0x7f97, 0x4756, {0xba, 0x1d, 0x9d, 0xec, 0xde, 0x89, 0x4a, 0x3d}};
	ComPtr<IApplicationActivationManager> activation;
	HRESULT hr = CoCreateInstance(kClsidActivationManager, nullptr, CLSCTX_LOCAL_SERVER, kIidActivationManager,
								  reinterpret_cast<void**>(activation.GetAddressOf()));
	DWORD pid = 0;
	if (SUCCEEDED(hr)) hr = activation->ActivateApplication(aumid.c_str(), nullptr, AO_NONE, &pid);
	if (FAILED(hr)) Wh_Log(L"Couldn't open %s from its notification: 0x%08X", aumid.c_str(), static_cast<unsigned>(hr));
	return SUCCEEDED(hr);
}

// Not on g_slowWork: another program that doesn't answer would hold it up.
void OpenNotification(OpenSender from) {
	Tasks::Run([](OpenSender from) -> Task<> {
		if (OpenNotificationApp(from.aumid, from.app)) RemoveNotifications(std::move(from.ids));
		co_return;
	}(std::move(from)));
}

}
