// DirectWrite and Direct2D on WARP, without a window or a desktop.
int main() {
	ComPtr<IDWriteFactory> dw;
	if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dw.GetAddressOf())))) return 1;
	auto font = IslandUI::MakeFormat(dw.Get(), IslandUI::kTextFace, 14, DWRITE_FONT_WEIGHT_SEMI_BOLD);
	if (!font) return 1;
	for (float dt : {1.0f / 60, 1.0f / 165}) {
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
	return g_failures ? 1 : 0;
}
