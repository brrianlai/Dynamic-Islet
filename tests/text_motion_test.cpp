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
	const auto size = D2D1::SizeU(320, 96);
	const auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
	ComPtr<ID2D1Bitmap1> target, pixels;
	if (FAILED(rt->CreateBitmap(size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format), &target)) ||
		FAILED(rt->CreateBitmap(size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, format), &pixels))) return false;
	rt->SetTarget(target.Get());
	Settings settings;
	r.EnsureTextFormats(settings);
	AppState state;
	state.alerts.Edit().lockKey = {true, true, 1, 100};
	const Box pill(0, 0, 184, 40), banner(0, 0, 200, Alerts::Banner::kHeight);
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
	// Words that change size: letter by letter they grow evenly, they fade as they are, and they are the usual ones at the end.
	r.resting_.outlines = TextCache::Outlines(dw);
	ComPtr<ID2D1GradientStopCollection> stops;
	ComPtr<ID2D1LinearGradientBrush> cutOff;
	const D2D1_GRADIENT_STOP ends[] = {{0.0f, IslandUI::White(1)}, {1.0f, IslandUI::White(1)}};
	if (FAILED(rt->CreateGradientStopCollection(ends, 2, &stops)) || FAILED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {100, 0}), stops.Get(), &cutOff))) return false;
	const auto grown = [&](float words, float scale, float alpha, float wide = 1.0f, ID2D1Brush* brush = nullptr) -> std::vector<BYTE> {
		auto* layout = TextCache::Get(dw, L"Disk", font.Get(), 100, 24);
		std::vector<BYTE> out;
		if (!layout) return out;
		r.resting_.BeginFrame(1.0f / 60);
		white->SetColor(IslandUI::White(alpha));
		rt->BeginDraw();
		rt->Clear(D2D1::ColorF(0, 0.0f));
		rt->SetTransform(D2D1::Matrix3x2F::Scale(words * scale * wide, words * scale) * D2D1::Matrix3x2F::Translation(20.0f, 40.0f));
		{
			const TextCache::Zoomed zoomed(words, TextCache::Zoomed::Words::kGrow);
			TextCache::DrawLayout(rt, {0, -TextCache::BaselineOf(layout)}, layout, brush ? brush : white.Get());
		}
		rt->SetTransform(D2D1::Matrix3x2F::Identity());
		CHECK(white->GetColor().a == alpha);
		D2D1_MAPPED_RECT map{};
		if (FAILED(rt->EndDraw()) || FAILED(pixels->CopyFromBitmap(nullptr, target.Get(), nullptr)) || FAILED(pixels->Map(D2D1_MAP_OPTIONS_READ, &map))) return out;
		for (UINT row = 0; row < size.height; ++row) out.insert(out.end(), map.bits + row * map.pitch, map.bits + row * map.pitch + size.width * 4);
		pixels->Unmap();
		return out;
	};
	const auto inkOf = [](const std::vector<BYTE>& picture) {
		double ink = 0;
		for (size_t i = 3; i < picture.size(); i += 4) ink += picture[i];
		return ink;
	};
	const auto heightOf = [&](const std::vector<BYTE>& picture) {
		int rows = 0;
		for (size_t row = 0; row + size.width * 4 <= picture.size(); row += size.width * 4) rows += std::any_of(picture.begin() + row, picture.begin() + row + size.width * 4, [](BYTE b) { return b > 24; });
		return rows;
	};
	for (const float scale : {1.0f, 1.25f, 1.5f}) {
		double last = 0, worst = 0;
		for (int i = 0; i <= 120; ++i) {
			const float words = 0.76f + 0.002f * static_cast<float>(i);
			const double ink = inkOf(grown(words, scale, 1.0f)) / (words * words);
			if (ink == 0) return false;
			if (last) worst = std::max(worst, std::abs(ink / last - 1));
			last = ink;
		}
		std::printf("Growing at %.2f: largest ink step %.3f%%\n", scale, worst * 100);
		CHECK(worst < 0.03);
		for (const float words : {0.8f, 0.98f}) {   // outlines, and both at once
			const double faded = inkOf(grown(words, scale, 0.98f)) / 0.98 / inkOf(grown(words, scale, 1.0f));
			CHECK(std::abs(faded - 1) < 0.01);
		}
		// The brush for words that are cut off draws them at the same size.
		CHECK(std::abs(heightOf(grown(0.6f, scale, 1.0f, 1.0f, cutOff.Get())) - heightOf(grown(0.6f, scale, 1.0f))) <= 1);
		// Narrower but as tall, the letters are narrower themselves, not just pushed together.
		CHECK(inkOf(grown(0.9999f, scale, 1.0f, 0.9f)) < 0.95 * inkOf(grown(1.0f, scale, 1.0f)));
		CHECK(std::abs(inkOf(grown(0.9999f, scale, 1.0f)) / inkOf(grown(1.0f, scale, 1.0f)) - 1) < 0.002);
	}
	// A System figure shrinks to the size it has among the others. Just before it is there, it already looks the same.
	for (const float scale : {1.0f, 1.25f, 1.5f}) {
		const auto figure = [&](float px, float zoom) {
			auto made = IslandUI::MakeFormat(dw, IslandUI::kDisplayFace, px, DWRITE_FONT_WEIGHT_SEMI_BOLD);
			auto* layout = TextCache::Get(dw, L"42", made.Get(), 200, 60, true);
			std::vector<BYTE> out;
			if (!layout) return out;
			r.resting_.BeginFrame(1.0f / 60);
			white->SetColor(IslandUI::White(1));
			rt->BeginDraw();
			rt->Clear(D2D1::ColorF(0, 0.0f));
			rt->SetTransform(D2D1::Matrix3x2F::Scale(zoom * scale, zoom * scale) * D2D1::Matrix3x2F::Translation(20.0f, 50.0f));
			{
				const TextCache::Zoomed zoomed(TextCache::FromNearest(zoom, 20.0f / 48.0f, 1.0f), TextCache::Zoomed::Words::kGrow);
				TextCache::DrawLayout(rt, {0, -TextCache::BaselineOf(layout)}, layout, white.Get());
			}
			rt->SetTransform(D2D1::Matrix3x2F::Identity());
			D2D1_MAPPED_RECT map{};
			if (FAILED(rt->EndDraw()) || FAILED(pixels->CopyFromBitmap(nullptr, target.Get(), nullptr)) || FAILED(pixels->Map(D2D1_MAP_OPTIONS_READ, &map))) return out;
			for (UINT row = 0; row < size.height; ++row) out.insert(out.end(), map.bits + row * map.pitch, map.bits + row * map.pitch + size.width * 4);
			pixels->Unmap();
			return out;
		};
		const auto small = figure(20, 1.0f);
		CHECK(inkOf(small) > 0 && figure(48, 20.0f / 48.0f * 1.0005f) == small);
	}
	// What doesn't fit is cut off on the way too: with the usual letters, with both, and with outlines.
	for (const float words : {0.995f, 0.98f, 0.9f}) {
		auto* narrow = TextCache::Get(dw, L"Disk", font.Get(), 12, 24);
		if (!narrow) return false;
		r.resting_.BeginFrame(1.0f / 60);
		white->SetColor(IslandUI::White(1));
		rt->BeginDraw();
		rt->Clear(D2D1::ColorF(0, 0.0f));
		rt->SetTransform(D2D1::Matrix3x2F::Scale(words, words) * D2D1::Matrix3x2F::Translation(20.0f, 40.0f));
		{
			const TextCache::Zoomed zoomed(words, TextCache::Zoomed::Words::kGrow);
			TextCache::DrawLayout(rt, {0, -TextCache::BaselineOf(narrow)}, narrow, white.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
		}
		rt->SetTransform(D2D1::Matrix3x2F::Identity());
		D2D1_MAPPED_RECT map{};
		if (FAILED(rt->EndDraw()) || FAILED(pixels->CopyFromBitmap(nullptr, target.Get(), nullptr)) || FAILED(pixels->Map(D2D1_MAP_OPTIONS_READ, &map))) return false;
		int within = 0, outside = 0;
		for (UINT y = 0; y < size.height; ++y) for (UINT x = 0; x < size.width; ++x) (x < 33 ? within : outside) += map.bits[y * map.pitch + x * 4 + 3];
		pixels->Unmap();
		CHECK(within > 0 && outside == 0);
	}
	constexpr const char* names[] = {"Caps Lock", "Num Lock", "USB", "Bluetooth"};
	for (int label = 0; label < 4; ++label) {
		state.alerts.Edit().lockKey.key = label == 0 ? Alerts::LockKey::Caps : Alerts::LockKey::Num;
		state.alerts.Edit().status = {true, label == 2 ? Alerts::StatusKind::Usb : Alerts::StatusKind::Bluetooth, L"Connected", label == 2 ? L"Samsung T7" : L"Headphones", 1, 100};
		const auto kind = label < 2 ? IslandKind::LockKey : IslandKind::Status;
		const Box box = label < 2 ? pill : banner;
		const float from = label < 2 ? 40.0f : 56.0f, to = from + 96.0f;   // the words, without the icon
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
					for (UINT x = UINT(from * scale); x < UINT(to * scale); ++x) ink += map.bits[y * map.pitch + x * 4 + 3];
				// The fully arrived label must match ordinary unscaled drawing pixel for pixel.
				if (frame == 35 || frame == 36) {
					std::vector<BYTE> labelPixels;
					for (UINT y = 0; y < size.height; ++y) {
						const auto* row = map.bits + y * map.pitch;
						labelPixels.insert(labelPixels.end(), row + UINT(from * scale) * 4, row + UINT(to * scale) * 4);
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
			CHECK(worst < 0.035);   // moving between pixels changes it by as much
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
		// The same words in multiple rows. Hiding the first,
		// reordering the others and inserting a new one must not transfer offsets.
		TextCache::Resting rows;
		const auto restore = wil::scope_exit([previous = std::exchange(TextCache::g_resting, &rows)] { TextCache::g_resting = previous; });
		const auto drawRow = [&](int id, float y) {
			const TextCache::Row row(&rows, id);
			return y + rows.Aside({L"0:05", font.Get()}, y);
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
			return y + labels.Aside({L"Caps Lock", font.Get()}, y);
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
