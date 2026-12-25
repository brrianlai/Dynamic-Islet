// Outlines as path data (M, L, Q, C and Z), read and turned into shapes. The icons and the weather symbols are kept as such.
struct SvgCmd { char op; float v[6]; };
struct SvgPath {
    std::vector<SvgCmd> cmds;
    float cx = 0.0f, cy = 0.0f;   // center of the bounds; the glyph is drawn about it
};
SvgPath ParseSvgPath(const char* d) {
    SvgPath path;
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const char* c = d; *c;) {
        while (*c == ' ') ++c;
        if (!*c) break;
        SvgCmd cmd = {*c++, {}};
        const int n = cmd.op == 'C' ? 6 : cmd.op == 'Q' ? 4 : (cmd.op == 'Z' ? 0 : 2);
        for (int i = 0; i < n; ++i) {
            char* end = nullptr;
            cmd.v[i] = std::strtof(c, &end);
            c = end;
            if (i % 2 == 0) { minX = std::min(minX, cmd.v[i]); maxX = std::max(maxX, cmd.v[i]); }
            else            { minY = std::min(minY, cmd.v[i]); maxY = std::max(maxY, cmd.v[i]); }
        }
        path.cmds.push_back(cmd);
    }
    path.cx = (minX + maxX) * 0.5f;
    path.cy = (minY + maxY) * 0.5f;
    return path;
}

// Builds the figures in `cmds` about (cx, cy), SVG y-up flipped to D2D's y-down.
ComPtr<ID2D1PathGeometry> BuildSvg(ID2D1Factory* factory, std::span<const SvgCmd> cmds, float cx, float cy, float scale, float dx) {
    auto P = [&](float x, float y) { return D2D1::Point2F((x - cx) * scale + dx, (cy - y) * scale); };

    ComPtr<ID2D1PathGeometry> geom;
    if (!factory || FAILED(factory->CreatePathGeometry(&geom)) || !geom) return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geom->Open(&sink)) || !sink) return nullptr;
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    bool open = false;
    for (const SvgCmd& cmd : cmds) {
        switch (cmd.op) {
            case 'M':
                if (open) sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->BeginFigure(P(cmd.v[0], cmd.v[1]), D2D1_FIGURE_BEGIN_FILLED);
                open = true;
                break;
            case 'L': sink->AddLine(P(cmd.v[0], cmd.v[1])); break;
            case 'Q':
                sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(P(cmd.v[0], cmd.v[1]), P(cmd.v[2], cmd.v[3])));
                break;
            case 'C':
                sink->AddBezier(D2D1::BezierSegment(P(cmd.v[0], cmd.v[1]), P(cmd.v[2], cmd.v[3]), P(cmd.v[4], cmd.v[5])));
                break;
            case 'Z':
                if (open) sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                open = false;
                break;
        }
    }
    if (open) sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (FAILED(sink->Close())) return nullptr;
    return geom;
}
