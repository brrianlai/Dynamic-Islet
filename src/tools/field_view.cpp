// A line of text that is typed in, such as the name of a timer or a reminder. What is typed is in form_keys.cpp.
namespace Tools {

class FieldView : ToolPart {
   public:
	using ToolPart::ToolPart;

	// Enter with nothing to start or save shakes the fields.
	float Shake(double now) {
		const float el = MotionSince(g_form.refusedAt, now);
		if (el < 0.0f || el > 0.5f) return 0.0f;
		KeepAnimating();
		return 6.0f * std::exp(-el * 7.0f) * std::sin(el * 38.0f);
	}

	// It scrolls to keep the caret in view: at once for what is typed, and gliding when the keys come, go, or leap to an end.
	struct Look {
		D2D1_COLOR_F tint;               // of the caret and what is selected
		bool title = false;              // the hint is the page's title until something is typed
		std::optional<Box> within = {};  // the list it is in: it takes no clicks outside of that
	};
	void Draw(IslandUI::Ui& ui, int id, const Box& box, float px, const wchar_t* hint, double now, bool live, const Look& look) {
		TextField& field = *g_form.Text(id);
		const bool typing = live && IslandKeys::active && g_form.focus == id;
		const float round = 9.0f;
		if (!look.within) core_.FillRound(box, round, IslandUI::White(Fill::kCard * kit_.Hover(id) * (1.0f - kit_.Focused(id, live))));   // a row of a list has a card already
		const Box area = look.within ? box.Overlap(*look.within) : box;
		if (live && area.H() > 0.0f) core_.AddHit(HitKind::Tool, id, area);
		kit_.KeysHere(id, box, round, live && g_form.tabbed);

		const float inner = box.right - box.left - 2.0f * kLinePad;
		IDWriteTextFormat* font = ui.Font(px, DWRITE_FONT_WEIGHT_SEMI_BOLD);
		if (!font || !core_.dwriteFactory_ || inner <= 0.0f) return;
		font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
		font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
		font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
		IDWriteTextLayout* layout = TextCache::Get(core_.dwriteFactory_.Get(), field.text, font, 8000.0f, box.bottom - box.top);
		auto xOf = [&](size_t pos) {
			DWRITE_HIT_TEST_METRICS m{};
			float x = 0.0f, y = 0.0f;
			if (layout) layout->HitTestTextPosition(static_cast<UINT32>(pos), FALSE, &x, &y, &m);
			return x;
		};
		const float width = xOf(field.text.size());
		float left = box.left + kLinePad;
		// A click lands where it was made, before the line scrolls under it.
		if (typing && g_form.clickFraction >= 0.0f) {
			const float x = box.left + g_form.clickFraction * (box.right - box.left) - left + fieldScroll_;
			BOOL trailing = FALSE, inside = FALSE;
			DWRITE_HIT_TEST_METRICS m{};
			size_t pos = 0;
			if (layout && SUCCEEDED(layout->HitTestPoint(x, 1.0f, &trailing, &inside, &m))) {
				pos = m.textPosition + (trailing ? m.length : 0);
			}
			field.MoveTo(pos, false);
		}
		if (typing) {
			const float caret = xOf(field.caret);
			const float ahead = caret < width - 0.5f ? kSeen : 0.0f;   // some of what comes next, clear of the fade
			field.scroll = std::clamp(field.scroll, caret - inner + ahead, std::max(caret - inner + ahead, caret - kSeen));
		} else {
			field.scroll = 0.0f;   // left alone, it shows its beginning
		}
		field.scroll = std::clamp(field.scroll, 0.0f, std::max(0.0f, width - inner));
		const float scroll = GlideTo(field, typing);
		left -= scroll;
		if (typing) g_form.clickFraction = -1.0f;

		const float cy = (box.top + box.bottom) * 0.5f, half = px * 0.64f, textTop = box.top + kit_.CapsOf(ui, px, DWRITE_FONT_WEIGHT_SEMI_BOLD).shift;
		core_.target_->PushAxisAlignedClip(D2D1::RectF(box.left + kLinePad - 2.0f, box.top, box.right - kLinePad + 2.0f, box.bottom),
										   D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
		const float caretSeen = SmoothStep01(caretSeen_.Ramp(typing ? 1.0f : 0.0f, Fades::kGone.sec));   // the selection's too
		if (field.HasSelection() && caretSeen > 0.003f) {
			if (ID2D1SolidColorBrush* b = core_.AcquireBrush(SystemColor::A(look.tint, 0.42f * caretSeen))) {
				core_.target_->FillRoundedRectangle(
					D2D1::RoundedRect(D2D1::RectF(left + xOf(field.SelStart()) - 1.0f, cy - half, left + xOf(field.SelEnd()) + 1.0f, cy + half),
									  3.0f, 3.0f), b);
			}
		}
		if (layout) {
			// It fades out at the end where there is more. The fade grows with what is cut off, so it never pops in.
			const float from = box.left + kLinePad - 2.0f, to = box.right - kLinePad + 2.0f, long_ = to - from;
			const float before = std::clamp(2.0f * scroll, 0.0f, kFade) / long_, after = std::clamp(2.0f * (width - inner - scroll), 0.0f, kFade) / long_;
			const D2D1_COLOR_F ink = IslandUI::White(Ink::kPrimary), none = IslandUI::White(0.0f);
			const D2D1_GRADIENT_STOP stops[] = {{0.0f, before > 0.0f ? none : ink}, {before, ink}, {1.0f - after, ink}, {1.0f, after > 0.0f ? none : ink}};
			ID2D1Brush* b = core_.AcquireBrush(ink);
			if (before > 0.0f || after > 0.0f) b = core_.UseLinearGradient(fieldFade_, stops, 4, {from, 0.0f}, {to, 0.0f});
			if (b) {
				TextCache::DrawLayout(core_.target_.Get(), D2D1::Point2F(left, textTop), layout, b, D2D1_DRAW_TEXT_OPTIONS_NONE, &field);
			}
		}
		const float blink = static_cast<float>(std::fmod(std::max(0.0, now - g_form.caretAt), 1.06));
		const float caretA = caretSeen * (1.0f - SmoothStep01((blink - 0.46f) / 0.12f) + SmoothStep01((blink - 0.94f) / 0.12f));
		if (!field.HasSelection() && caretA > 0.01f) {
			if (ID2D1SolidColorBrush* b = core_.AcquireBrush(SystemColor::A(look.tint, caretA))) {
				const float x = left + xOf(field.caret);
				core_.target_->FillRectangle(D2D1::RectF(x - 0.8f, cy - half, x + 0.8f, cy + half), b);
			}
		}
		core_.target_->PopAxisAlignedClip();
		if (field.text.empty() && hint) {
			const D2D1_COLOR_F ink = look.title ? IslandUI::Mix(IslandUI::White(1.0f), SystemColor::kFaintLabel, caretSeen) : SystemColor::kFaintLabel;
			kit_.Label(ui, hint, px, look.title ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM, D2D1::RectF(box.left + kLinePad, box.top, box.right - kLinePad, box.bottom), ink);
		}
		if (typing) KeepAnimatingGently();
	}

	// Where the field shows its text from.
	float GlideTo(TextField& field, bool typing) {
		const bool turned = std::exchange(fieldTyping_, typing) != typing, leapt = std::exchange(field.leapt, false);
		const bool typed = std::exchange(fieldText_, field.text) != field.text;
		fieldGlides_ = !typed && (fieldGlides_ || turned || leapt);
		if (!fieldGlides_) fieldScroll_ = field.scroll;
		fieldScroll_.To(field.scroll, Springs::kSlide, 0.05f);
		fieldGlides_ = fieldScroll_.Moving();
		return fieldScroll_;
	}
	static constexpr float kLinePad = 10.0f;
	Animated fieldScroll_;   // on its way to the field's own

   private:
	static constexpr float kFade = 22.0f, kSeen = 16.0f;   // for a name that is too long: its fade, and what shows beside the caret
	RenderCore::LinearGradientSlot fieldFade_;
	Animated caretSeen_;
	bool fieldGlides_ = false, fieldTyping_ = false;
	std::wstring fieldText_;
};

}
