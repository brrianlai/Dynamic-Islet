// DirectWrite and Direct2D on WARP, without a window or a desktop.
bool AlertFrames(IDWriteFactory* dw) {
	Renderer r;
	r.dwriteFactory_ = dw;
	ComPtr<ID3D11Device> device;
	ComPtr<IDXGIDevice> dxgi;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr)) ||
		FAILED(device.As(&dxgi)) || FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, r.d2dFactory_.GetAddressOf())) ||
		FAILED(r.d2dFactory_->CreateDevice(dxgi.Get(), &r.d2dDevice_)) ||
		FAILED(r.d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &r.target_))) return false;
	auto* rt = r.target_.Get();
	const auto size = D2D1::SizeU(320, 80);
	const auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
	ComPtr<ID2D1Bitmap1> target, pixels;
	if (FAILED(rt->CreateBitmap(size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format), &target)) ||
		FAILED(rt->CreateBitmap(size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, format), &pixels))) return false;
	rt->SetTarget(target.Get());
	Settings settings;
	r.EnsureTextFormats(settings);
	AppState state;
	state.alerts.Edit().lockKey = {true, true, 1, 1, 100};
	const Box box(0, 0, 184, 40);
	TextCache::g_resting = &r.resting_;
	const auto reset = wil::scope_exit([] { TextCache::g_resting = nullptr; });
	// Exercise the full drawing path on both sides of the rounding threshold.
	// A new layout must not reset a label to the next pixel when its width changes.
	auto font = IslandUI::MakeFormat(dw, IslandUI::kTextFace, 14, DWRITE_FONT_WEIGHT_SEMI_BOLD);
	if (!font) return false;
	ComPtr<ID2D1SolidColorBrush> white;
	if (FAILED(rt->CreateSolidColorBrush(IslandUI::White(1), &white))) return false;
	std::vector<BYTE> first;
	for (int frame = 0; frame < 2; ++frame) {
		auto* layout = TextCache::Get(dw, L"Caps Lock", font.Get(), frame ? 100 : 120, 24);
		if (!layout) return false;
		r.resting_.BeginFrame(1.0f / 60);
		rt->BeginDraw();
		rt->Clear(D2D1::ColorF(0, 0.0f));
		const float y = frame ? 20.49005f : 20.48995f;
		TextCache::DrawLayout(rt, {0, y - TextCache::BaselineOf(layout)}, layout, white.Get());
		if (FAILED(rt->EndDraw()) || FAILED(pixels->CopyFromBitmap(nullptr, target.Get(), nullptr))) return false;
		D2D1_MAPPED_RECT map{};
		if (FAILED(pixels->Map(D2D1_MAP_OPTIONS_READ, &map))) return false;
		for (UINT row = 0; row < size.height; ++row) {
			const auto* start = map.bits + row * map.pitch;
			if (!frame) first.insert(first.end(), start, start + size.width * 4);
			else CHECK(std::equal(start, start + size.width * 4, first.data() + row * size.width * 4));
		}
		pixels->Unmap();
	}
	CHECK(std::ranges::any_of(first, [](BYTE b) { return b != 0; }));
	constexpr const char* names[] = {"Caps Lock", "Num Lock", "USB", "Bluetooth"};
	for (int label = 0; label < 4; ++label) {
		state.alerts.Edit().lockKey.key = label == 0 ? Alerts::LockKey::Caps : Alerts::LockKey::Num;
		state.alerts.Edit().status = {true, label == 2 ? Alerts::StatusKind::Usb : Alerts::StatusKind::Bluetooth, L"Connected", label == 2 ? L"Samsung T7" : L"Headphones", 1, 100};
		const auto kind = label < 2 ? IslandKind::LockKey : IslandKind::Status;
		for (float scale : {1.0f, 1.25f, 1.5f}) {
			double last = 0, worst = 0;
			std::vector<BYTE> settled;
			for (int frame = 0; frame <= 45; ++frame) {
				const float since = frame / 60.0f;
				const double now = 10.0 + since;
				BeginFrame(now);
				r.BeginFrameResources();
				r.resting_.BeginFrame(1.0f / 60);
				rt->BeginDraw();
				rt->Clear(D2D1::ColorF(0, 0.0f));
				rt->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
				// Isolate the swap zoom from intentional opacity and icon changes.
				const PillContext ctx{r, state, settings, now};
				if (frame < 36) r.DrawFading(ctx, state, kind, box, nullptr, {box.W(), box.H()}, 1, PillSwap::ArrivalZoom(since));
				else ProviderFor(kind).Draw(ctx, box);
				if (FAILED(rt->EndDraw()) || FAILED(pixels->CopyFromBitmap(nullptr, target.Get(), nullptr))) return false;
				D2D1_MAPPED_RECT map{};
				if (FAILED(pixels->Map(D2D1_MAP_OPTIONS_READ, &map))) return false;
				double ink = 0;
				for (UINT y = 0; y < size.height; ++y)
					for (UINT x = UINT(40 * scale); x < UINT(136 * scale); ++x) ink += map.bits[y * map.pitch + x * 4 + 3];
				// The fully arrived label must match ordinary unscaled drawing pixel for pixel.
				if (frame == 35 || frame == 36) {
					std::vector<BYTE> labelPixels;
					for (UINT y = 0; y < size.height; ++y) {
						const auto* row = map.bits + y * map.pitch;
						labelPixels.insert(labelPixels.end(), row + UINT(40 * scale) * 4, row + UINT(136 * scale) * 4);
					}
					if (frame == 35) settled = std::move(labelPixels);
					else CHECK(labelPixels == settled);
				}
				pixels->Unmap();
				if (ink == 0) return false;
				if (last) worst = std::max(worst, std::abs(ink / last - 1));
				last = ink;
			}
			std::printf("%s at %.2f: largest ink step %.3f%%\n", names[label], scale, worst * 100);
			CHECK(worst < 0.02);
		}
	}
	return true;
}

int main() {
	ComPtr<IDWriteFactory> dw;
	if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dw.GetAddressOf())))) return 1;
	auto font = IslandUI::MakeFormat(dw.Get(), IslandUI::kTextFace, 14, DWRITE_FONT_WEIGHT_SEMI_BOLD);
	if (!font) return 1;
	for (float dt : {1.0f / 60, 1.0f / 165}) {
		// The same draw site and same words in multiple rows. Hiding the first,
		// reordering the others and inserting a new one must not transfer offsets.
		TextCache::Resting rows;
		const auto restore = wil::scope_exit([previous = std::exchange(TextCache::g_resting, &rows)] { TextCache::g_resting = previous; });
		const auto drawRow = [&](int id, float y) {
			const TextCache::Row row(&rows, id);
			return y + rows.Aside(std::source_location::current(), y);
		};
		rows.BeginFrame(dt);
		CHECK(drawRow(1, 10.48f) == 10);
		CHECK(drawRow(2, 30.51f) == 31);
		CHECK(drawRow(3, 50.48f) == 50);
		rows.BeginFrame(dt);
		CHECK(drawRow(2, 30.51f) == 31);
		CHECK(drawRow(3, 50.48f) == 50);
		rows.BeginFrame(dt);
		CHECK(drawRow(3, 50.48f) == 50);
		CHECK(drawRow(4, 10.51f) == 11);
		CHECK(drawRow(2, 30.51f) == 31);
		CHECK(!rows.Settling() && !rows.row.list);

		// A replacement layout straddles the nearest-pixel boundary. Interruption swaps
		// the draw order of the two pills, but each label must keep its own baseline.
		TextCache::Resting labels;
		auto draw = [&](unsigned slot, float width, float y) {
			labels.pill = slot;
			auto* layout = TextCache::Get(dw.Get(), L"Caps Lock", font.Get(), width, 24);
			CHECK(layout && layout->GetMaxWidth() == width);
			return y + labels.Aside(std::source_location::current(), y);
		};
		labels.BeginFrame(dt);
		CHECK(draw(2, 120, 20.48995f) == 20);
		CHECK(draw(3, 120, 20.49005f) == 21);
		labels.BeginFrame(dt);
		CHECK(std::fabs(draw(3, 100, 20.48995f) - 21) < 0.001f);
		CHECK(std::fabs(draw(2, 100, 20.49005f) - 20) < 0.001f);
	}
	CHECK(AlertFrames(dw.Get()));
	return g_failures ? 1 : 0;
}
