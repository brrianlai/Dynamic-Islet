// What the views share. The Renderer is one of these; each view is a member of it and holds a reference to it (core_).
class RenderCore : public Canvas {
   public:
    Glyphs glyphs_{*this};
    ScrollingText titles_{*this};
    BitmapDrawing images_{*this};
    CoverArt cover_{*this, images_};
    WaveBars wave_{*this};

    Animated pillText_;                    // 1 while a title or the lyrics are in the pill
    bool pillSaysTitle_ = true;            // and not the lyrics; kept while it fades out
    LinearGradientSlot listFade_;                          // the ends of a list that scrolls
};
