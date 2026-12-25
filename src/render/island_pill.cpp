// The pill: its surface, what it shows, and one thing giving way to another.
namespace PillSwap {
// Alerts come, go and take over from one another by fading, with the music and the clock too.
bool IsAlert(IslandKind kind) { return !ProviderFor(kind).CrossFades(); }
bool IsBatteryAlert(IslandKind kind, const Alerts::State& alerts) { return kind == IslandKind::Status && Alerts::IsBattery(alerts.status.kind); }
// How far the new thing has come up. With an alert, it would be words over words, so there it waits for the old one to be
// nearly gone.
float Arrived(double swapAt, bool withAlert, double now) {
    return FadeIn(MotionSince(swapAt, now), withAlert ? Fades::kAfter : Fades::kSlowIn);
}
// The battery on the closed island, which its alerts take over. Not from the player or a tab.
std::optional<Alerts::ClosedBattery> BatteryOf(const IdleStrip& idle, const D2D1_SIZE_F& size) {
    return size.height <= IdleStripLayout::kHeight ? idle.battery_ : std::nullopt;
}
}  // namespace PillSwap

// After an alert, the closed pill may still be on its way to its size, as when the weather's words change just then. What is
// on it is laid out for that size until it gets there, or it would hop to where the smaller pill has room for it.
bool Renderer::Late(const PillLook& look, IslandKind kind, const Box& content) {
    return (PillSwap::IsAlert(kind) || (PillSwap::IsAlert(look.prevKind) && look.size.height <= IdleStripLayout::kHeight + 2.0f)) &&
           std::fabs(content.W() - look.size.width * look.zoom) > 0.5f;
}

void Renderer::DrawPill(const AppState& state, const Settings& settings, const Activity& activity, D2D1_RECT_F rect, float scale, double now, bool primaryPill) {
    // Content that is too small to click turns this off for itself. The other pill must not inherit that.
    hitsEnabled_ = true;
    const Box resting(rect);
    const Box pill = Around(resting.Center(), resting.W() * scale * 0.5f, resting.H() * scale * 0.5f);
    const float size = SizeScale(settings), radius = PillRadius(pill, size);
    DrawPillSurface(pill, radius, settings);

    // The content is laid out at its own size, about the middle of the pill.
    const Transformed sized(target_.Get(), D2D1::Matrix3x2F::Scale(size, size, pill.Center()));
    const Box content = Around(pill.Center(), pill.W() * 0.5f / size, pill.H() * 0.5f / size);
    const PillContext context{*this, state, settings, now, nullptr, !primaryPill};

    PillLook& look = primaryPill ? mainLook_ : sideLook_;
    look.zoom = scale;
    StepLook(look, state, activity, primaryPill, size, now);
    if (primaryPill) look.vanish.Step({content.W() / scale, content.H() / scale}, look.size, islandHiding_, look.wasVisible);
    look.wasVisible = pill.W() > 4.0f && pill.H() > 4.0f;
    if (look.vanish.Whole()) DrawContent(look, context, activity.kind, content, radius / size);
    else DrawVanishing(look, context, activity.kind, content, radius / size);
}

// What the pill shows, laid out for `content`.
void Renderer::DrawContent(PillLook& look, const PillContext& context, IslandKind kind, const Box& content, float radius) {
    look.height = content.H();
    look.width = look.size.width;
    const float since = MotionSince(look.swapAt, context.now);
    if (look.handover) {
        DrawBatteryHandover(look, context, kind, content, radius);
    } else if (since >= 0.0f && (since < 0.6f || (since < 2.0f && Late(look, kind, content)))) {
        DrawSwap(look, context, kind, content, radius, since);
    } else {
        look.leaving.reset();
        look.width = content.W() / look.zoom;
        ProviderFor(kind).Draw(context, content);
    }
}

// The same while the whole island goes away or comes back, cut to the shape it has by now. What leaves can't be clicked.
void Renderer::DrawVanishing(PillLook& look, const PillContext& context, IslandKind kind, const Box& content, float radius) {
    if (look.vanish.Alpha() <= 0.01f) return;
    const ComPtr<ID2D1Geometry> shape = GetShapeGeometry(content, radius);
    ID2D1Layer* layer = shape ? AcquireLayer() : nullptr;
    if (!layer) return;
    const size_t clickable = frameHits_.size();
    const bool scrubbable = frameScrubValid_;
    target_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), shape.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), look.vanish.Alpha(), nullptr, D2D1_LAYER_OPTIONS_NONE), layer);
    {
        const float zoom = look.vanish.Zoom();
        const Transformed zoomed(target_.Get(), D2D1::Matrix3x2F::Scale(zoom, zoom, content.Center()));
        const D2D1_SIZE_F laid = look.vanish.Laid();
        const Box own = Around(content.Center(), laid.width * look.zoom * 0.5f, laid.height * look.zoom * 0.5f);
        DrawContent(look, context, kind, own, PillRadius(own, 1.0f));
    }
    target_->PopLayer();
    if (!islandHiding_) return;
    frameHits_.resize(clickable);
    frameScrubValid_ = scrubbable;
}

// Notices that the pill shows something else, and keeps what it needs of the old thing until that is gone.
void Renderer::StepLook(PillLook& look, const AppState& state, const Activity& activity, bool primaryPill, float size, double now) {
    using namespace PillSwap;
    const IslandKind kind = activity.kind;
    const double item = ProviderFor(kind).Item(state);
    // Clock to music and back as well. A paused player draws no frames, so "was on screen" is what counts, not how recently.
    const bool sameLook = Media::g_ui.idle || idleMix_ > 0.001f;
    // Open, only its pages may differ, and they turn by themselves.
    const bool pages = ProviderFor(kind).HasTabs() && ProviderFor(look.kind).HasTabs() && look.height > Journey::kEndHeight;
    const bool fades = !primaryPill || IsAlert(kind) || IsAlert(look.kind) || !(sameLook || pages);
    const bool changed = kind != look.kind || item != look.item;
    if (look.valid && changed && fades && look.wasVisible) {
        const bool comes = !IsAlert(look.kind) && IsBatteryAlert(kind, *state.alerts), goes = !IsAlert(kind) && IsBatteryAlert(look.kind, *look.alerts);
        const bool hiding = primaryPill && islandHiding_;
        const bool handover = primaryPill && !ReduceMotion() && !hiding && look.vanish.Whole() && (comes || goes);
        if (handover) {
            if (!look.handover) look.arrived = comes ? 0.0f : 1.0f;
            look.battery = BatteryOf(idle_, look.size);
        }
        look.handover = handover;
        // One that hadn't come up yet is passed over: the one before it goes on fading out.
        const float up = Arrived(look.swapAt, IsAlert(look.kind) || IsAlert(look.prevKind), now);
        if (handover || up > 0.02f || MotionSince(look.swapAt, now) > 0.6f) {
            look.prevAlpha = up;
            look.prevZoom = look.vanish.Zoom();
            look.prevHeld = look.vanish.Held();
            look.swapHidden = hiding;
            look.prevKind = look.kind;
            look.prevSize = {look.width, look.size.height};   // the pill may still have been closing over something
            // Still opening or closing, it isn't laid out as it is at rest.
            if (ProviderFor(look.kind).HasTabs() && look.height > IdleStripLayout::kHeight + 12.0f) look.prevSize.height = look.height;
            look.swapAt = now;
            look.leaving.reset();
            if (IsAlert(look.kind)) {   // by now it may be gone from the state
                look.leaving = state;
                look.leaving->alerts = look.alerts;
                look.leaving->tools = look.tools;
            }
        }
        if (!hiding) {   // it goes on fading from where it was, and what comes is all there
            look.prevAlpha *= look.vanish.Alpha();
            look.vanish.Reset();
        }
    } else if (changed) {
        look.swapAt = -10.0;
        look.handover = false;
    }
    look.kind = kind;
    look.item = item;
    look.valid = true;
    if (!primaryPill || !islandHiding_) look.size = {activity.Rest().width / size, activity.Rest().height / size};   // what leaves stays as large as it was
    if (IsAlert(kind)) look.alerts = state.alerts, look.tools = state.tools;
}

// One thing of a swap, faded and a little smaller. With an alert, each is laid out at its own size, however far the pill has
// got, and cut to the pill's shape. The open island grows and shrinks with the pill instead.
void Renderer::DrawFading(const PillContext& context, const AppState& from, IslandKind kind, const Box& content, ID2D1Geometry* shape, D2D1_SIZE_F size,
                          float alpha, float zoom, bool held) {
    ID2D1Layer* layer = AcquireLayer();
    if (alpha <= 0.01f && !layer) return;
    const Transformed zoomed(target_.Get(), D2D1::Matrix3x2F::Scale(zoom, zoom, content.Center()));
    if (layer) {
        target_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), shape, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), alpha, nullptr, D2D1_LAYER_OPTIONS_NONE), layer);
    }
    const bool ownSize = shape && (held || PillSwap::IsAlert(kind) || size.height <= IdleStripLayout::kHeight + 2.0f);
    ProviderFor(kind).Draw(PillContext{*this, from, context.settings, context.now, nullptr, context.beside}, ownSize ? Around(content.Center(), size.width * 0.5f, size.height * 0.5f) : content);
    if (layer) target_->PopLayer();
}

// The old thing fades out and shrinks a touch, while the new one fades in and settles from 96 %.
void Renderer::DrawSwap(const PillLook& look, const PillContext& context, IslandKind kind, const Box& content, float radius, float since) {
    KeepAnimating();
    const bool withAlert = PillSwap::IsAlert(kind) || PillSwap::IsAlert(look.prevKind);
    const auto grown = [&look](const D2D1_SIZE_F& size) { return D2D1::SizeF(size.width * look.zoom, size.height * look.zoom); };
    const ComPtr<ID2D1Geometry> shape = withAlert ? GetShapeGeometry(content, radius) : nullptr;
    const float gone = FadeIn(since, withAlert ? Fades::kOut : Fades::kIn), oldAlpha = look.prevAlpha * (1.0f - gone);
    const float newAlpha = PillSwap::Arrived(look.swapAt, withAlert, context.now);
    const size_t clickable = frameHits_.size();
    const bool scrubbable = frameScrubValid_;
    if (oldAlpha > 0.01f) DrawFading(context, look.leaving ? *look.leaving : context.state, look.prevKind, content, shape.Get(), grown(look.prevSize), oldAlpha, look.prevZoom * (1.0f - 0.04f * gone), look.prevHeld);
    frameHits_.resize(clickable);   // it is on its way out
    frameScrubValid_ = scrubbable;
    if (newAlpha <= 0.01f || (look.swapHidden && islandHiding_)) return;
    DrawFading(context, context.state, kind, content, shape.Get(), grown(look.size), newAlpha, std::min(1.0f, 0.96f + 0.0412f * SpringCurve(std::max(0.0f, since - 0.08f), Springs::kArrive)));
}

// Between the closed island and a battery alert, the battery itself moves from the one to the other.
void Renderer::DrawBatteryHandover(PillLook& look, const PillContext& context, IslandKind kind, const Box& content, float radius) {
    const bool alert = PillSwap::IsAlert(kind);
    const float way = look.arrived.To(alert ? 1.0f : 0.0f, Springs::kSlide), closedAlpha = 1.0f - SmoothStep01(way / 0.45f);
    const D2D1_SIZE_F rest = alert ? look.prevSize : look.size, size = {rest.width * look.zoom, rest.height * look.zoom};
    const ComPtr<ID2D1Geometry> shape = GetShapeGeometry(content, radius);
    const size_t clickable = frameHits_.size();
    const bool scrubbable = frameScrubValid_;
    idle_.batteryAway_ = true;
    DrawFading(context, context.state, alert ? look.prevKind : kind, content, shape.Get(), size, closedAlpha, 1.0f);   // also unseen: it says where its battery goes
    idle_.batteryAway_ = false;
    if (!alert) look.battery = PillSwap::BatteryOf(idle_, size);
    if (alert || closedAlpha < 0.5f) {
        frameHits_.resize(clickable);
        frameScrubValid_ = scrubbable;
    }
    ID2D1Layer* layer = AcquireLayer();
    if (layer) target_->PushLayer(D2D1::LayerParameters(content, shape.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE), layer);
    alerts_.DrawBatteryAlert(!alert && look.leaving ? *look.leaving : context.state, content, {way, look.battery});
    if (layer) target_->PopLayer();
    if (look.arrived.Moving()) return;
    look.handover = false;
    look.swapAt = -10.0;
    look.leaving.reset();
}

// With nothing playing: the clock while it is closed, the tabs while it is open. In between, by its height, the one
// fades into the other. All of it is cut to the island's shape.
void Renderer::DrawIdleDashboard(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now) {
    const float height = rect.bottom - rect.top;
    const bool hitsWere = std::exchange(hitsEnabled_, height > MediaLayout::kExpandedMinHeight);
    const ComPtr<ID2D1Geometry> shape = GetShapeGeometry(rect, ContentIslandRadius(height));
    ID2D1Layer* layer = shape ? AcquireLayer() : nullptr;
    if (layer) target_->PushLayer(D2D1::LayerParameters(rect, shape.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE), layer);
    else target_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    const float closed = SmoothStep01((70.0f - height) / 30.0f), open = SmoothStep01((height - 56.0f) / 64.0f);
    if (closed > 0.01f) {
        const Fade fade(*this, closed);
        idle_.Draw(state, rect, settings, now);
    }
    if (open > 0.01f) {
        const Fade fade(*this, open);
        const std::vector<Tab> tabs = TabList(settings);
        const int count = static_cast<int>(tabs.size());
        const D2D1_RECT_F card = CardRect(rect);
        const TextCache::Ahead rest({tabsAhead_});
        const PillContext context{*this, state, settings, now};
        // The player still leaves as it was when its app has closed.
        const PillContext player{*this, lastPlayer_.state, settings, now, &lastPlayer_.frame};
        tabs_.Draw(std::min(CurrentTabIndex(settings), count - 1), tabs, card, [&](Tab tab) { tab == Tab::Media ? DrawTab(tab, player, rect) : DrawTab(tab, context, card); });
        if (!tabs_.Leaving(Tab::Media)) lastPlayer_ = {};
        tabs_.DrawDots(card, count, TabStrip::HidesDots(settings), now);
    } else {
        tabs_.Reset();
    }

    if (layer) target_->PopLayer();
    else target_->PopAxisAlignedClip();
    hitsEnabled_ = hitsWere;
}
