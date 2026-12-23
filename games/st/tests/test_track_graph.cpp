// Spirit Tracks track graph, shortest-path auto-router, and Rail Map destination picker tests.
#include <cstdio>

#include "st_track_graph.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

using namespace st::track;

static void test_locked_vs_unlocked() {
    const TrackGraph& g = world_graph();
    // With nothing unlocked (only unlock_bit == 0 edges), Aboda(0)->Castle(1)->Tower(2) works,
    // while Rabbitland(6) and Whittleton(3) / Sanctuary(4) / Temple(5) are unreachable.
    const TrackUnlockMask base = TrackUnlockMask::none();
    RouteResult r = find_route(g, base, /*start_edge=*/0, /*heading=*/+1, /*dest=*/1);
    CHECK(r.found);
    CHECK(r.steps.size() == 1);
    CHECK(r.steps[0].junction_id == 10 && r.steps[0].switch_dir == -1 && r.steps[0].exit_edge == 1);

    // Locked station must NOT be routed through.
    CHECK(!find_route(g, base, 0, +1, /*Rabbitland*/ 6).found);
    CHECK(!find_route(g, base, 0, +1, /*Whittleton*/ 3).found);

    // Unlock Rabbitland branch (kTrackFlags0 bit 0).
    TrackUnlockMask with_rabbit = base;
    with_rabbit.flags0_bits |= (1u << 0);
    r = find_route(g, with_rabbit, 0, +1, 6);
    CHECK(r.found);
    CHECK(r.steps.size() == 1);
    CHECK(r.steps[0].junction_id == 10 && r.steps[0].switch_dir == +1 && r.steps[0].exit_edge == 2);

    // Unlock Forest main glyph (kTrackMain bits 0 and 1) and verify multi-junction route Aboda -> Forest Temple.
    TrackUnlockMask forest_full = base;
    forest_full.main_bits |= (1u << 0) | (1u << 1);
    r = find_route(g, forest_full, 0, +1, /*Forest Temple*/ 5);
    CHECK(r.found);
    CHECK(r.steps.size() == 2);
    CHECK(r.steps[0].junction_id == 10 && r.steps[0].switch_dir == -1);
    CHECK(r.steps[1].junction_id == 11 && r.steps[1].switch_dir == -1);
}

static void test_both_entry_directions() {
    const TrackGraph& g = world_graph();
    const TrackUnlockMask all = TrackUnlockMask::all_unlocked();

    // Forward through Y-junction 10: trunk(0) -> left(1) or right(2).
    CHECK(g.junction_exit_for(10, 0, -1) == 1);
    CHECK(g.junction_exit_for(10, 0, +1) == 2);
    // Reverse through Y-junction 10: branch(1) or branch(2) merges onto trunk(0).
    CHECK(g.junction_exit_for(10, 1, -1) == 0);
    CHECK(g.junction_exit_for(10, 1, +1) == 0);
    CHECK(g.junction_exit_for(10, 2, -1) == 0);
    CHECK(g.junction_exit_for(10, 2, +1) == 0);

    // Route back from Hyrule Castle (edge 1, heading -1 toward junction 10) to Aboda Village (0).
    RouteResult back = find_route(g, all, /*start_edge=*/1, /*heading=*/-1, /*dest=*/0);
    CHECK(back.found);
    CHECK(back.edges.size() == 2 && back.edges[0] == 1 && back.edges[1] == 0);
}

static void test_blocked_edges_and_detour() {
    const TrackGraph& g = world_graph();
    const TrackUnlockMask all = TrackUnlockMask::all_unlocked();

    // Dark Realm has a direct route (400 -> 410 -> 401, len 4.0 + 4.5 = 8.5)
    // and a detour loop through Dark Shrine (400 -> 410 -> 402 -> 401, len 4.0 + 3.5 + 5.0 = 12.5).
    RouteResult direct = find_route(g, all, 400, +1, 401);
    CHECK(direct.found && direct.steps.size() == 1 && direct.steps[0].switch_dir == -1);

    // Blocking edge 401 (Demon Train on direct line) forces the detour via edge 402 (+1 Right).
    RouteResult detour = find_route(g, all, 400, +1, 401, {401});
    CHECK(detour.found && detour.steps.size() == 1 && detour.steps[0].switch_dir == +1 &&
          detour.steps[0].exit_edge == 402);

    // Blocking both direct (401) and detour (402) yields !found cleanly.
    CHECK(!find_route(g, all, 400, +1, 401, {401, 402}).found);
}

static void test_warp_gate_cross_realm() {
    const TrackGraph& g = world_graph();
    const TrackUnlockMask all = TrackUnlockMask::all_unlocked();
    // Forest Aboda (0) -> Snow Sanctuary (101) via Forest/Snow Warp Gate (edge 105).
    RouteResult r = find_route(g, all, 0, +1, 101);
    CHECK(r.found);
    bool used_warp = false;
    for (int eid : r.edges)
        if (eid == 105) used_warp = true;
    CHECK(used_warp);
}

static void test_rail_map_picker() {
    const TrackGraph& g = world_graph();
    TrackUnlockMask base = TrackUnlockMask::none();
    RailMapPicker picker;
    picker.open(g, base, Realm::Forest, /*current=*/0);
    CHECK(picker.is_open() && !picker.draw_mode());
    CHECK(picker.stations().size() == 3);  // Aboda(0), Hyrule Castle(1), Tower of Spirits(2)
    CHECK(picker.selected_station() == 0);

    picker.move(+1);
    CHECK(picker.selected_station() == 1);
    CHECK(picker.confirm() == 1);

    // Wrap around backwards.
    picker.move(-1);
    picker.move(-1);
    CHECK(picker.selected_station() == 2);

    // Single click near Hyrule Castle (128, 120) selects station 1.
    picker.pointer_down(130, 118);
    picker.pointer_move(131, 119);  // under drag threshold
    CHECK(picker.pointer_up(g, 131, 119) == 1);
    CHECK(!picker.draw_mode());

    // Drag beyond threshold enables freehand draw mode and does not pick a station.
    picker.pointer_down(128, 120);
    picker.pointer_move(150, 120);
    CHECK(picker.draw_mode());
    CHECK(picker.pointer_up(g, 150, 120) == -1);
    CHECK(picker.confirm() == -1);  // confirm suppressed in draw mode
    picker.close();
    CHECK(!picker.is_open());
}

static void test_read_unlock_mask() {
    // Fake memory: ps -> tracks -> main_bits & flags0_bits.
    auto peek = [](uint32_t addr) -> uint32_t {
        if (addr == 0x027E0CE0u) return 0x02100000u;  // kPlayerStatePtr
        if (addr == 0x02100034u) return 0x02101000u;  // kPsTracks
        if (addr == 0x02101030u) return 0x000000A5u;  // kTrackMain
        if (addr == 0x02101038u) return 0x00000012u;  // kTrackFlags0
        return 0u;
    };
    const TrackUnlockMask m = read_unlock_mask(peek);
    CHECK(m.main_bits == 0xA5u && m.flags0_bits == 0x12u);
}

int main() {
    test_locked_vs_unlocked();
    test_both_entry_directions();
    test_blocked_edges_and_detour();
    test_warp_gate_cross_realm();
    test_rail_map_picker();
    test_read_unlock_mask();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("track_graph: all checks passed\n");
    return 0;
}
