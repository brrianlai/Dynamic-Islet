// What the views share. The Renderer is one of these; each view is a member of it and holds a reference to it (core_).
class RenderCore : public Canvas {
   public:
    Glyphs glyphs_{*this};
    ScrollingText titles_{*this};
    CoverArt cover_{*this};
    WaveBars wave_{*this};

    ComPtr<ID2D1Bitmap> notificationIconBitmap_;
    Animated pillText_;                    // 1 while a title or the lyrics are in the pill
    bool pillSaysTitle_ = true;            // the title, and not the lyrics; kept while it fades out
    LinearGradientSlot listFadeTop_, listFadeBottom_;      // the ends of a list that scrolls
};
