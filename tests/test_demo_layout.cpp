// Unit tests for the demo grid hit-test in example/demo_layout.h (no GPU).
#include "demo_layout.h"

#include <cstdio>

static int gFailures = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++gFailures;                                                     \
        }                                                                    \
    } while (0)

// The 1000x700 window the examples open: the grid is the bottom floor(700 * 0.47) = 329 units, 8 x 3 cells of
// (1000 - 90) / 8 = 113.75 by (329 - 10 - 30) / 3 = 96.333 units, 10 apart.
static void cellRects()
{
    float r[4];
    CHECK(demoTileRect(0, 1000, 700, r));
    CHECK(r[0] == 10.0f && r[1] == 381.0f && r[2] == 113.75f);
    CHECK(r[3] > 96.33f && r[3] < 96.34f);
    CHECK(demoTileRect(DEMO_TILE_FOCUS_BLUR, 1000, 700, r));  // last cell: column 7, row 2
    CHECK(r[0] == 10.0f + 7 * 123.75f);
    CHECK(r[1] > 381.0f + 2 * 106.33f && r[1] < 381.0f + 2 * 106.34f);
    CHECK(!demoTileRect(DEMO_TILE_COUNT, 1000, 700, r));
    CHECK(!demoTileRect(-1, 1000, 700, r));
    CHECK(!demoTileRect(0, 80, 700, r));  // too narrow for any cell
}

static void tileAt()
{
    float r[4];
    for (int i = 0; i < DEMO_TILE_COUNT; i++) {
        demoTileRect(i, 1000, 700, r);
        CHECK(demoTileAt(r[0] + r[2] * 0.5f, r[1] + r[3] * 0.5f, 1000, 700) == i);
        CHECK(demoTileAt(r[0] + 0.5f, r[1] + 0.5f, 1000, 700) == i);
        CHECK(demoTileAt(r[0] + r[2] - 0.5f, r[1] + r[3] - 0.5f, 1000, 700) == i);
    }
    CHECK(DEMO_TILE_BLUR == 22 && DEMO_TILE_FOCUS_BLUR == 23);
    CHECK(demoTileAt(5, 400, 1000, 700) == -1);       // left margin
    CHECK(demoTileAt(128, 400, 1000, 700) == -1);     // gap between cells 0 and 1
    CHECK(demoTileAt(500, 100, 1000, 700) == -1);     // classic demo above the grid
    CHECK(demoTileAt(500, 375, 1000, 700) == -1);     // grid top margin
    CHECK(demoTileAt(-10, 400, 1000, 700) == -1);
    CHECK(demoTileAt(500, 800, 1000, 700) == -1);
    CHECK(demoTileAt(50, 50, 80, 700) == -1);
}

// The FBO examples' overlay parts are toggled by clicking the grid cell of the draw call each exercises.
static void overlayTiles()
{
    CHECK(DEMO_OVERLAY_COUNT == 2 && DEMO_OVERLAY_BARS == 0 && DEMO_OVERLAY_SQUARE == 1);
    CHECK(DEMO_TILE_RECTS == 0 && DEMO_TILE_IMAGES == 13);
    CHECK(demoOverlayForTile(DEMO_TILE_RECTS) == DEMO_OVERLAY_BARS);
    CHECK(demoOverlayForTile(DEMO_TILE_IMAGES) == DEMO_OVERLAY_SQUARE);
    for (int i = -1; i <= DEMO_TILE_COUNT; i++)
        if (i != DEMO_TILE_RECTS && i != DEMO_TILE_IMAGES) CHECK(demoOverlayForTile(i) == -1);
}

int main()
{
    cellRects();
    tileAt();
    overlayTiles();
    if (gFailures) {
        std::printf("test_demo_layout: %d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("test_demo_layout: all passed\n");
    return 0;
}
