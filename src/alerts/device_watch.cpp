namespace Alerts {

// The task keeps the watcher and its subscriptions together until shutdown. Handlers borrow no task locals.
// Revokers also cover partial setup if a later subscription or Start throws.
struct DeviceWatch {
	using Watcher = winrt::Windows::Devices::Enumeration::DeviceWatcher;
	Watcher source{nullptr};
	Watcher::Added_revoker added;
	Watcher::Updated_revoker updated;
	Watcher::Removed_revoker removed;
	Watcher::EnumerationCompleted_revoker listed;
	bool started = false;

	void Start() {
		source.Start();
		started = true;
	}
	~DeviceWatch() {
		listed.revoke();
		removed.revoke();
		updated.revoke();
		added.revoke();
		if (!started) return;
		try {
			source.Stop();
		} catch (const winrt::hresult_error&) {
			// A disconnected device service may already have stopped the watcher.
		}
	}
};

}
