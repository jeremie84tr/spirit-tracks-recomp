// st patch (third_party/CMakeLists.txt): the top screen's picture elements copied to the touch screen.
//
// Two-screen 3D shown as one view (Spirit Tracks: the title, the opening cutscene, the Tower of Spirits' rooms): engine A
// draws the top screen's scene one frame and the touch screen's the next, each now the whole view (the split view
// joined), and the frontend shows only the touch screen's. What the game draws in screen space (an orthographic
// projection, not the camera's) on the top screen alone, such as the title's logo, was lost with the top screen's
// picture. Each top-screen scene's such polygons are kept here, moved to where the top screen is in the joined view
// (the view's top half, half as wide and high, in the middle), and drawn in the touch screen's scenes after it.
// Their textures and palettes are the game's own, still in VRAM. Their depth is 0: drawn over the view, out of the blur.

u8 FfccPolyScreen[4096];  // per PolygonRAM slot: drawn with an orthographic projection (SubmitPolygon)
static Polygon ffcc_copy_polys[512];
static Vertex ffcc_copy_verts[4096];
static int ffcc_copy_count = 0;
static int ffcc_copy_age = 1000;  // touch-screen scenes since the top screen's elements were kept
static bool ffcc_copy_on = false;  // the render list is a touch-screen scene's: FfccScreenCopyAdd adds them
static int ffcc_copy_split_seen = 0;

// At each scene's swap (VBlank, the game's scenes and the interpolation's replays alike).
static void FfccScreenCopyScene(GPU3D& g)
{
    const bool split = ffcc_join_screens && ffcc_join_split != ffcc_copy_split_seen;
    ffcc_copy_split_seen = ffcc_join_split;
    ffcc_copy_on = false;
    if (!split)
    {
        ffcc_copy_count = 0;
        ffcc_copy_age = 1000;
        return;
    }
    // (GPU.ScreenSwap is still the frame on screen's: the scene swapped in now is shown in the next one, on the other
    // screen. Set, engine A is on the top screen now: this scene is the touch screen's.)
    if (g.GPU.ScreenSwap)
    {
        ffcc_copy_on = ffcc_copy_count > 0 && ++ffcc_copy_age <= 4;
        return;
    }
    // The top screen's scene: keep its screen-space polygons.
    const s32 cx = 128 + FfccWideExtra;  // (the 3D's middle, widened or not)
    ffcc_copy_count = 0;
    int nv = 0;
    for (u32 i = 0; i < g.RenderNumPolygons; i++)
    {
        const Polygon* p = g.RenderPolygonRAM[i];
        if (!p || !FfccPolyScreen[p - &g.PolygonRAM[0]]) continue;
        if (ffcc_copy_count == 512 || nv + (int)p->NumVertices > 4096) break;
        Polygon& q = ffcc_copy_polys[ffcc_copy_count++];
        q = *p;
        for (u32 v = 0; v < p->NumVertices; v++)
        {
            Vertex& w = ffcc_copy_verts[nv++];
            w = *p->Vertices[v];
            w.FinalPosition[0] = cx + (w.FinalPosition[0] - cx) / 2;
            w.FinalPosition[1] /= 2;
            w.HiresPosition[0] = (cx << 4) + (w.HiresPosition[0] - (cx << 4)) / 2;
            w.HiresPosition[1] /= 2;
            q.Vertices[v] = &w;
            q.FinalZ[v] = 0;  // (in front of everything, and kept sharp by the depth of field: runtime/src/gl_cinema.cpp)
        }
        q.XTop = cx + (q.XTop - cx) / 2;
        q.XBottom = cx + (q.XBottom - cx) / 2;
        q.YTop /= 2;
        q.YBottom /= 2;
    }
    ffcc_copy_age = 0;
}

// Before rendering (GLRenderer3D::RenderFrame): the kept elements join the touch screen's render list, the opaque ones
// after its opaque polygons and the translucent ones at the end (drawn last, over the view). Returns the list's length
// before, which the renderer puts back after (the list itself is the game's, saved in save states).
u32 FfccScreenCopyAdd(GPU3D& g)
{
    const u32 n0 = g.RenderNumPolygons;
    if (!ffcc_copy_on) return n0;
    u32 first_trans = 0;
    while (first_trans < n0 && !g.RenderPolygonRAM[first_trans]->Translucent) first_trans++;
    u32 n = n0;
    // (Opaque ones: the translucent part moves up to make room.)
    int opaque = 0;
    for (int i = 0; i < ffcc_copy_count; i++)
        if (!ffcc_copy_polys[i].Translucent) opaque++;
    if (n + (u32)opaque > 2048) return n0;
    for (u32 i = n; i-- > first_trans;) g.RenderPolygonRAM[i + opaque] = g.RenderPolygonRAM[i];
    u32 at = first_trans;
    for (int i = 0; i < ffcc_copy_count; i++)
        if (!ffcc_copy_polys[i].Translucent) g.RenderPolygonRAM[at++] = &ffcc_copy_polys[i];
    n += opaque;
    for (int i = 0; i < ffcc_copy_count && n < 2048; i++)
        if (ffcc_copy_polys[i].Translucent) g.RenderPolygonRAM[n++] = &ffcc_copy_polys[i];
    g.RenderNumPolygons = n;
    return n0;
}

// After rendering: the game's list as it was.
void FfccScreenCopyRestore(GPU3D& g, u32 n0)
{
    if (g.RenderNumPolygons == n0) return;
    // (Take the copies out: the game's polygons are in PolygonRAM, the copies are not.)
    u32 out = 0;
    for (u32 i = 0; i < g.RenderNumPolygons; i++)
    {
        Polygon* p = g.RenderPolygonRAM[i];
        if (p >= &ffcc_copy_polys[0] && p < &ffcc_copy_polys[512]) continue;
        g.RenderPolygonRAM[out++] = p;
    }
    g.RenderNumPolygons = n0;
}

