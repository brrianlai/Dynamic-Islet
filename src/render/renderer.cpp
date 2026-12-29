// Sets a frame up, places the pills, and shows it. What is on them is in island_pill.cpp and music_island.cpp.
class Renderer : public RenderCore {
   public:
    Clock::CalendarView calendar_{*this};
    Weather::View weather_{*this};
    Clock::View clock_{*this};
    Media::View media_{*this};
    Alerts::View alerts_{*this};
    Alerts::BatteryView batteryAlert_{*this};
    Devices::View toggles_{*this};
    System::View system_{*this};
    Tools::View tools_{*this};
    IdleStrip idle_{*this, weather_};
    TabStrip tabs_{*this};
    struct { AppState state; PlayerFrame frame; } lastPlayer_;   // as the open player was drawn last
    bool NeedsRebuild() const { return recreateTarget_; }
    ~Renderer() { if (target_) target_->SetTarget(nullptr); }   // so that nothing draws on what goes next

    bool Initialize(HWND hwnd) {
        hwnd_ = hwnd;

        HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                       __uuidof(ID2D1Factory1),
                                       reinterpret_cast<void**>(d2dFactory_.GetAddressOf()));
        if (FAILED(hr)) {
            return false;
        }

        hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                 reinterpret_cast<IUnknown**>(dwriteFactory_.GetAddressOf()));
        if (FAILED(hr)) {
            return false;
        }

        if (!CreateGpuDevice()) {
            return false;
        }

        const auto settings = CurrentSettings();
        EnsureTextFormats(*settings);

        return true;
    }

    // With no player, the last song stays as it was while it leaves.
    void NoteSong(const Media::State& media, double now) {
        if (!media.available) {
            if (playerGoneAt_ < 0.0) playerGoneAt_ = now;
            return;
        }
        if (playerGoneAt_ >= 0.0 && now - playerGoneAt_ > 1.0) {
            titles_.songSwap_ = {};
            cover_.covers_.Clear();
        }
        playerGoneAt_ = -1.0;
        titles_.UpdateSongSwap(media, now);
    }
    double playerGoneAt_ = -1.0;

    // One frame. False if it couldn't be shown.
    bool Render(const AppState& state, const Settings& settings, const Activity& primary, const std::optional<Activity>& secondary,
                float sideOut, float mainWidth, float height, bool hover, bool pinned, double now) {
        EnsureTextFormats(settings);
        NoteSong(*state.media, now);   // every frame, so a change is timed when it happens
        islandHiding_ = primary.width < 1.0f && primary.height < 1.0f;   // for a full-screen or hidden app

        const Placed at = Place(settings, primary, secondary, sideOut, mainWidth, height);
        const bool full = NeedsAll(at, primary, secondary, now);
        if ((at.resized || !backBuffer_) && !EnsureSwapChain(at.stage.width, at.stage.height)) return false;

        BeginPicture(at, now);
        media_.StepClock(settings);
        cover_.StepAccent(state);
        StepBorder(settings);
        // Each pill lifts on its own, under the pointer.
        const float lifted = settings.expandOnHover ? 1.025f : 1.0f;
        const float mainScale = hoverSpring_.To(pinned || (hover && !besidePointed_) ? lifted : 1.0f, Springs::kLift, 0.0005f);
        const float sideScale = sideSpring_.To(hover && besidePointed_ ? lifted : 1.0f, Springs::kLift, 0.0005f);
        DrawPills(state, settings, primary, secondary, at, mainScale, sideScale, now);
        return EndPicture() && Present(at, full, now);
    }

    std::array<Animated, 5> light_;   // the keyboard light, in client px: left, top, right, bottom, and its corners
    Animated lightShown_;
    Page lightPage_;          // the page that it is on, as it was in the last frame that had it
    Spot lightSpot_;          // the button that it is on, or was last on,
    D2D1_RECT_F lightButton_{};   // where that was in the last frame that drew it,
    float lightAlpha_ = 1.0f;     // and how much there was to see of it
    float lightOut_ = 0.0f;   // how much larger than at rest it is, in content px
    float tabsAhead_ = 0.0f;   // how far down the tabs still have to go, in client px
    float drop_ = 0.0f;   // how far down it is pushed when something arrives (IslandSprings)
    SidePill livePill_;       // also while it is hidden (IslandSprings)
    bool besidePointed_ = false;   // the pointer is on the small pill, not the main one

   private:
    // In the window's px.
    struct Placed {
        StageLayout stage;
        float left = 0.0f, top = 0.0f, mainWidth = 0.0f, width = 0.0f, height = 0.0f;   // width: with the small one beside it
        float gap = 0.0f, sideOut = 0.0f;
        float restTop = 0.0f;   // of the main pill, once it has settled
        std::optional<PairLayout> pair;
        RECT bounds{};
        bool resized = false, moved = false;   // the window
    };
    Placed Place(const Settings& settings, const Activity& primary, const std::optional<Activity>& secondary, float sideOut, float mainWidth, float height) const {
        // A pill can never be bigger than the stage it lives in.
        const float scale = DrawnScale(settings), most = scaling_ ? scaling_->most : scale, stageWidth = kStageContentWidth * most;
        Placed at;
        at.mainWidth = std::clamp(mainWidth, 0.0f, stageWidth);
        at.height = std::min(height, kStageContentHeight * most);
        at.gap = kPairGap * scale;
        at.sideOut = sideOut;
        at.width = secondary ? std::min(stageWidth, PairWidth(at.mainWidth, secondary->width, sideOut, at.gap)) : at.mainWidth;
        at.stage = ComputeStageLayout(settings, at.width, at.height, most);
        at.left = at.stage.pillLeft;
        at.top = at.stage.pillTop + drop_;
        at.restTop = ComputeStageLayout(settings, at.width, primary.height, most).pillTop;
        if (secondary) {
            const float rest = secondary->Rest().height, centered = ProviderFor(secondary->kind).place == Place::Beside ? livePill_.centered : 1.0f;
            at.pair = LayOutPair(at.left, at.top, at.mainWidth, at.height, secondary->width, rest, sideOut, at.gap, centered,
                                 AtBottom(settings.position), kMaxRadius * scale, secondary->height - rest);
        }
        // With its shadow and a little slack.
        const float bottom = at.top + std::max(at.height, secondary ? secondary->height : 0.0f);
        at.bounds = {std::max(0, static_cast<int>(std::floor(at.left - kRenderPadX - 4.0f))), std::max(0, static_cast<int>(std::floor(at.top - kRenderPadY - 12.0f))),
                     std::min(at.stage.width, static_cast<int>(std::ceil(at.left + at.width + kRenderPadX + 4.0f))),
                     std::min(at.stage.height, static_cast<int>(std::ceil(bottom + kRenderPadY + 12.0f)))};
        at.resized = at.stage.width != bitmapWidth_ || at.stage.height != bitmapHeight_;
        at.moved = at.stage.origin.x != lastOrigin_.x || at.stage.origin.y != lastOrigin_.y;
        return at;
    }

    // Whether Windows is told that all of the window is new, or only where the pills are and were. All of it when the
    // window or the pills changed, and once a second to be safe (sleep, another screen).
    bool NeedsAll(const Placed& at, const Activity& primary, const std::optional<Activity>& secondary, double now) {
        const std::pair kinds{static_cast<int>(primary.kind), secondary ? static_cast<int>(secondary->kind) : -1};
        const bool changed = std::exchange(lastKinds_, kinds) != kinds;
        const float wider = at.width - std::exchange(lastDrawW_, at.width), taller = at.height - std::exchange(lastDrawH_, at.height);
        const bool moving = std::fabs(wider) > 0.01f || std::fabs(taller) > 0.01f;
        const bool settled = std::exchange(sizeWasMoving_, moving) && !moving;
        const bool forced = g_repaintAll.exchange(false);
        islandResizing_ = moving || hoverSpring_.velocity != 0.0f || sideSpring_.velocity != 0.0f;
        // Over a full-screen app, Windows takes the picture another way. It resizes only for a moment.
        const bool overFullScreen = moving && g_store.view.isFullscreen.load(std::memory_order_relaxed);
        return !stageValid_ || at.resized || at.moved || now - lastFullPaint_ > 1.0 || forced || changed || settled || overFullScreen;
    }

    void BeginPicture(const Placed& at, double now) {
        target_->BeginDraw();
        target_->SetTransform(D2D1::Matrix3x2F::Identity());
        target_->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, static_cast<float>(at.stage.width), static_cast<float>(at.stage.height)), D2D1_ANTIALIAS_MODE_ALIASED);
        target_->Clear(D2D1::ColorF(0, 0.0f));
        BeginFrame(now);
        resting_.BeginFrame(g_frame.real);
        TextCache::g_resting = &resting_;
        BeginFrameResources();
        BeginHits();
    }
    bool EndPicture() {
        target_->PopAxisAlignedClip();
        const HRESULT drawn = target_->EndDraw();
        TextCache::EndFrame();
        TextCache::g_resting = nullptr;
        if (resting_.Settling()) KeepAnimating();
        if (SUCCEEDED(drawn)) {
            PublishHits();
            return true;
        }
        if (drawn == D2DERR_RECREATE_TARGET) {
            recreateTarget_ = true;
            RequestFrame();
        }
        stageValid_ = false;
        return false;
    }

    void DrawPills(const AppState& state, const Settings& settings, const Activity& primary, const std::optional<Activity>& secondary,
                   const Placed& at, float scale, float sideScale, double now) {
        const bool toolBeside = secondary && secondary->kind == IslandKind::ToolLive;
        const bool travels = StepTimeTrip(state, settings, primary, secondary, at);
        if (at.width < 2.0f || at.height < 2.0f) {
            mainLook_.wasVisible = false;
            return;
        }

        if (at.pair) {
            // The small one first, so it is behind the main pill. It fades as it slides in, before the main pill's
            // corner opens up in front of it.
            if (const Box side(at.pair->side); side.W() > 2.0f && side.H() > 2.0f) {
                sidePresent_ = at.sideOut;
                const float alpha = SmoothStep01((at.sideOut - 0.12f) / 0.45f);
                const Fade fade(*this, alpha);
                const float middle = at.restTop + 0.5f * primary.height;   // of both, or the small one is level with its end
                const TextCache::Ahead rest(primary.height < IslandSprings::kClosedMost * SizeScale(settings) || (at.pair->main.top + at.pair->main.bottom) * 0.5f == side.Center().y ? TextCache::Resting::Way{middle - side.Center().y} : TextCache::Resting::Way{at.restTop - at.top});
                if (alpha > 0.004f) DrawPill(state, settings, *secondary, side, sideScale, now, false);
            }
            DrawMain(state, settings, primary, at, at.pair->main, scale, now);
        } else {
            sideLook_ = {};
            DrawMain(state, settings, primary, at, D2D1::RectF(at.left, at.top, at.left + at.width, at.top + at.height), scale, now);
        }
        if (travels) DrawTravelingTime(state, settings, at, toolBeside ? at.sideOut : 0.0f, scale);
        DrawKeyLight(settings, at.pair ? Box(at.pair->main) : Box{at.left, at.top, at.left + at.width, at.top + at.height}, scale);
    }
    // The closed pill's content is laid out about its middle and the tabs hang from its top, so each has its own way to go.
    void DrawMain(const AppState& state, const Settings& settings, const Activity& primary, const Placed& at, const Box& pill, float scale, double now) {
        const float grown = 0.5f * (scale * pill.H() - hoverSpring_.goal * primary.height);   // half of what it is taller than it will be, under the pointer
        const float middle = at.restTop + 0.5f * primary.height - pill.Center().y;
        tabsAhead_ = middle + grown;
        const TextCache::Ahead rest({middle});
        DrawPill(state, settings, primary, pill, scale, now);
    }
    // The light on the button that Tab has reached. It glides from one to the next, and moves and fades with its page.
    // While the key is held, it jumps. `resting`, `scale`: the pill, as DrawPill gets them.
    void DrawKeyLight(const Settings& settings, const Box& resting, float scale) {
        std::optional<Outline> at = frameKeys_;
        const bool form = IslandKeys::active && Tools::FormInSight(settings);   // a form sets it itself
        if (!form) {
            const HitRegion* region = RegionOf(frameHits_, g_store.keys.browsing ? g_store.keys.on.Value() : Spot{});
            at = region ? std::optional(Outline{region->outline, region->radius, region->page}) : std::nullopt;
        }
        if (at) lightSpot_ = form ? Spot{HitKind::Tool, Tools::g_form.KeysOn()} : g_store.keys.on.Value();
        const HitRegion* button = RegionOf(frameHits_, lightSpot_);
        if (!button) button = RegionOf(fadingHits_, lightSpot_);
        // Without a button to go to, it stays on its own for as long as that is drawn, and with its page after that.
        // (Another page can have a button by the same name.)
        if (!at && button && button->page == lightPage_.id) Follow(*button);
        else RideWithPage(at);
        if (button && button->page == lightPage_.id) lightButton_ = button->outline, lightAlpha_ = button->alpha;
        else lightSpot_ = Spot{};
        const float before = std::clamp<float>(lightShown_, 0.0f, 1.0f);
        const float shown = std::clamp(lightShown_.To(at ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        if (at) {
            const float to[] = {at->box.left, at->box.top, at->box.right, at->box.bottom, at->radius};
            for (size_t i = 0; i < light_.size(); ++i) {
                if (shown < 0.15f || g_store.keys.held) light_[i] = to[i];
                else light_[i].Travel(to[i], Springs::kFocus, 0.05f);
            }
        }
        // It shrinks onto its button as it comes, and shrinks as it goes. In step with the fade, so it can turn round
        // halfway.
        if (before <= 0.01f) lightOut_ = Shift(3.0f);
        if (at) lightOut_ *= before < 1.0f ? std::clamp((1.0f - shown) / (1.0f - before), 0.0f, 1.0f) : 0.0f;
        else lightOut_ -= Shift(3.0f) * std::max(0.0f, before - shown);
        if (shown <= 0.01f) return;
        const float out = (KeyLight::kReach + lightOut_) * DrawnScale(settings);
        const Box box = Box{light_[0], light_[1], light_[2], light_[3]}.Inset(-out, -out);
        // A page or an island on its way out can take it past the island's edge, and so can one that closes over it.
        const Box pill = Around(resting.Center(), resting.W() * scale * 0.5f, resting.H() * scale * 0.5f);
        const bool past = !at || at->box.bottom > pill.bottom || lightPage_.alpha < 0.999f || !mainLook_.vanish.Whole();
        ID2D1Layer* layer = past ? AcquireLayer() : nullptr;
        if (layer) {
            const ComPtr<ID2D1Geometry> shape = GetShapeGeometry(pill, PillRadius(pill, DrawnScale(settings)));
            target_->PushLayer(D2D1::LayerParameters(pill, shape.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE), layer);
        }
        FillRound(box, std::clamp(light_[4] + out, 0.0f, 0.5f * std::max(0.0f, std::min(box.W(), box.H()))), IslandUI::White(KeyLight::kStrength * shown * lightAlpha_ * lightPage_.alpha * mainLook_.vanish.Alpha()));
        if (layer) target_->PopLayer();
    }
    // Moves the light as its button has moved and changed size since the last frame.
    void Follow(const HitRegion& button) {
        const float by[] = {button.outline.left - lightButton_.left, button.outline.top - lightButton_.top,
                            button.outline.right - lightButton_.right, button.outline.bottom - lightButton_.bottom};
        for (size_t i = 0; i < std::size(by); ++i) {
            light_[i].value += by[i];
            light_[i].goal += by[i];
        }
        if (const Page* page = PageOf(button.page)) lightPage_ = *page;
    }
    // Moves the light along with its page. `to`: the button it goes to, if any. When the page has gone, what is left of
    // the light fades where it was.
    void RideWithPage(const std::optional<Outline>& to) {
        if (const Page* page = PageOf(lightPage_.id)) {
            D2D1::Matrix3x2F by = lightPage_.place;
            if (by.Invert()) {
                by = by * page->place;
                const auto ride = [&](Animated& edge, float scale, float shift) {
                    edge.value = edge.value * scale + shift;
                    edge.goal = edge.goal * scale + shift;
                };
                for (const size_t i : {0, 2}) ride(light_[i], by._11, by._31);
                for (const size_t i : {1, 3}) ride(light_[i], by._22, by._32);
                ride(light_[4], by._11, 0.0f);
            }
            lightPage_ = *page;
        }
        if (to && to->page != lightPage_.id) lightPage_ = *PageOf(to->page);
    }
    // A timer's or stopwatch's time goes from its small pill to its page, and back.
    bool StepTimeTrip(const AppState& state, const Settings& settings, const Activity& primary, const std::optional<Activity>& secondary, const Placed& at) {
        const Tools::LiveTool tool = Tools::LiveToolNow(*state.tools);
        const bool toolBeside = secondary && secondary->kind == IslandKind::ToolLive;
        const bool onItsPage = tool != Tools::LiveTool::None && CurrentTab(settings) == Tab::Control &&
                               Tools::g_ui.page == (tool == Tools::LiveTool::Timer ? Tools::ToolPage::kTimer : Tools::ToolPage::kStopwatch) &&
                               ProviderFor(primary.kind).HasTabs() && (!secondary || toolBeside);
        const float way = tools_.kit_.timeWay_ = timeTrip_.To(at.height / DrawnScale(settings), onItsPage);
        bool& travels = tools_.kit_.timeTravels_;
        if (islandHiding_ || (way <= 0.001f && (!secondary || at.sideOut >= 0.999f)) || (timeTrip_.grown && way == 1.0f)) travels = false;
        else if (onItsPage) travels = true;
        else if (way > 0.1f || !toolBeside) travels = false;
        return travels;
    }
    void DrawTravelingTime(const AppState& state, const Settings& settings, const Placed& at, float out, float scale) {
        const float size = DrawnScale(settings);
        const PairLayout pair = LayOutPair(at.left, at.top, at.mainWidth, at.height, livePill_.width, livePill_.rest, out, at.gap, livePill_.centered,
                                           AtBottom(settings.position), kMaxRadius * size, livePill_.height - livePill_.rest);
        // As DrawPill does: at its own size, about the middle of the pill.
        const auto content = [&](D2D1_RECT_F pill) {
            const Box b(pill);
            return Box(Around(b.Center(), b.W() * 0.5f * scale / size, b.H() * 0.5f * scale / size));
        };
        const Box small = content(pair.side), main = content(pair.main);
        // Closing, the pill gets narrower than the page. The time stays inside it.
        Box card = CardRect(main);
        card.left = std::max(card.left, main.left);
        tools_.live_.DrawTimeOnItsWay(*state.tools, settings, tools_.kit_.timeWay_, size, small, small.Center(), card, main.Center(), pair.main.bottom);
    }

    // At the screen's next refresh. Waiting for that paces the whole loop.
    bool Present(const Placed& at, bool full, double now) {
        // The window only moves right before the picture that goes with it.
        if (!stageValid_ || at.moved || at.resized) {
            SetWindowPos(hwnd_, nullptr, at.stage.origin.x, at.stage.origin.y, at.stage.width, at.stage.height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        }
        if (!stageValid_) SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);

        RECT dirty{};
        UnionRect(&dirty, &lastBounds_, &at.bounds);   // where it was, to be cleared, and where it is
        DXGI_PRESENT_PARAMETERS part = {};
        if (!full && !IsRectEmpty(&dirty)) part.DirtyRectsCount = 1, part.pDirtyRects = &dirty;
        UINT refreshes = 1;
        // @testing
        refreshes = GpuSurface::refreshes;
        // @end testing
        const HRESULT shown = swapChain_->Present1(refreshes, 0, &part);
        if (shown == DXGI_ERROR_DEVICE_REMOVED || shown == DXGI_ERROR_DEVICE_RESET) {
            recreateTarget_ = true;
            RequestFrame();
        }
        stageValid_ = SUCCEEDED(shown);
        if (!stageValid_) return false;
        lastOrigin_ = at.stage.origin;
        lastBounds_ = at.bounds;
        if (full) lastFullPaint_ = now;
        g_onIsland.split = at.pair && at.sideOut > 0.5f ? at.left + at.mainWidth + at.gap * 0.5f : 0.0f;
        g_pillClientRect = PillClientRect{at.left, at.top, at.left + at.width, at.top + at.height, true};
        return true;
    }

   public:
    // The tabs are always laid out at the open island's size, centered on it and hung from its top. The growing pill
    // only uncovers them.
    static D2D1_RECT_F CardRect(D2D1_RECT_F pill) {
        const float left = (pill.left + pill.right - MediaLayout::kExpandedWidth) * 0.5f;
        return D2D1::RectF(left, pill.top, left + MediaLayout::kExpandedWidth, pill.top + MediaLayout::kExpandedHeight);
    }
    static float PillRadius(const Box& pill, float size) { return std::min({pill.H() * 0.5f, pill.W() * 0.5f, kMaxRadius * size}); }
    static void DrawTab(Tab tab, const PillContext& c, D2D1_RECT_F rect) {
        if (const TabProvider* provider = ProviderFor(tab)) provider->Draw(c, rect);
    }

    void DrawPill(const AppState& state, const Settings& settings, const Activity& activity, D2D1_RECT_F rect, float scale, double now,
                  bool primaryPill = true);
    void DrawIdleDashboard(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now);
    void DrawMusicIsland(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now, bool beside);
    struct MusicFrame;
    void PlaceCover(MusicFrame& m, const Settings& settings);
    void PlaceTitle(MusicFrame& m, const AppState& state, const Settings& settings, double now);
    void DrawOpenMusic(const MusicFrame& m, const AppState& state, const Settings& settings, double now);
    void DrawClosedMusic(const MusicFrame& m, const AppState& state, const Settings& settings, double now);
    void DrawMusicPill(const MusicFrame& m, const AppState& state, const Settings& settings, double now);
    void DrawTravelingCover(const MusicFrame& m, const AppState& state, double now);

    TextCache::Resting resting_;

    // See Render
    POINT lastOrigin_ = {0, 0};
    RECT lastBounds_ = {0, 0, 0, 0};
    double lastFullPaint_ = -1e9;
    std::pair<int, int> lastKinds_{-1, -1};   // what the pills showed
    float lastDrawW_ = -1.0f;
    float lastDrawH_ = -1.0f;
    bool sizeWasMoving_ = false;
    // What a pill showed last frame, and what it is fading out from.
    struct PillLook {
        unsigned textSlot = 0;
        IslandKind kind = IslandKind::Idle, prevKind = IslandKind::Idle;
        double item = 0.0;                 // which of its alerts (ActivityProvider::Item)
        bool valid = false, wasVisible = false;
        double swapAt = -10.0;
        float prevAlpha = 1.0f, prevZoom = 1.0f;   // how far that one had come up itself
        bool prevHeld = false;             // it was leaving with the island (Vanish)
        bool swapHidden = false;           // the island was going away by then, so the new one doesn't come up
        D2D1_SIZE_F size{}, prevSize{};    // at rest; of one that was still open, as large as it was
        float height = 0.0f, zoom = 1.0f;  // as drawn, and how much larger while the pointer is on it
        float width = 0.0f;                // that it was laid out for, without the zoom
        Part<Alerts::State> alerts;        // as of the last frame that showed one
        Part<Tools::State> tools;
        bool handover = false;             // a battery alert comes or goes, and the battery stays
        Animated arrived;
        std::optional<Alerts::ClosedBattery> battery;   // what it carries on from
        std::optional<AppState> leaving;   // what the alert that is fading out is drawn from
        Vanish vanish;                     // the main pill's
    };
    PillLook mainLook_, sideLook_;
    static bool Late(const PillLook& look, IslandKind kind, const Box& content);
    void StepLook(PillLook& look, const AppState& state, const Activity& activity, bool primaryPill, float size, double now);
    void DrawFading(const PillContext& context, const AppState& from, IslandKind kind, const Box& content, ID2D1Geometry* shape, D2D1_SIZE_F size, float alpha,
                    float zoom, bool held = false);
    void DrawContent(PillLook& look, const PillContext& context, IslandKind kind, const Box& content, float radius);
    void DrawVanishing(PillLook& look, const PillContext& context, IslandKind kind, const Box& content, float radius);
    void DrawSwap(const PillLook& look, const PillContext& context, IslandKind kind, const Box& content, float radius, float since);
    void DrawBatteryHandover(PillLook& look, const PillContext& context, IslandKind kind, const Box& content, float radius);
    Animated idleMix_{0.0f, kForever};           // 1 = the clock strip (music idle)
    Animated hoverSpring_{1.0f, kForever};  // as drawn
    Animated sideSpring_{1.0f, kForever};   // the same for the small pill
    Animated     artOuterAlpha_ = 1.0f; // eased opacity
    float        sidePresent_ = 1.0f;   // how far the small pill has come out
    bool         islandHiding_ = false; // target size is 0: hidden, or on its way to another place
    Journey      artTrip_;              // from the small pill to the player
    Animated     titleTrips_;           // 1 = the title comes along with it
    Journey      timeTrip_;             // from the timer's or stopwatch's small pill to its page
};
