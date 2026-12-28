// Menu window
//
// One window, big enough for every submenu, on the window thread, whose loop calls Frame. Each panel is drawn once and
// then only moved, scaled, and faded by the compositor. So are the parts of a row that can change while it is open.
class MenuWindow {
   public:
    // Where the keyboard goes: back to the island if it was in use there, to the app in front before, or nowhere, as
    // another window has it already.
    enum class Keyboard { Resume, GiveBack, Lost };

    bool Open() const { return hwnd_ && !closing_; }   // false as soon as it starts to close
    bool Here() const { return hwnd_ != nullptr; }      // until it has gone
    bool OwnsFocus(HWND window) const { return Open() && hwnd_ == window; }

    void Show(Renderer& renderer, POINT at, std::function<MenuItems()> build, std::function<void()> closed) {
        CloseNow();
        if (!Prepare(renderer, at, std::move(build), std::move(closed))) {
            CloseNow();
            if (auto done = std::exchange(closed_, {})) done();   // whoever waits for it to close needn't
            return;
        }
        // The keys and a click elsewhere go to the window in front, so the menu has to be that.
        const HWND front = AppInFront(g_hwnd);
        typing_ = IslandKeys::active;
        browsing_ = g_store.keys.browsing;
        previous_ = typing_ ? IslandKeys::previous : front;
        ShowWindow(hwnd_, SW_SHOWNA);
        SetForegroundWindow(hwnd_);
        SetFocus(hwnd_);
        if (GetForegroundWindow() != hwnd_) Wh_Log(L"Windows kept the keyboard with another window; the menu goes without");
    }

    // Everything but showing it.
    bool Prepare(Renderer& renderer, POINT at, std::function<MenuItems()> build, std::function<void()> closed) {
        const auto settings = CurrentSettings();
        HMONITOR monitor = MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(monitor, &mi);
        const float scale = GetMonitorDpiScale(monitor);
        build_ = std::move(build);
        closed_ = std::move(closed);
        ui_.dw = renderer.dwriteFactory_.Get();
        ui_.factory = renderer.d2dFactory_.Get();
        ui_.family = settings->fontFamily;
        ui_.scale = scale;
        const float edge = 6.0f * scale;
        const Box work = Box(static_cast<float>(mi.rcWork.left), static_cast<float>(mi.rcWork.top), static_cast<float>(mi.rcWork.right),
                             static_cast<float>(mi.rcWork.bottom)).Inset(edge, edge);
        menu_.Open(build_(), {static_cast<float>(at.x), static_cast<float>(at.y)}, work, scale,
                   [this](const std::wstring& s) { return IslandUI::WidthOf(ui_, s, kText, DWRITE_FONT_WEIGHT_NORMAL); });
        const Box reach = menu_.Reach().Inset(-kShadow * scale, -kShadow * scale);
        origin_ = {static_cast<LONG>(std::floor(reach.left)), static_cast<LONG>(std::floor(reach.top))};
        const int w = static_cast<int>(std::ceil(reach.right)) - origin_.x, h = static_cast<int>(std::ceil(reach.bottom)) - origin_.y;

        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = Proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kClass;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassExW(&wc);   // fails harmlessly when it is there already
        // Owned by the island's window, so it is always in front of it.
        hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kClass, L"Dynamic Islet menu", WS_POPUP,
                                origin_.x, origin_.y, w, h, g_hwnd, nullptr, wc.hInstance, nullptr);
        if (!hwnd_) return false;
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        closing_ = picked_ = false;
        buttonsDown_ = AnyButton();
        pressed_ = false;
        POINT pointer = at;
        GetCursorPos(&pointer);   // it may be elsewhere, and only counts once it moves
        lastPointer_ = {static_cast<float>(pointer.x), static_cast<float>(pointer.y)};
        if (g_store.keys.menuAt) menu_.Begin();
        surfaces_ = renderer.surfaces_;
        if (!surfaces_ || !visuals_.Attach(hwnd_)) return false;
        Sync();
        return true;
    }

    // Gives the keyboard back straight away.
    void Close(Keyboard keyboard = Keyboard::Resume) {
        if (!Open()) return;
        closing_ = true;
        goneAt_ = NowSeconds() + Menu::kLeaveTime / SpeedSet();
        for (const PanelView& view : views_) Compose::Spring(view.group, L"Scale", Sized(kGoScale), Springs::kQuick.response, 1.0f);
        if (visuals_.root) Compose::Spring(visuals_.root, L"Opacity", 0.0f, Springs::kQuick.response, 1.0f);
        if (keyboard != Keyboard::Lost && GetForegroundWindow() == hwnd_) {
            if (keyboard == Keyboard::Resume && typing_ && (browsing_ || Tools::OnToolForm())) {
                IslandKeys::Resume(previous_);
                g_store.keys.browsing = browsing_ && IslandKeys::active;
            }
            else if (previous_ && IsWindow(previous_) && previous_ != g_hwnd) SetForegroundWindow(previous_);
        }
        if (keyboard != Keyboard::Resume || (typing_ && !IslandKeys::active)) g_store.view.shortcutExpanded = false;
        if (auto closed = std::exchange(closed_, {})) closed();
    }
    // The island is being hidden, or the graphics device is gone.
    void CloseNow(Keyboard keyboard = Keyboard::Resume) {
        Close(keyboard);
        views_.clear();
        gone_.clear();
        visuals_.Detach();
        surfaces_ = nullptr;
        ui_.brush.Reset();
        ui_.brushTarget = nullptr;
        ui_.rt = nullptr;
        if (HWND window = std::exchange(hwnd_, nullptr)) DestroyWindow(window);
        build_ = {};
    }

    void Frame(double now) {
        if (!hwnd_) return;
        if (closing_) {
            if (now >= goneAt_) CloseNow();
            return;
        }
        // The menu closes when another window comes to the front. If it never was in front itself, a click elsewhere
        // has to be noticed here.
        const bool down = AnyButton();
        if (down && !buttonsDown_ && Open() && GetForegroundWindow() != hwnd_) {
            POINT p;
            GetCursorPos(&p);
            const HWND under = WindowFromPoint(p);
            if (under != hwnd_ && under != g_hwnd) Close(Keyboard::Lost);
        }
        buttonsDown_ = down;

        if (closing_) return;
        // What was picked may only show in the state a little later.
        if (picked_ && std::exchange(seenChanges_, g_changes.load(std::memory_order_acquire)) != g_changes.load(std::memory_order_acquire)) Refresh();
        menu_.Step(now);
        Sync();
        std::erase_if(gone_, [&](const Gone& old) {
            if (now < old.at) return false;
            old.from.Children().Remove(old.picture);
            return true;
        });
    }

    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<MenuWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!self || self->hwnd_ != hwnd) return DefWindowProcW(hwnd, msg, wParam, lParam);
        const D2D1_POINT_2F p = {static_cast<float>(GET_X_LPARAM(lParam) + self->origin_.x), static_cast<float>(GET_Y_LPARAM(lParam) + self->origin_.y)};
        switch (msg) {
            case WM_ACTIVATE:
                if (LOWORD(wParam) == WA_INACTIVE) self->Close(Keyboard::Lost);
                return 0;
            case WM_CLOSE:
                self->Close();
                return 0;
            case WM_SYSKEYDOWN:   // Alt, F10, Alt+F4
                self->Close();
                return 0;
            case WM_KEYDOWN:
                if (self->Open()) self->Handle(self->menu_.Key(wParam, GetKeyState(VK_SHIFT) < 0));
                return 0;
            case WM_MOUSEMOVE: {
                // Windows also sends this when a window appears under a pointer that hasn't moved.
                if (p.x == self->lastPointer_.x && p.y == self->lastPointer_.y) return 0;
                self->lastPointer_ = p;
                TRACKMOUSEEVENT leave = {sizeof(leave), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&leave);
                if (self->Open()) self->menu_.PointerMoved(p, NowSeconds());
                return 0;
            }
            case WM_MOUSELEAVE:
                if (self->Open()) self->menu_.PointerLeft();
                return 0;
            case WM_LBUTTONDOWN:
            case WM_RBUTTONDOWN:
                if (self->menu_.At(p).level < 0) self->Close();
                else self->pressed_ = true;
                return 0;
            case WM_LBUTTONUP:
            case WM_RBUTTONUP:
                if (std::exchange(self->pressed_, false) && self->Open()) self->Handle(self->menu_.Click(p));
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

   private:
    static constexpr const wchar_t* kClass = L"DynamicIslet.Menu";
    static constexpr float kText = 13.0f, kShadow = 26.0f, kRadius = 12.0f;

    static bool AnyButton() { return ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) & 0x8000) != 0; }

    void Handle(const Menu::Result& result) {
        if (result.close) return Close();
        if (!result.chosen) return;
        const std::function<void()> run = result.chosen->run;   // a copy: the item goes when the menu is built again
        if (result.chosen->stays) {
            if (run) run();
            picked_ = true;
            Refresh();
        } else {
            Close();
            if (run) run();
        }
    }

    void Refresh() {
        menu_.Refresh(build_());
        try {
            for (PanelView& view : views_) Update(view);
        } catch (const winrt::hresult_error& e) {
            Wh_Log(L"The menu can't be updated: %s (0x%08X)", e.message().c_str(), static_cast<uint32_t>(e.code()));
            Close();
        }
    }

    // A text on a row, as large as the row itself.
    struct Words {
        std::wstring text;
        Compose::SpriteVisual picture{nullptr};
    };
    struct RowView {
        Compose::ShapeVisual glow{nullptr};             // none for a rule
        bool lit = false;
        Words label, detail;                            // the label with its icon and arrow
        Compose::SpriteVisual tick{nullptr};            // only where there can be one
        bool checked = false, enabled = true;
    };
    struct PanelView {
        int id = 0;
        std::vector<int> path;
        Box box;                                        // on the island menu's window
        float dir = 1.0f;
        Compose::ContainerVisual group{nullptr};        // what moves
        std::vector<RowView> rows;
        bool leaving = false;
    };
    // A text that has given way to another, until it is out of sight.
    struct Gone {
        Compose::ContainerVisual from{nullptr};
        Compose::SpriteVisual picture{nullptr};
        double at = 0.0;
    };
    static constexpr float kInk = 0.95f, kFaint = 0.45f / kInk;   // of a row, and how much is left of it when it is disabled
    static constexpr float kComeScale = 0.94f, kGoScale = 0.98f, kSlide = 8.0f, kPressedGlow = 0.08f / 0.13f;

    // With animations off, panels only fade.
    static Compose::float3 Sized(float scale) {
        const float size = ReduceMotion() ? 1.0f : scale;
        return {size, size, 1.0f};
    }
    float Slide(const PanelView& view) const { return view.dir * Shift(kSlide * menu_.Scale()); }

    void Sync() {
        try {
            const auto& panels = menu_.Panels();
            std::erase_if(views_, [&](const PanelView& view) {
                if (std::ranges::contains(panels, view.id, &MenuPanel::id)) return false;
                visuals_.root.Children().Remove(view.group);
                return true;
            });
            int above = 0;   // the id of the panel before
            for (const MenuPanel& panel : panels) {
                auto it = std::ranges::find(views_, panel.id, &PanelView::id);
                if (it == views_.end()) {
                    views_.push_back(MakePanel(panel));
                    it = views_.end() - 1;
                    // A submenu slides out from behind the panel it belongs to.
                    const auto under = std::ranges::find(views_, above, &PanelView::id);
                    if (under != views_.end()) visuals_.root.Children().InsertBelow(it->group, under->group);
                    else visuals_.root.Children().InsertAtTop(it->group);
                    Come(*it);
                }
                PanelView& view = *it;
                if (view.leaving != panel.leaving) {
                    view.leaving = panel.leaving;
                    if (view.leaving) Go(view); else Come(view);
                }
                for (size_t i = 0; i < view.rows.size(); ++i) {
                    RowView& row = view.rows[i];
                    if (!row.glow) continue;
                    const bool lit = menu_.Lit(panel, static_cast<int>(i)), pressed = pressed_ && static_cast<int>(i) == panel.hot;
                    if (lit == row.lit && !(lit && pressed_ != wasPressed_)) continue;
                    row.lit = lit;
                    Compose::Spring(row.glow, L"Opacity", !lit ? 0.0f : pressed ? kPressedGlow : 1.0f, lit ? PointerMotion::kPressIn : Springs::kQuick.response, 1.0f);
                }
                above = view.id;
            }
            wasPressed_ = pressed_;
        } catch (const winrt::hresult_error& e) {
            Wh_Log(L"The menu can't be shown: %s (0x%08X)", e.message().c_str(), static_cast<uint32_t>(e.code()));
            Close();   // the island's own frame deals with a lost device
        }
    }

    // The menu swells a little out of where the pointer was; a submenu slides out from its row.
    void Come(const PanelView& view) {
        Compose::Spring(view.group, L"Scale", Sized(1.0f), Springs::kMenu.response, Springs::kMenu.damping);
        Compose::Spring(view.group, L"Opacity", 1.0f, Springs::kQuick.response, 1.0f);
        if (!view.path.empty()) Compose::Spring(view.group, L"Offset.X", OffsetOf(view).x, Springs::kMenu.response, Springs::kMenu.damping);
    }
    void Go(const PanelView& view) {
        Compose::Spring(view.group, L"Scale", Sized(kGoScale), Springs::kQuick.response, 1.0f);
        Compose::Spring(view.group, L"Opacity", 0.0f, Springs::kQuick.response, 1.0f);
        Compose::Spring(view.group, L"Offset.X", OffsetOf(view).x - Slide(view), Springs::kQuick.response, 1.0f);
    }
    // Whole pixels, so the text is sharp.
    float Pad() const { return std::ceil(kShadow * menu_.Scale()); }
    Compose::float3 OffsetOf(const PanelView& view) const { return {std::round(view.box.left) - Pad(), std::round(view.box.top) - Pad(), 0.0f}; }

    PanelView MakePanel(const MenuPanel& panel) {
        const float s = menu_.Scale(), pad = Pad();
        PanelView view;
        view.id = panel.id;
        view.path = panel.path;
        view.dir = panel.dir;
        view.box = panel.box.Moved(-static_cast<float>(origin_.x), -static_cast<float>(origin_.y));
        const Box here = Box{0.0f, 0.0f, std::round(panel.box.W()), std::round(panel.box.H())}.Moved(pad, pad);
        const winrt::Windows::Foundation::Size size = {here.W() + 2.0f * pad, here.H() + 2.0f * pad};

        Compose::Compositor& make = Compose::compositor;
        view.group = make.CreateContainerVisual();
        view.group.Size({size.Width, size.Height});
        const MenuItems& items = menu_.ItemsOf(panel.path);
        view.group.Children().InsertAtTop(Picture({0.0f, 0.0f, size.Width, size.Height}, [&](ID2D1DeviceContext* context, const Box&) {
            const float radius = kRadius * s;
            ComPtr<ID2D1SolidColorBrush> brush;
            context->CreateSolidColorBrush(D2D1::ColorF(0, 0.030f), &brush);
            for (int i = 12; i > 0; --i) {
                const float spread = static_cast<float>(i) * 1.8f * s;
                context->FillRoundedRectangle(D2D1::RoundedRect(here.Inset(-spread, -spread).Moved(0.0f, 4.0f * s), radius + spread, radius + spread), brush.Get());
            }
            brush->SetColor(IslandUI::Rgb(0x1C1C1E));
            context->FillRoundedRectangle(D2D1::RoundedRect(here, radius, radius), brush.Get());
            brush->SetColor(IslandUI::White(Fill::kBorder));
            context->DrawRoundedRectangle(D2D1::RoundedRect(here.Inset(0.5f, 0.5f), radius - 0.5f, radius - 0.5f), brush.Get(), 1.0f);
            for (int i = 0; i < static_cast<int>(items.size()); ++i) {
                if (items[static_cast<size_t>(i)].line) context->FillRectangle(RowIn(panel, i).Inset(Menu::kTextL * s, 0.0f).MiddleRow(std::max(1.0f, std::round(s * 0.8f))), ui_.Color(IslandUI::White(Fill::kLine)));
            }
        }));
        const auto white = make.CreateColorBrush(winrt::Windows::UI::Color{33, 255, 255, 255});
        view.rows.resize(items.size());
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const MenuItem& item = items[static_cast<size_t>(i)];
            if (item.line) continue;
            const Box row = RowIn(panel, i).Inset(Menu::kPadY * s, 0.5f * s);
            auto shape = make.CreateRoundedRectangleGeometry();
            shape.Size({row.W(), row.H()});
            shape.CornerRadius({(kRadius - Menu::kPadY) * s, (kRadius - Menu::kPadY) * s});
            auto fill = make.CreateSpriteShape(shape);
            fill.FillBrush(white);
            auto glow = make.CreateShapeVisual();
            glow.Size({row.W(), row.H()});
            glow.Offset({row.left, row.top, 0.0f});
            glow.Shapes().Append(fill);
            glow.Opacity(0.0f);
            view.group.Children().InsertAtTop(glow);
            RowView& parts = view.rows[static_cast<size_t>(i)];
            parts.glow = glow;
            const Box all = RowIn(panel, i);
            parts.label = {item.label, LabelOf(all, item, Menu::IconRoom(items) * s)};
            view.group.Children().InsertAtTop(parts.label.picture);
            parts.label.picture.Opacity(item.enabled ? 1.0f : kFaint);
            if (!item.detail.empty()) {
                parts.detail = {item.detail, DetailOf(all, item, Menu::IconRoom(items) * s)};
                view.group.Children().InsertAtTop(parts.detail.picture);
            }
            if (Menu::TickRoom(item) > 0.0f) {
                parts.tick = TickOf(all);
                view.group.Children().InsertAtTop(parts.tick);
                parts.tick.Opacity(TickInk(item));
            }
            parts.checked = item.checked, parts.enabled = item.enabled;
        }

        const Compose::float3 rest = OffsetOf(view);
        view.group.Opacity(0.0f);
        if (view.path.empty()) {
            view.group.Offset(rest);
            view.group.CenterPoint({std::clamp(menu_.OpenedAt().x - static_cast<float>(origin_.x) - rest.x, here.left, here.right),
                                    std::clamp(menu_.OpenedAt().y - static_cast<float>(origin_.y) - rest.y, here.top, here.bottom), 0.0f});
            view.group.Scale(Sized(kComeScale));
        } else {
            view.group.Offset({rest.x - Slide(view), rest.y, 0.0f});
            view.group.CenterPoint({view.dir > 0.0f ? here.left : here.right, here.top + (Menu::kPadY + Menu::kRowH * 0.5f) * s, 0.0f});
            view.group.Scale(Sized(kComeScale));
        }
        return view;
    }
    Box RowIn(const MenuPanel& panel, int row) const { return menu_.RowBox(panel, row).Moved(Pad() - panel.box.left, Pad() - panel.box.top); }

    // After a pick: a tick and a disabled row fade, and a text rolls to the next.
    void Update(PanelView& view) {
        const auto panel = std::ranges::find(menu_.Panels(), view.id, &MenuPanel::id);
        if (panel == menu_.Panels().end()) return;
        const MenuItems& items = menu_.ItemsOf(view.path);
        const float iconRoom = Menu::IconRoom(items) * menu_.Scale();
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const MenuItem& item = items[static_cast<size_t>(i)];
            RowView& row = view.rows[static_cast<size_t>(i)];
            if (item.line) continue;
            const Box box = RowIn(*panel, i);
            const float ink = item.enabled ? 1.0f : kFaint;
            if (row.label.text != item.label) Roll(view, row.label, item.label, LabelOf(box, item, iconRoom), box, ink);
            else if (row.enabled != item.enabled) Compose::Spring(row.label.picture, L"Opacity", ink, Springs::kChange.response, 1.0f);
            if (row.detail.text != item.detail) Roll(view, row.detail, item.detail, item.detail.empty() ? nullptr : DetailOf(box, item, iconRoom), box, 1.0f);
            if (row.tick && (row.checked != item.checked || row.enabled != item.enabled)) Compose::Spring(row.tick, L"Opacity", TickInk(item), Springs::kQuick.response, 1.0f);
            row.checked = item.checked, row.enabled = item.enabled;
        }
    }
    static float TickInk(const MenuItem& item) { return !item.checked ? 0.0f : item.enabled ? 1.0f : kFaint; }
    // As TextTurn does it. `picture`: none if there is nothing to say any more.
    void Roll(const PanelView& view, Words& words, const std::wstring& text, Compose::SpriteVisual picture, const Box& row, float ink) {
        const float y = std::floor(row.top), reach = Shift(std::min(0.5f * kText, TextTurn::kMost) * menu_.Scale());
        const auto glide = [](const Compose::SpriteVisual& what, float to) { Compose::Spring(what, L"Offset.Y", to, Springs::kSlide.response, Springs::kSlide.damping); };
        if (words.picture) {
            Compose::Fade(words.picture, 0.0f, Fades::kOut, SpeedSet());
            glide(words.picture, y + reach);
            gone_.push_back({view.group, words.picture, NowSeconds() + TextTurn::kSec / SpeedSet()});
        }
        words = {text, picture};
        if (!picture) return;
        view.group.Children().InsertAtTop(picture);
        picture.Opacity(0.0f);
        Compose::Fade(picture, ink, Fades::kFollow, SpeedSet());
        const Compose::float3 rest = picture.Offset();
        picture.Offset({rest.x, y + reach, 0.0f});
        glide(picture, y);
    }

    // Draws into a picture of its own, in place of `where` on the panel. `draw(context, box)`: where that is in the picture.
    template <class F>
    Compose::SpriteVisual Picture(const Box& where, F&& draw) {
        const D2D1_POINT_2F at = {std::floor(where.left), std::floor(where.top)};
        const winrt::Windows::Foundation::Size size = {std::ceil(where.right) - at.x, std::ceil(where.bottom) - at.y};
        const auto surface = surfaces_.CreateDrawingSurface(size, winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
                                                            winrt::Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
        Compose::Paint(surface, [&](ID2D1DeviceContext* context) {
            ui_.brush.Reset();   // it belongs to the last surface
            ui_.brushTarget = nullptr;
            ui_.rt = context;
            context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            draw(context, where.Moved(-at.x, -at.y));
            ui_.rt = nullptr;
        });
        auto visual = Compose::compositor.CreateSpriteVisual();
        visual.Size({size.Width, size.Height});
        visual.Offset({at.x, at.y, 0.0f});
        visual.Brush(Compose::BrushOf(surface));
        return visual;
    }

    // Where the texts of a row go: between its icon, and its tick and arrow.
    Box WordsIn(const Box& row, const MenuItem& item, float iconRoom) const {
        const float s = menu_.Scale();
        return {row.left + Menu::kTextL * s + iconRoom, row.top, row.right - (Menu::kTextR + Menu::TickRoom(item) + (item.sub.empty() ? 0.0f : Menu::kChevronW)) * s, row.bottom};
    }
    Compose::SpriteVisual LabelOf(const Box& where, const MenuItem& item, float iconRoom) {
        return Picture(where, [&](ID2D1DeviceContext* context, const Box& row) {
            const float s = menu_.Scale();
            const Box words = WordsIn(row, item, iconRoom);
            if (item.icon.path) DrawIcon(context, item.icon, {words.left - iconRoom + Menu::kIconSize * 0.5f * s, words.Center().y + Menu::kIconDrop * s}, Menu::kIconSize * s, kInk);
            if (!item.sub.empty()) {
                const D2D1_POINT_2F c = {row.right - (Menu::kTextR + 4.0f) * s, row.Center().y};
                Stroke(context, {{c.x - 1.6f * s, c.y - 4.2f * s}, {c.x + 2.6f * s, c.y}, {c.x - 1.6f * s, c.y + 4.2f * s}}, 1.6f * s, 0.55f);
            }
            IslandUI::Text(ui_, item.label, kText, DWRITE_FONT_WEIGHT_NORMAL, words, IslandUI::White(kInk));
        });
    }
    // A long one, like a device's name, fades before it reaches the label.
    Compose::SpriteVisual DetailOf(const Box& where, const MenuItem& item, float iconRoom) {
        return Picture(where, [&](ID2D1DeviceContext*, const Box& row) {
            const Box words = WordsIn(row, item, iconRoom);
            const float room = words.W() - Menu::kDetailGap * menu_.Scale() - IslandUI::WidthOf(ui_, item.label, kText, DWRITE_FONT_WEIGHT_NORMAL);
            const float w = std::max(0.0f, std::min(IslandUI::WidthOf(ui_, item.detail, kText, DWRITE_FONT_WEIGHT_NORMAL), room));
            IslandUI::Text(ui_, item.detail, kText, DWRITE_FONT_WEIGHT_NORMAL, words.Right(std::ceil(w) + 1.0f), SystemColor::kSecondaryLabel, DWRITE_TEXT_ALIGNMENT_TRAILING);
        });
    }
    Compose::SpriteVisual TickOf(const Box& where) {
        return Picture(where, [&](ID2D1DeviceContext* context, const Box& row) {
            const float s = menu_.Scale();
            const D2D1_POINT_2F c = {row.right - (Menu::kTextR + 6.0f) * s, row.Center().y};
            Stroke(context, {{c.x - 5.0f * s, c.y + 0.3f * s}, {c.x - 1.6f * s, c.y + 3.7f * s}, {c.x + 5.0f * s, c.y - 4.0f * s}}, 1.7f * s, kInk);
        });
    }
    void DrawIcon(ID2D1DeviceContext* context, const MenuIcon& icon, D2D1_POINT_2F c, float size, float alpha) {
        const SvgPath path = ParseSvgPath(icon.path);
        const bool grid = icon.across == 0.0f;
        const auto shape = grid ? BuildSvg(ui_.factory, path.cmds, 12.0f, -12.0f, 1.0f, 0.0f)
                                : BuildSvg(ui_.factory, path.cmds, path.cx, path.cy, size / icon.across, 0.0f);
        if (!shape) return;
        const Transformed placed(context, grid ? Glyphs::OnGrid(icon.path, c, size) : D2D1::Matrix3x2F::Translation(c.x, c.y));
        context->FillGeometry(shape.Get(), ui_.Color(IslandUI::White(alpha)));
    }
    void Stroke(ID2D1DeviceContext* context, std::initializer_list<D2D1_POINT_2F> points, float width, float alpha) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(ui_.factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
        sink->BeginFigure(*points.begin(), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(points.begin() + 1, static_cast<UINT32>(points.size() - 1));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (SUCCEEDED(sink->Close())) context->DrawGeometry(path.Get(), ui_.Color(IslandUI::White(alpha)), width, ui_.Round());
    }

   public:
    Menu menu_;
    std::vector<PanelView> views_;
    std::vector<Gone> gone_;

   private:
    std::function<MenuItems()> build_;
    std::function<void()> closed_;
    HWND hwnd_ = nullptr;
    HWND previous_ = nullptr;      // where the keyboard was
    bool typing_ = false;          // it was with one of the island's forms
    bool browsing_ = false;        // ... or its buttons
    POINT origin_ = {};            // on the screen
    D2D1_POINT_2F lastPointer_ = {-1e6f, -1e6f};
    bool closing_ = false, pressed_ = false, wasPressed_ = false, buttonsDown_ = false;
    double goneAt_ = 0.0;          // closing: when it is out of sight
    IslandUI::Ui ui_;
    Compose::Window visuals_;
    Compose::CompositionGraphicsDevice surfaces_{nullptr};
    bool picked_ = false;          // something that leaves the menu open
    uint64_t seenChanges_ = 0;     // of g_changes
};
// Window thread only.
MenuWindow g_menu;
Renderer* g_menuRenderer = nullptr;   // the current one; the window thread keeps this up to date

void OpenMenu(POINT at, std::function<MenuItems()> build, std::function<void()> closed) {
    if (g_menuRenderer) g_menu.Show(*g_menuRenderer, at, std::move(build), std::move(closed));
    else if (closed) closed();
}
