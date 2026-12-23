// Spirit Tracks rail network graph, shortest-path auto-router, and Rail Map destination picker.
// Pure C++ (no SDL, no OpenGL, no ROM data): unit-tested in games/st/tests/test_track_graph.cpp.
//
// Each realm (Forest, Snow, Ocean, Fire, Dark) has a compact static graph of:
// - Stations (selectable destinations with DS Rail Map coordinates)
// - Junctions (explicit -1 Left / +1 Right exit edge mapping keyed by entry edge)
// - Warp Gates (optional cross-node shortcuts tagged with unlock bits)
//
// Edges are tagged with their unlock bank & bit matching TrackState (*(kPlayerState + 0x34)):
// - kTrackMain (offset 0x30)   -> bank 0
// - kTrackFlags0 (offset 0x38) -> bank 1
// An edge with unlock_bit == 0 is always unlocked (initial realm tracks).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace st::track {

enum class Realm : int {
    Forest = 0,
    Snow = 1,
    Ocean = 2,
    Fire = 3,
    Dark = 4,
    Count = 5,
};

const char* realm_name(Realm r);

enum class NodeKind : int {
    Station = 0,
    Junction = 1,
    WarpGate = 2,
};

// Matches TrackState (*(kPlayerState + 0x34)) in st_showcase.hpp.
enum UnlockBank : uint8_t {
    kBankMain = 0,    // kTrackMain   (0x30)
    kBankFlags0 = 1,  // kTrackFlags0 (0x38)
};

struct TrackUnlockMask {
    uint32_t main_bits = 0;    // TrackState + 0x30 (kTrackMain)
    uint32_t flags0_bits = 0;  // TrackState + 0x38 (kTrackFlags0)

    static TrackUnlockMask all_unlocked() { return {0xFFFFFFFFu, 0xFFFFFFFFu}; }
    static TrackUnlockMask none() { return {0u, 0u}; }
};

// Explicit switch mapping when entering a Junction via `entry_edge`.
// switch_dir: -1 = Left, +1 = Right. An exit of -1 means unavailable from that entry edge.
struct JunctionExit {
    int entry_edge = -1;
    int left_edge = -1;
    int right_edge = -1;
};

struct Node {
    int id = -1;
    NodeKind kind = NodeKind::Station;
    Realm realm = Realm::Forest;
    std::string name;
    // DS touch-screen Rail Map coordinates (0..255, 0..191) for Stations/WarpGates.
    int map_x = 128;
    int map_y = 96;
    // Populated for Junction nodes (and optional multi-way WarpGate links).
    std::vector<JunctionExit> exits;
};

struct Edge {
    int id = -1;
    int node_a = -1;
    int node_b = -1;
    float length = 1.0f;
    Realm realm = Realm::Forest;
    UnlockBank unlock_bank = kBankMain;
    uint32_t unlock_bit = 0;  // 0 = always unlocked
    bool is_warp = false;     // true for instant Warp Gate links
};

struct TrackGraph {
    std::vector<Node> nodes;
    std::vector<Edge> edges;

    const Node* find_node(int id) const;
    const Edge* find_edge(int id) const;
    int other_node(const Edge& e, int from_node) const;
    // Returns exit edge id for `switch_dir` (-1 Left, +1 Right) when entering `junction_id` via `entry_edge`,
    // or -1 if invalid / not a junction / exit not mapped.
    int junction_exit_for(int junction_id, int entry_edge, int switch_dir) const;
    // Returns edges incident to `node_id`.
    std::vector<int> edges_at(int node_id) const;
};

bool is_edge_unlocked(const Edge& e, const TrackUnlockMask& mask);

// Reads TrackUnlockMask from game memory using `kPlayerStatePtr` / `kPsTracks` / `kTrackMain` / `kTrackFlags0`.
TrackUnlockMask read_unlock_mask(const std::function<uint32_t(uint32_t)>& peek32);

struct RouteStep {
    int junction_id = -1;  // node id where the switch decision occurs
    int entry_edge = -1;   // edge used to approach the junction
    int switch_dir = 0;    // -1 Left, +1 Right (0 for straight/warp transition)
    int exit_edge = -1;    // edge entered after the junction
    float dist = 0.0f;     // cumulative distance from start to this junction
};

struct RouteResult {
    bool found = false;
    float total_dist = 0.0f;
    int dest_station = -1;
    std::vector<RouteStep> steps;  // ordered switch instructions along the route
    std::vector<int> edges;        // ordered edge ids from start_edge to destination
};

// Shortest-path Dijkstra solver over unlocked, unblocked edges.
// - `start_edge`: edge the train is currently on.
// - `heading`: +1 moving from node_a -> node_b, -1 moving from node_b -> node_a.
// - `dest_station`: target Station node id.
// - `blocked_edges`: optional list of edge ids to avoid (e.g. Demon Train segments).
RouteResult find_route(const TrackGraph& graph, const TrackUnlockMask& unlocked_mask, int start_edge, int heading,
                       int dest_station, const std::vector<int>& blocked_edges = {});

// Returns all Station node ids in `realm` that are reachable via at least one unlocked edge.
std::vector<int> unlocked_stations(const TrackGraph& graph, const TrackUnlockMask& unlocked_mask, Realm realm);

// Returns the compact static graph containing all 5 Spirit Tracks realms (Forest, Snow, Ocean, Fire, Dark).
const TrackGraph& world_graph();

// ---- Rail Map destination picker (pure logic, unit-testable) -----------------------------------------------------
class RailMapPicker {
public:
    static constexpr int kHitRadiusPx = 18;
    static constexpr int kDragThresholdPx = 8;

    void open(const TrackGraph& graph, const TrackUnlockMask& unlocked, Realm realm, int current_station = -1);
    void close();
    bool is_open() const { return open_; }
    bool draw_mode() const { return draw_mode_; }
    void set_draw_mode(bool on) { draw_mode_ = on; }
    void toggle_draw_mode() { draw_mode_ = !draw_mode_; }

    const std::vector<int>& stations() const { return stations_; }
    int cursor_index() const { return cursor_; }
    int selected_station() const;

    // Move selection with D-pad/stick/arrow keys (dir: -1 prev / +1 next).
    void move(int dir);
    // Confirm current selection; returns station node id or -1 if none / in draw mode.
    int confirm();

    // Pointer interaction in DS touch coordinates (0..255, 0..191).
    // Single click within kHitRadiusPx of an unlocked station selects & returns its node id.
    // Dragging beyond kDragThresholdPx switches to freehand draw mode (returns -1).
    void pointer_down(int x, int y);
    void pointer_move(int x, int y);
    int pointer_up(const TrackGraph& graph, int x, int y);

    // Hit-test unlocked station at DS coords (x, y); returns node id or -1.
    int hit_test(const TrackGraph& graph, int x, int y) const;

private:
    bool open_ = false;
    bool draw_mode_ = false;
    std::vector<int> stations_;
    int cursor_ = 0;

    bool pointer_active_ = false;
    bool dragged_ = false;
    int down_x_ = 0;
    int down_y_ = 0;
};

}  // namespace st::track
