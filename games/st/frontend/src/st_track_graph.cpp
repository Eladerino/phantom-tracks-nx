#include "st_track_graph.hpp"

#include "st_showcase.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <unordered_set>

namespace st::track {

const char* realm_name(Realm r) {
    switch (r) {
        case Realm::Forest: return "Forest";
        case Realm::Snow: return "Snow";
        case Realm::Ocean: return "Ocean";
        case Realm::Fire: return "Fire";
        case Realm::Dark: return "Dark";
        default: return "Unknown";
    }
}

const Node* TrackGraph::find_node(int id) const {
    for (const auto& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

const Edge* TrackGraph::find_edge(int id) const {
    for (const auto& e : edges)
        if (e.id == id) return &e;
    return nullptr;
}

int TrackGraph::other_node(const Edge& e, int from_node) const {
    if (e.node_a == from_node) return e.node_b;
    if (e.node_b == from_node) return e.node_a;
    return -1;
}

int TrackGraph::junction_exit_for(int junction_id, int entry_edge, int switch_dir) const {
    const Node* n = find_node(junction_id);
    if (!n || n->kind != NodeKind::Junction) return -1;
    for (const auto& ex : n->exits) {
        if (ex.entry_edge == entry_edge) {
            if (switch_dir < 0) return ex.left_edge;
            if (switch_dir > 0) return ex.right_edge;
            return -1;
        }
    }
    return -1;
}

std::vector<int> TrackGraph::edges_at(int node_id) const {
    std::vector<int> out;
    for (const auto& e : edges) {
        if (e.node_a == node_id || e.node_b == node_id) out.push_back(e.id);
    }
    return out;
}

bool is_edge_unlocked(const Edge& e, const TrackUnlockMask& mask) {
    if (e.unlock_bit == 0) return true;
    const uint32_t word = (e.unlock_bank == kBankMain) ? mask.main_bits : mask.flags0_bits;
    return (word & e.unlock_bit) != 0;
}

TrackUnlockMask read_unlock_mask(const std::function<uint32_t(uint32_t)>& peek32) {
    TrackUnlockMask mask;
    if (!peek32) return mask;
    const uint32_t ps = peek32(st::showcase::kPlayerStatePtr);
    if (ps - 0x02000000u >= 0x400000u || (ps & 3)) return mask;
    const uint32_t tracks = peek32(ps + st::showcase::kPsTracks);
    if (tracks - 0x02000000u >= 0x400000u || (tracks & 3)) return mask;
    mask.main_bits = peek32(tracks + st::showcase::kTrackMain);
    mask.flags0_bits = peek32(tracks + st::showcase::kTrackFlags0);
    return mask;
}

RouteResult find_route(const TrackGraph& graph, const TrackUnlockMask& unlocked_mask, int start_edge, int heading,
                       int dest_station, const std::vector<int>& blocked_edges) {
    RouteResult res;
    res.dest_station = dest_station;

    const Edge* se = graph.find_edge(start_edge);
    const Node* dn = graph.find_node(dest_station);
    if (!se || !dn || dn->kind != NodeKind::Station) return res;

    std::unordered_set<int> blocked(blocked_edges.begin(), blocked_edges.end());

    // State in Dijkstra: arriving at `node_id` via `entry_edge`.
    struct State {
        int node_id;
        int entry_edge;
        float dist;
        bool operator>(const State& o) const { return dist > o.dist; }
    };

    auto encode = [](int node_id, int edge_id) -> uint64_t {
        return (uint64_t(uint32_t(node_id)) << 32) | uint32_t(edge_id);
    };

    struct Parent {
        uint64_t prev_key = 0;
        bool has_prev = false;
        int junction_id = -1;
        int entry_edge = -1;
        int switch_dir = 0;
        int exit_edge = -1;
        float dist_at_node = 0.0f;
    };

    std::priority_queue<State, std::vector<State>, std::greater<State>> pq;
    std::vector<std::pair<uint64_t, float>> best_list;
    std::vector<std::pair<uint64_t, Parent>> parent_list;

    auto get_best = [&](uint64_t k) -> float {
        for (const auto& kv : best_list)
            if (kv.first == k) return kv.second;
        return std::numeric_limits<float>::infinity();
    };
    auto set_best = [&](uint64_t k, float v) {
        for (auto& kv : best_list) {
            if (kv.first == k) {
                kv.second = v;
                return;
            }
        }
        best_list.push_back({k, v});
    };
    auto get_parent = [&](uint64_t k) -> const Parent* {
        for (const auto& kv : parent_list)
            if (kv.first == k) return &kv.second;
        return nullptr;
    };
    auto set_parent = [&](uint64_t k, const Parent& p) {
        for (auto& kv : parent_list) {
            if (kv.first == k) {
                kv.second = p;
                return;
            }
        }
        parent_list.push_back({k, p});
    };

    // Determine initial front node from heading (+1: node_a -> node_b, -1: node_b -> node_a).
    const int first_node = (heading < 0) ? se->node_a : se->node_b;
    const uint64_t start_key = encode(first_node, se->id);
    set_best(start_key, 0.0f);
    set_parent(start_key, Parent{0, false, -1, -1, 0, se->id, 0.0f});
    pq.push({first_node, se->id, 0.0f});

    // If heading is 0 (unknown), also allow starting toward the other end.
    if (heading == 0) {
        const uint64_t alt_key = encode(se->node_a, se->id);
        if (alt_key != start_key) {
            set_best(alt_key, 0.0f);
            set_parent(alt_key, Parent{0, false, -1, -1, 0, se->id, 0.0f});
            pq.push({se->node_a, se->id, 0.0f});
        }
    }

    uint64_t goal_key = 0;
    bool reached = false;
    float goal_dist = 0.0f;

    while (!pq.empty()) {
        const State cur = pq.top();
        pq.pop();
        const uint64_t cur_key = encode(cur.node_id, cur.entry_edge);
        if (cur.dist > get_best(cur_key) + 1e-6f) continue;

        if (cur.node_id == dest_station) {
            reached = true;
            goal_key = cur_key;
            goal_dist = cur.dist;
            break;
        }

        const Node* n = graph.find_node(cur.node_id);
        if (!n) continue;

        auto try_edge = [&](int next_edge_id, int switch_dir) {
            if (next_edge_id < 0 || next_edge_id == cur.entry_edge) return;
            if (blocked.count(next_edge_id)) return;
            const Edge* ne = graph.find_edge(next_edge_id);
            if (!ne || !is_edge_unlocked(*ne, unlocked_mask)) return;
            const int next_node = graph.other_node(*ne, cur.node_id);
            if (next_node < 0) return;

            const float nd = cur.dist + ne->length;
            const uint64_t nk = encode(next_node, ne->id);
            if (nd + 1e-6f < get_best(nk)) {
                set_best(nk, nd);
                set_parent(nk, Parent{cur_key, true, n->id, cur.entry_edge, switch_dir, ne->id, cur.dist});
                pq.push({next_node, ne->id, nd});
            }
        };

        if (n->kind == NodeKind::Junction) {
            bool matched_exit = false;
            for (const auto& ex : n->exits) {
                if (ex.entry_edge == cur.entry_edge) {
                    matched_exit = true;
                    if (ex.left_edge >= 0) try_edge(ex.left_edge, -1);
                    if (ex.right_edge >= 0) try_edge(ex.right_edge, +1);
                }
            }
            (void)matched_exit;
        } else {
            // Station or WarpGate: can continue out through any other incident edge (no switch dir).
            for (int eid : graph.edges_at(n->id)) {
                try_edge(eid, 0);
            }
        }
    }

    if (!reached) return res;

    // Reconstruct edges and junction switch steps.
    std::vector<RouteStep> rev_steps;
    std::vector<int> rev_edges;
    uint64_t k = goal_key;
    while (true) {
        const Parent* p = get_parent(k);
        if (!p) break;
        rev_edges.push_back(p->exit_edge);
        if (p->has_prev && p->switch_dir != 0) {
            rev_steps.push_back({p->junction_id, p->entry_edge, p->switch_dir, p->exit_edge, p->dist_at_node});
        }
        if (!p->has_prev) break;
        k = p->prev_key;
    }

    std::reverse(rev_steps.begin(), rev_steps.end());
    std::reverse(rev_edges.begin(), rev_edges.end());

    res.found = true;
    res.total_dist = goal_dist;
    res.steps = std::move(rev_steps);
    res.edges = std::move(rev_edges);
    return res;
}

std::vector<int> unlocked_stations(const TrackGraph& graph, const TrackUnlockMask& unlocked_mask, Realm realm) {
    std::vector<int> out;
    for (const auto& n : graph.nodes) {
        if (n.kind != NodeKind::Station || n.realm != realm) continue;
        bool reachable = false;
        for (int eid : graph.edges_at(n.id)) {
            const Edge* e = graph.find_edge(eid);
            if (e && is_edge_unlocked(*e, unlocked_mask)) {
                reachable = true;
                break;
            }
        }
        if (reachable) out.push_back(n.id);
    }
    return out;
}

namespace {

void add_junction_pair(Node& j, int entry_edge, int left_edge, int right_edge) {
    j.exits.push_back({entry_edge, left_edge, right_edge});
}

// Helper to add a simple bidirectional Y-fork: entering from trunk gives Left=a, Right=b;
// entering from a merges onto trunk (either direction); entering from b merges onto trunk.
void make_y_junction(TrackGraph& g, int junction_id, int trunk, int left_branch, int right_branch) {
    for (auto& n : g.nodes) {
        if (n.id == junction_id) {
            add_junction_pair(n, trunk, left_branch, right_branch);
            add_junction_pair(n, left_branch, trunk, trunk);
            add_junction_pair(n, right_branch, trunk, trunk);
            return;
        }
    }
}

TrackGraph build_world_graph() {
    TrackGraph g;

    auto add_node = [&](int id, NodeKind kind, Realm realm, const char* name, int mx, int my) {
        g.nodes.push_back({id, kind, realm, name, mx, my, {}});
    };
    auto add_edge = [&](int id, int a, int b, float len, Realm realm, UnlockBank bank, uint32_t bit,
                        bool warp = false) {
        g.edges.push_back({id, a, b, len, realm, bank, bit, warp});
    };

    // ---- Realm 0: Forest Realm (IDs 0..99) ----
    add_node(0, NodeKind::Station, Realm::Forest, "Aboda Village", 60, 155);
    add_node(1, NodeKind::Station, Realm::Forest, "Hyrule Castle", 128, 120);
    add_node(2, NodeKind::Station, Realm::Forest, "Tower of Spirits", 128, 80);
    add_node(3, NodeKind::Station, Realm::Forest, "Whittleton", 180, 130);
    add_node(4, NodeKind::Station, Realm::Forest, "Forest Sanctuary", 195, 70);
    add_node(5, NodeKind::Station, Realm::Forest, "Forest Temple", 225, 45);
    add_node(6, NodeKind::Station, Realm::Forest, "Rabbitland Rescue", 95, 160);
    add_node(10, NodeKind::Junction, Realm::Forest, "Castle South Jct", 105, 140);
    add_node(11, NodeKind::Junction, Realm::Forest, "Tower East Jct", 160, 95);
    add_node(19, NodeKind::WarpGate, Realm::Forest, "Forest Warp Gate", 45, 95);

    add_edge(0, 0, 10, 4.0f, Realm::Forest, kBankMain, 0);          // Aboda -> Jct1 (always unlocked)
    add_edge(1, 10, 1, 3.0f, Realm::Forest, kBankMain, 0);          // Jct1 -> Castle
    add_edge(2, 10, 6, 3.5f, Realm::Forest, kBankFlags0, 1u << 0);  // Jct1 -> Rabbitland (unlockable)
    add_edge(3, 1, 2, 3.0f, Realm::Forest, kBankMain, 0);           // Castle -> Tower
    add_edge(4, 2, 11, 3.5f, Realm::Forest, kBankMain, 1u << 0);    // Tower -> Jct2 (Forest Glyph)
    add_edge(5, 11, 3, 2.5f, Realm::Forest, kBankMain, 1u << 0);    // Jct2 -> Whittleton
    add_edge(6, 11, 4, 3.0f, Realm::Forest, kBankMain, 1u << 1);    // Jct2 -> Sanctuary
    add_edge(7, 4, 5, 3.0f, Realm::Forest, kBankMain, 1u << 1);     // Sanctuary -> Temple
    add_edge(8, 3, 5, 4.5f, Realm::Forest, kBankFlags0, 1u << 1);   // Alternate loop: Whittleton -> Temple
    add_edge(9, 1, 19, 5.0f, Realm::Forest, kBankFlags0, 1u << 2);  // Castle -> Forest Warp

    make_y_junction(g, 10, 0, 1, 2);
    make_y_junction(g, 11, 4, 6, 5);

    // ---- Realm 1: Snow Realm (IDs 100..199) ----
    add_node(100, NodeKind::Station, Realm::Snow, "Anouki Village", 70, 120);
    add_node(101, NodeKind::Station, Realm::Snow, "Snow Sanctuary", 128, 70);
    add_node(102, NodeKind::Station, Realm::Snow, "Snow Temple", 190, 50);
    add_node(103, NodeKind::Station, Realm::Snow, "Wellspring Station", 170, 145);
    add_node(110, NodeKind::Junction, Realm::Snow, "Snow Main Jct", 120, 110);
    add_node(119, NodeKind::WarpGate, Realm::Snow, "Snow Warp Gate", 45, 70);

    add_edge(100, 100, 110, 3.5f, Realm::Snow, kBankMain, 1u << 2);
    add_edge(101, 110, 101, 3.0f, Realm::Snow, kBankMain, 1u << 2);
    add_edge(102, 101, 102, 3.5f, Realm::Snow, kBankMain, 1u << 3);
    add_edge(103, 110, 103, 4.0f, Realm::Snow, kBankFlags0, 1u << 3);
    add_edge(104, 100, 119, 4.5f, Realm::Snow, kBankFlags0, 1u << 4);
    add_edge(105, 19, 119, 1.0f, Realm::Snow, kBankFlags0, 1u << 4, true);  // Warp link Forest <-> Snow

    make_y_junction(g, 110, 100, 101, 103);

    // ---- Realm 2: Ocean Realm (IDs 200..299) ----
    add_node(200, NodeKind::Station, Realm::Ocean, "Papuchia Village", 75, 130);
    add_node(201, NodeKind::Station, Realm::Ocean, "Ocean Sanctuary", 150, 95);
    add_node(202, NodeKind::Station, Realm::Ocean, "Ocean Temple", 210, 110);
    add_node(203, NodeKind::Station, Realm::Ocean, "Pirate Hideout", 180, 155);
    add_node(210, NodeKind::Junction, Realm::Ocean, "Ocean Fork Jct", 130, 125);
    add_node(219, NodeKind::WarpGate, Realm::Ocean, "Ocean Warp Gate", 215, 55);

    add_edge(200, 200, 210, 4.0f, Realm::Ocean, kBankMain, 1u << 4);
    add_edge(201, 210, 201, 3.0f, Realm::Ocean, kBankMain, 1u << 4);
    add_edge(202, 201, 202, 3.5f, Realm::Ocean, kBankMain, 1u << 5);
    add_edge(203, 210, 203, 4.0f, Realm::Ocean, kBankFlags0, 1u << 5);
    add_edge(204, 201, 219, 4.0f, Realm::Ocean, kBankFlags0, 1u << 6);

    make_y_junction(g, 210, 200, 201, 203);

    // ---- Realm 3: Fire Realm (IDs 300..399) ----
    add_node(300, NodeKind::Station, Realm::Fire, "Goron Village", 75, 135);
    add_node(301, NodeKind::Station, Realm::Fire, "Fire Sanctuary", 135, 85);
    add_node(302, NodeKind::Station, Realm::Fire, "Fire Temple", 205, 65);
    add_node(303, NodeKind::Station, Realm::Fire, "Goron Target Range", 185, 145);
    add_node(310, NodeKind::Junction, Realm::Fire, "Caldera Jct", 130, 120);

    add_edge(300, 300, 310, 3.5f, Realm::Fire, kBankMain, 1u << 6);
    add_edge(301, 310, 301, 3.0f, Realm::Fire, kBankMain, 1u << 6);
    add_edge(302, 301, 302, 3.5f, Realm::Fire, kBankMain, 1u << 7);
    add_edge(303, 310, 303, 4.0f, Realm::Fire, kBankFlags0, 1u << 7);

    make_y_junction(g, 310, 300, 301, 303);

    // ---- Realm 4: Dark Realm (IDs 400..499) ----
    add_node(400, NodeKind::Station, Realm::Dark, "Dark Realm Entry", 65, 125);
    add_node(401, NodeKind::Station, Realm::Dark, "Demon Train Altar", 195, 70);
    add_node(410, NodeKind::Junction, Realm::Dark, "Dark Loop Jct", 128, 100);
    add_node(402, NodeKind::Station, Realm::Dark, "Dark Shrine", 150, 150);

    add_edge(400, 400, 410, 4.0f, Realm::Dark, kBankMain, 1u << 8);
    add_edge(401, 410, 401, 4.5f, Realm::Dark, kBankMain, 1u << 8);
    add_edge(402, 410, 402, 3.5f, Realm::Dark, kBankMain, 1u << 8);
    add_edge(403, 402, 401, 5.0f, Realm::Dark, kBankMain, 1u << 8);

    make_y_junction(g, 410, 400, 401, 402);

    return g;
}

}  // namespace

const TrackGraph& world_graph() {
    static const TrackGraph kGraph = build_world_graph();
    return kGraph;
}

// ---- RailMapPicker -----------------------------------------------------------------------------------------------

void RailMapPicker::open(const TrackGraph& graph, const TrackUnlockMask& unlocked, Realm realm, int current_station) {
    open_ = true;
    draw_mode_ = false;
    pointer_active_ = false;
    dragged_ = false;
    stations_ = unlocked_stations(graph, unlocked, realm);
    cursor_ = 0;
    if (current_station >= 0) {
        for (size_t i = 0; i < stations_.size(); ++i) {
            if (stations_[i] == current_station) {
                cursor_ = int(i);
                break;
            }
        }
    }
}

void RailMapPicker::close() {
    open_ = false;
    pointer_active_ = false;
    dragged_ = false;
}

int RailMapPicker::selected_station() const {
    if (!open_ || stations_.empty()) return -1;
    const int idx = std::clamp(cursor_, 0, int(stations_.size()) - 1);
    return stations_[size_t(idx)];
}

void RailMapPicker::move(int dir) {
    if (!open_ || draw_mode_ || stations_.empty() || dir == 0) return;
    const int n = int(stations_.size());
    cursor_ = (cursor_ + (dir > 0 ? 1 : -1) + n) % n;
}

int RailMapPicker::confirm() {
    if (!open_ || draw_mode_ || stations_.empty()) return -1;
    return selected_station();
}

int RailMapPicker::hit_test(const TrackGraph& graph, int x, int y) const {
    int best_id = -1;
    int best_d2 = kHitRadiusPx * kHitRadiusPx;
    for (int sid : stations_) {
        const Node* n = graph.find_node(sid);
        if (!n) continue;
        const int dx = x - n->map_x;
        const int dy = y - n->map_y;
        const int d2 = dx * dx + dy * dy;
        if (d2 <= best_d2) {
            best_d2 = d2;
            best_id = sid;
        }
    }
    return best_id;
}

void RailMapPicker::pointer_down(int x, int y) {
    if (!open_) return;
    pointer_active_ = true;
    dragged_ = false;
    down_x_ = x;
    down_y_ = y;
}

void RailMapPicker::pointer_move(int x, int y) {
    if (!open_ || !pointer_active_) return;
    const int dx = x - down_x_;
    const int dy = y - down_y_;
    if (dx * dx + dy * dy >= kDragThresholdPx * kDragThresholdPx) {
        dragged_ = true;
        draw_mode_ = true;  // dragging falls back to freehand route drawing
    }
}

int RailMapPicker::pointer_up(const TrackGraph& graph, int x, int y) {
    if (!open_ || !pointer_active_) return -1;
    pointer_active_ = false;
    if (dragged_ || draw_mode_) return -1;
    const int hit = hit_test(graph, x, y);
    if (hit >= 0) {
        for (size_t i = 0; i < stations_.size(); ++i) {
            if (stations_[i] == hit) {
                cursor_ = int(i);
                break;
            }
        }
    }
    return hit;
}

}  // namespace st::track
