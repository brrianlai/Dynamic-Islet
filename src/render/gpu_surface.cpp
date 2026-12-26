// The graphics device, and the swap chain the island is shown through: D3D11 and a D2D device context on it.
class GpuSurface {
   public:
    static inline D3D_DRIVER_TYPE driver = D3D_DRIVER_TYPE_HARDWARE;   // the screenshot tests draw with WARP
    // @testing
    static inline UINT refreshes = 1;   // 0: a frame doesn't wait for the screen, for tests with a clock of their own
    // @end testing

    // D3D11 device (the hardware one, or WARP if there is none), D2D device context
    // and the composition device the menus draw with. The swap chain comes later,
    // once the stage size is known.
    bool CreateGpuDevice() {
        const auto create = [this](D3D_DRIVER_TYPE type) {
            UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
            // A frame here is so little work that handing it to the driver's own threads costs more than doing it.
            // WARP draws with the CPU, and does need its threads.
            if (type == D3D_DRIVER_TYPE_HARDWARE) flags |= D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;
            return D3D11CreateDevice(nullptr, type, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &d3dDevice_, nullptr, nullptr);
        };
        HRESULT hr = create(driver);
        if (FAILED(hr)) hr = create(D3D_DRIVER_TYPE_WARP);
        if (FAILED(hr) || FAILED(d3dDevice_.As(&dxgiDevice_))) return false;
        ComPtr<IDXGIDevice1> dxgiDevice1;
        if (SUCCEEDED(dxgiDevice_.As(&dxgiDevice1))) dxgiDevice1->SetMaximumFrameLatency(1);
        if (FAILED(d2dFactory_->CreateDevice(dxgiDevice_.Get(), &d2dDevice_)) ||
            FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &target_))) {
            return false;
        }
        target_->SetDpi(96.0f, 96.0f);   // one DIP = one pixel, as the layout expects
        if (!Compose::stage.Attach(hwnd_)) return false;
        const auto interop = Compose::Interop<ICompositorInterop_>(Compose::compositor, kCompositorInterop);
        return interop && SUCCEEDED(interop->CreateGraphicsDevice(d2dDevice_.Get(), winrt::put_abi(surfaces_)));
    }

    // A premultiplied-alpha flip swap chain the size of the stage, shown through
    // the composition visual. Resized only when the stage size changes.
    bool EnsureSwapChain(int width, int height) {
        width = std::max(width, 1);
        height = std::max(height, 1);
        target_->SetTarget(nullptr);
        backBuffer_.Reset();
        HRESULT hr = S_OK;
        if (!swapChain_) {
            ComPtr<IDXGIAdapter> adapter;
            ComPtr<IDXGIFactory2> factory;
            if (FAILED(dxgiDevice_->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) {
                recreateTarget_ = true;   // the device may have gone again already: only another one helps
                return false;
            }
            DXGI_SWAP_CHAIN_DESC1 desc = {};
            desc.Width = static_cast<UINT>(width);
            desc.Height = static_cast<UINT>(height);
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 2;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
            hr = factory->CreateSwapChainForComposition(d3dDevice_.Get(), &desc, nullptr, &swapChain_);
            if (FAILED(hr) || !Compose::stage.Show(swapChain_.Get())) {
                swapChain_.Reset();
                recreateTarget_ = true;
                return false;
            }
        } else {
            hr = swapChain_->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, 0);
            if (FAILED(hr)) {
                recreateTarget_ = true;
                return false;
            }
        }
        ComPtr<IDXGISurface> surface;
        if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;
        const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
        if (FAILED(target_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &backBuffer_))) return false;
        target_->SetTarget(backBuffer_.Get());
        Compose::stage.Size(width, height);
        bitmapWidth_ = width;
        bitmapHeight_ = height;
        stageValid_ = false;   // the next present is a full one
        return true;
    }

    bool recreateTarget_ = false;
    HWND hwnd_ = nullptr;
    int bitmapWidth_ = 0;     // swap chain size = stage size
    int bitmapHeight_ = 0;
    // GPU presentation: D3D11 + D2D device context into a composition swap chain.
    ComPtr<ID3D11Device> d3dDevice_;
    ComPtr<IDXGIDevice> dxgiDevice_;
    ComPtr<ID2D1Device> d2dDevice_;
    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<ID2D1Bitmap1> backBuffer_;
    winrt::Windows::UI::Composition::CompositionGraphicsDevice surfaces_{nullptr};   // makes the surfaces menus draw on
    bool stageValid_ = false;
    ComPtr<ID2D1Factory1> d2dFactory_;
    ComPtr<ID2D1DeviceContext> target_;
};
