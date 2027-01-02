// The player's timeline, with the time on each side of it. Without a length, it goes, and the buttons move up.
namespace Media {

class Timeline {
   public:
	// On another song or source, the old times fade out as the new ones come in, with the title.
	struct Times { std::wstring elapsed, left; };

	explicit Timeline(RenderCore& core) : core_(core) {}
	const Times& Shown() const { return times_; }

	// How far it has gone, 0..1. Once a frame, before what goes by it is drawn.
	float StepAway(const State& media, double now) {
		// Some players name a song before they say how long it is.
		constexpr double kPatience = 1.0;
		const bool here = seen_.Here();
		if (media.HasLength()) lengthless_.reset();
		else if (media.IsLive()) lengthless_ = now - kPatience;   // that is certain
		else if (!lengthless_) lengthless_ = here ? now : now - kPatience;
		const bool goes = lengthless_ && now - *lengthless_ >= kPatience;
		if (lengthless_ && !goes) DrawAgainAt(*lengthless_ + kPatience);
		return std::clamp(away_.Travel(goes ? 1.0f : 0.0f, Springs::kSlide), 0.0f, 1.0f);
	}
	void StepThickness() {
		const bool on = g_store.pointer.Hovered(HitKind::Scrubber) == 0 || g_store.pointer.scrubbing || KeysOn({HitKind::Scrubber, 0});
		scrubGrow_.To(on ? 1.0f : 0.0f, Springs::kSwell);
	}
	void Draw(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, double now, float mix, const MakesWay& way) {
		if (state.media->playing.Shown()) KeepAnimatingGently();
		// On its way out, it keeps what it showed.
		if (state.media->HasLength() || !timesSeen_.Here()) {
			duration_ = std::max(0.0, SecondsOf(state.media->endTicks));
			progress_ = StepProgress(*state.media, duration_, seconds_);
		}
		const float can = std::clamp(seekable_.To(state.media->CanSeek() || !state.media->HasLength() ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);

		const float y = rect.top + std::lerp(MediaLayout::kScrubberY, LyricsPaneLayout::kRowY, mix);
		const float inset = std::lerp(MediaLayout::kScrubMargin + MediaLayout::kScrubBarLeftInset, LyricsPaneLayout::kBarInset, mix);
		const float left = rect.left + inset, right = rect.right - inset;
		const float shown = (1.0f - way.away * mix) * (1.0f - SmoothStep01(away_ * 2.2f));   // beside the lyrics it is on the speaker's row
		if (shown <= 0.003f) return;
		const RenderCore::Fade fade(core_, shown);
		if (shown > 0.5f && state.media->CanSeek()) {   // elsewhere it only shows the time
			core_.AddHit(HitKind::Scrubber, 0, D2D1::RectF(left - MediaLayout::kScrubHitPadX, y - MediaLayout::kScrubHitHalfHeight,
														   right + MediaLayout::kScrubHitPadX, y + MediaLayout::kScrubHitHalfHeight),
						 0, RenderCore::Outline{D2D1::RectF(left, y - kThickBar, right, y + kThickBar), kThickBar});
		}
		if (core_.hitsEnabled_) {
			core_.frameScrubL_ = core_.ToClient(left, y).x;
			core_.frameScrubR_ = core_.ToClient(right, y).x;
			core_.frameScrubValid_ = true;
		}
		const Transformed pushed(core_.target_.Get(), D2D1::Matrix3x2F::Translation(way.push * mix, 0.0f));

		const auto written = [](int64_t s) { return std::format(L"{}:{:02}", s / 60, s % 60); };
		const TrackTimes times = ShownTrackTimes(seconds_, duration_);
		Times shownTimes{written(times.elapsed), settings.showTotalTime ? written(times.total) : L"-" + written(times.left)};
		timeLeft_.Step(shownTimes.left, settings.showTotalTime);
		DrawTimes(std::move(shownTimes), left, right, y, now);

		// No thumb: it gets thicker under the pointer and while it is dragged. One that can't be moved is thinner and dimmer.
		const float grown = scrubGrow_, half = (kThinBar + (kThickBar - kThinBar) * grown) * std::lerp(kFixedThick, 1.0f, can);
		const D2D1_RECT_F track = D2D1::RectF(left, y - half, right, y + half);
		core_.FillRound(track, half, IslandUI::White(0.20f + 0.06f * grown));
		const float end = left + (right - left) * progress_;
		if (end - left <= 0.5f) return;
		core_.target_->PushAxisAlignedClip(D2D1::RectF(left - 1.0f, track.top - 1.0f, end, track.bottom + 1.0f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
		core_.FillRound(track, half, IslandUI::White(std::lerp(kFixedInk, 0.92f, can) + 0.08f * grown));
		core_.target_->PopAxisAlignedClip();
	}

   private:
	static constexpr float kThinBar = 2.5f, kThickBar = 4.25f;   // half of its thickness, at rest and under the pointer or the keys
	static constexpr float kFixedThick = 0.6f, kFixedInk = 0.55f;    // of one that can't be moved: how much of that, and how bright

	// 0..1, gliding to a skip or a click. `seconds`: without the glide.
	float StepProgress(const State& media, double duration, double& seconds) {
		seconds = std::clamp(ShownPositionSec(media), 0.0, duration);
		const bool dragged = g_store.pointer.scrubbing;
		float progress = duration > 0.0 ? static_cast<float>(seconds / duration) : 0.0f;
		if (dragged) {
			progress = std::clamp<float>(g_store.pointer.scrubDragFraction, 0.0f, 1.0f);
			seconds = duration * progress;
		}
		const bool grabbed = !std::exchange(scrubHeld_, dragged) && dragged;
		const bool leaped = !dragged && std::fabs(progress - scrubLast_) * duration > 0.7;
		scrubLast_ = progress;
		return scrubShown_.Ride(progress, grabbed || leaped);
	}

	void DrawTimes(Times shown, float left, float right, float y, double now) {
		const bool here = timesSeen_.Here();
		if (const double at = core_.titles_.songSwap_.at; at != timesSwapAt_) {
			timesSwapAt_ = at;
			timesBefore_ = here ? times_ : Times{};
		}
		times_ = std::move(shown);
		ScrollingText::SongTextMotion change;
		if (!core_.titles_.SongTextMotionAt(now, change) || timesBefore_.elapsed.empty()) change = {};
		constexpr float kRoom = 52.0f;   // room for the times of a song of an hour or more
		const auto draw = [&](const Times& t, float alpha, bool rolls) {
			if (alpha <= 0.01f) return;
			const auto time = [&](const std::wstring& text, float from, DWRITE_TEXT_ALIGNMENT side, float seen = 1.0f, float dy = 0.0f) {
				const float low = IslandUI::FiguresBelowMiddle(core_.Kit(), 11, DWRITE_FONT_WEIGHT_SEMI_BOLD);
				IslandUI::Text(core_.Kit(), text, 11, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(from, y + dy - low - 10.0f, from + kRoom, y + dy - low + 10.0f),
							   SystemColor::A(SystemColor::kSecondaryLabel, kQuieter * alpha * seen), side, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
			};
			time(t.elapsed, left - kBarGap - kRoom, DWRITE_TEXT_ALIGNMENT_TRAILING);
			const auto last = [&](const std::wstring& text, float seen, float dy) { time(text, right + kBarGap, DWRITE_TEXT_ALIGNMENT_LEADING, seen, dy); };
			if (rolls) timeLeft_.Draw(11.0f, last);
			else last(t.left, 1.0f, 0.0f);
		};
		if (change.outA > 0.0f) draw(timesBefore_, change.outA, false);
		draw(times_, change.inA, true);
	}

	RenderCore& core_;
	std::optional<double> lengthless_;   // since when there has been no length
	Animated away_, seekable_;
	Presence seen_;
	double duration_ = 0.0, seconds_ = 0.0;
	float progress_ = 0.0f;
	SliderGlide scrubShown_;
	float scrubLast_ = 0.0f;        // to notice a jump
	bool scrubHeld_ = false;
	Animated scrubGrow_;
	Times times_, timesBefore_;
	RollingText timeLeft_;          // the one at the right, which a setting changes to the song's length
	double timesSwapAt_ = -10.0;    // the change they were last kept for
	Presence timesSeen_;
};

}
