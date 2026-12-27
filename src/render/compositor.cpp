// Compositor
//
// Windows.UI.Composition: visuals that Windows itself (DWM) moves, scales, and fades, at the screen's own rate. For
// whatever moves without its content changing. Window thread only.
namespace Compose {
using namespace winrt::Windows::UI::Composition;
using winrt::Windows::Foundation::Numerics::float3;

winrt::Windows::System::DispatcherQueueController queue{nullptr};   // carries changes to DWM, through the thread's message loop
Compositor compositor{nullptr};

template <class T>
ComPtr<T> Interop(const winrt::Windows::Foundation::IUnknown& object, const GUID& iid) {
    ComPtr<T> out;
    if (object) winrt::get_unknown(object)->QueryInterface(iid, reinterpret_cast<void**>(out.GetAddressOf()));
    return out;
}

bool Start() {
    if (compositor) return true;
    try {
        if (!winrt::Windows::System::DispatcherQueue::GetForCurrentThread()) {
            const DispatcherQueueOptions options = {sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE};
            winrt::check_hresult(CreateDispatcherQueueController(options, reinterpret_cast<PDISPATCHERQUEUECONTROLLER*>(winrt::put_abi(queue))));
        }
        compositor = Compositor();
        return true;
    } catch (const winrt::hresult_error& e) {
        Wh_Log(L"No compositor: %s (0x%08X)", e.message().c_str(), static_cast<uint32_t>(e.code()));
        return false;
    }
}
void Stop() {
    if (auto c = std::exchange(compositor, nullptr)) c.Close();
    if (auto q = std::exchange(queue, nullptr)) q.ShutdownQueueAsync();
}

// Measured: the compositor's period is one radian of the swing, where `response` is the whole of it.
winrt::Windows::Foundation::TimeSpan PeriodOf(float response) {
    return std::chrono::duration_cast<winrt::Windows::Foundation::TimeSpan>(std::chrono::duration<float>(response / (kTau * SpeedSet())));
}
// The springs of motion.cpp, run by DWM, for the menu. One that is already moving carries on from where it is, at its
// speed. The test menu's speed doesn't count here.
void Spring(const CompositionObject& object, const wchar_t* property, float to, float response, float damping) {
    auto spring = compositor.CreateSpringScalarAnimation();
    spring.Period(PeriodOf(response));
    spring.DampingRatio(damping);
    spring.FinalValue(to);
    object.StartAnimation(property, spring);
}
void Spring(const CompositionObject& object, const wchar_t* property, float3 to, float response, float damping) {
    auto spring = compositor.CreateSpringVector3Animation();
    spring.Period(PeriodOf(response));
    spring.DampingRatio(damping);
    spring.FinalValue(to);
    object.StartAnimation(property, spring);
}

// From its current opacity, along the same curves as FadeIn and FadeOut.
void Fade(const Visual& visual, float to, FadeTime time, float speed) {
    const auto lasts = [speed](float sec) { return std::chrono::duration_cast<winrt::Windows::Foundation::TimeSpan>(std::chrono::duration<float>(sec / speed)); };
    const auto fade = compositor.CreateScalarKeyFrameAnimation();
    fade.InsertKeyFrame(1.0f, to, compositor.CreateCubicBezierEasingFunction({1.0f / 3.0f, 0.0f}, {2.0f / 3.0f, 1.0f}));
    fade.Duration(lasts(time.sec));
    fade.DelayTime(lasts(time.after));
    visual.StartAnimation(L"Opacity", fade);
}

// A window whose content is a tree of visuals.
struct Window {
    Desktop::DesktopWindowTarget target{nullptr};
    ContainerVisual root{nullptr};

    bool Attach(HWND hwnd) {
        if (target) return true;
        if (!Start()) return false;
        const auto interop = Interop<ICompositorDesktopInterop_>(compositor, kCompositorDesktopInterop);
        if (!interop || FAILED(interop->CreateDesktopWindowTarget(hwnd, TRUE, winrt::put_abi(target)))) return false;
        root = compositor.CreateContainerVisual();
        target.Root(root);
        return true;
    }
    void Detach() {
        if (target) target.Close();
        target = nullptr;
        root = nullptr;
    }
};

// Shows a surface pixel for pixel.
CompositionSurfaceBrush BrushOf(const ICompositionSurface& surface) {
    auto brush = compositor.CreateSurfaceBrush(surface);
    brush.Stretch(CompositionStretch::None);
    brush.HorizontalAlignmentRatio(0.0f);
    brush.VerticalAlignmentRatio(0.0f);
    return brush;
}

// `draw(context)` draws with (0, 0) at the surface's corner.
template <class F>
bool Paint(const CompositionDrawingSurface& surface, F&& draw) {
    const auto interop = Interop<ICompositionDrawingSurfaceInterop_>(surface, kDrawingSurfaceInterop);
    ComPtr<ID2D1DeviceContext> context;
    POINT at = {};
    if (!interop || FAILED(interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), reinterpret_cast<void**>(context.GetAddressOf()), &at))) return false;
    context->SetDpi(96.0f, 96.0f);
    context->SetTransform(D2D1::Matrix3x2F::Translation(static_cast<float>(at.x), static_cast<float>(at.y)));
    context->Clear(D2D1::ColorF(0, 0.0f));
    draw(context.Get());
    return SUCCEEDED(interop->EndDraw());
}

// The island's window: one visual with everything the renderer draws. It outlives the renderer, which is made again when
// the graphics device is lost.
struct Stage : Window {
    SpriteVisual picture{nullptr};
    float opacity = 1.0f;   // where it is, or is going to

    bool Attach(HWND hwnd) {
        if (picture) return true;
        if (!Window::Attach(hwnd)) return false;
        picture = compositor.CreateSpriteVisual();
        picture.Opacity(opacity);
        root.Children().InsertAtTop(picture);
        return true;
    }
    bool Show(IDXGISwapChain1* swapChain) {
        ICompositionSurface surface{nullptr};
        const auto interop = Interop<ICompositorInterop_>(compositor, kCompositorInterop);
        if (!interop || FAILED(interop->CreateCompositionSurfaceForSwapChain(swapChain, winrt::put_abi(surface)))) return false;
        picture.Brush(BrushOf(surface));
        return true;
    }
    // All of it.
    void FadeTo(float to, FadeTime time) {
        if (std::exchange(opacity, to) == to || !picture) return;
        picture.StopAnimation(L"Opacity");
        if (time.sec <= 0.0f) return picture.Opacity(to);
        Fade(picture, to, time, MotionSpeed());
    }
    void Size(int w, int h) { picture.Size({static_cast<float>(w), static_cast<float>(h)}); }
    void Detach() {
        picture = nullptr;
        Window::Detach();
    }
} stage;
}
