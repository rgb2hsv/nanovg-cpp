// Where the draw-call grid's cells sit in the demo window, shared by the C++ and C demos (which draw them) and
// the frosted examples (which toggle their effects when the two blurImage cells are clicked). Window units.
#pragma once

#define DEMO_TILE_COLS 8
#define DEMO_TILE_ROWS 3
#define DEMO_TILE_COUNT 24
#define DEMO_TILE_BLUR 22        // "blurImage: Gaussian / Kawase / Box"
#define DEMO_TILE_FOCUS_BLUR 23  // "blurImage(amount): depth of field"

// Height of the draw-call grid at the bottom of a window `height` units tall; the classic demo fills the rest.
static inline float demoGridHeight(float height)
{
    return (float)(int)(height * 0.47f);  // floor for the positive sizes windows have
}

// Cell i of a grid at (x, y) of size width x height: r = {x, y, w, h}. Returns 0 if i is out of range or the
// cells have no area.
static inline int demoGridCellRect(int i, float x, float y, float width, float height, float r[4])
{
    const float pad = 10.0f, top = 10.0f;
    const float cw = (width - pad * (DEMO_TILE_COLS + 1)) / DEMO_TILE_COLS;
    const float ch = (height - top - pad * DEMO_TILE_ROWS) / DEMO_TILE_ROWS;
    if (i < 0 || i >= DEMO_TILE_COUNT || cw <= 0.0f || ch <= 0.0f) return 0;
    r[0] = x + pad + (i % DEMO_TILE_COLS) * (cw + pad);
    r[1] = y + top + (i / DEMO_TILE_COLS) * (ch + pad);
    r[2] = cw;
    r[3] = ch;
    return 1;
}

// Cell i of the grid in a demo window of width x height.
static inline int demoTileRect(int i, float width, float height, float r[4])
{
    const float gh = demoGridHeight(height);
    return demoGridCellRect(i, 0.0f, height - gh, width, gh, r);
}

// The grid cell under (mx, my) in a demo window of width x height, or -1.
static inline int demoTileAt(float mx, float my, float width, float height)
{
    float r[4];
    int i;
    for (i = 0; i < DEMO_TILE_COUNT; i++)
        if (demoTileRect(i, width, height, r) && mx >= r[0] && mx < r[0] + r[2] && my >= r[1] && my < r[1] + r[3]) return i;
    return -1;
}

// The FBO examples draw an overlay over the demo; each part is toggled by clicking the grid cell of the draw call it
// exercises.
#define DEMO_TILE_RECTS 0    // "drawRect / drawRoundRect"
#define DEMO_TILE_IMAGES 13  // "drawImage / drawImageRect"
#define DEMO_OVERLAY_COUNT 2
#define DEMO_OVERLAY_BARS 0    // the translucent rainbow bars: filled rects
#define DEMO_OVERLAY_SQUARE 1  // the moving orange-bordered square: filled with an image of the FBO

// The overlay part grid cell `tile` toggles, or -1.
static inline int demoOverlayForTile(int tile)
{
    return tile == DEMO_TILE_RECTS ? DEMO_OVERLAY_BARS : tile == DEMO_TILE_IMAGES ? DEMO_OVERLAY_SQUARE : -1;
}
