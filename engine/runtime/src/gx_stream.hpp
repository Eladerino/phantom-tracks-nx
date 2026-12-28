// GX command streams: everything the game sends the 3D geometry engine for one scene (up to a flush). They are
// recorded to interpolate the game's 30 Hz 3D to 60 Hz (docs/ARCHITECTURE.md §5.3): on a frame where a new scene
// arrives, the scene is replayed through melonDS's geometry engine with its matrices blended towards the previous
// scene, and that polygon list is rendered instead; the next frame (which would repeat the scene) shows the real one.
#pragma once

#include <array>
#include <cstdint>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "GPU3D.h"
#include "gx_match.hpp"

namespace ntr::gx {

struct Recording {
    std::vector<Entry> entries;    // up to and including the flush (0x50)
    std::vector<uint8_t> start;    // the geometry engine's state when its first command ran (see save_state)
};

struct Scene {
    // (shared with the thread that blends it; not changed any more once the scene is complete)
    std::shared_ptr<Recording> rec = std::make_shared<Recording>();
    const std::vector<Entry>& entries() const { return rec->entries; }
    const std::vector<uint8_t>& start() const { return rec->start; }
    uint32_t num_vertices = 0, num_polygons = 0;  // what it built
    uint64_t vblank = 0;           // the VBlank that swapped it in
    uint64_t serial = 0;           // one more than the scene before
    bool swap = false;             // engine A (the 3D) was on the top screen then (POWCNT1 bit 15)
    bool capture = false;          // a display capture ran since the scene before (3D on both screens, effects)
    int fade = 0;                  // how far the 3D's screen was faded to black or white then, 0..16 (fade_of)
};

// Blends and replays a scene on a thread of its own, from the moment its last command ran: the console goes on to the
// VBlank that swaps the scene in and the line its 3D is drawn at meanwhile. The replay runs in one of two geometry
// engines of its own, so the console's is neither read nor written; the polygon list made points into that engine, and
// stays until the second start() after.
class Worker {
public:
    explicit Worker(melonDS::GPU3D& gpu3d) : g_(gpu3d) {}
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    struct Result {
        bool ok = false;       // there is a list to show
        bool ran = false;      // (false: the scene cannot be replayed apart, e.g. half of it is from a save state)
        Blend blend;
        const std::array<melonDS::Polygon*, 2048>* list = nullptr;
        uint32_t count = 0;
        double ms = 0;         // the thread's work
        double waited_ms = 0;  // what finish() took
    };

    // Starts on `scene` blended num/den of the way from `prev`. Finishes what it was doing first.
    void start(std::shared_ptr<const Recording> prev, std::shared_ptr<const Recording> scene, int num, int den);
    // Whether start() was last called for this scene and blend.
    bool has(const Scene& scene, int num, int den) const { return scene_ == scene.rec && num_ == num && den_ == den; }
    // Waits for it (or does it here, when the thread has not got to it yet).
    const Result& finish();

private:
    enum class State { Idle, Queued, Running };
    void run();
    void work();

    melonDS::GPU3D& g_;
    std::unique_ptr<melonDS::GPU3D> engines_[2];
    int engine_ = 0;
    std::shared_ptr<const Recording> prev_, scene_;
    int num_ = 0, den_ = 0;
    Result result_;

    std::thread thread_;
    std::mutex mutex_;  // state_, quit_
    std::condition_variable cv_;
    State state_ = State::Idle;
    bool quit_ = false;
};
// How far engine A's screen (the 3D's) is faded to black or white, 0..16 (gx_stream.cpp).
int fade_of(const melonDS::GPU& gpu);

class Streams {
public:
    explicit Streams(melonDS::GPU3D& gpu3d);
    ~Streams();
    Streams(const Streams&) = delete;
    Streams& operator=(const Streams&) = delete;

    bool probe = false;        // --gx-probe: log how well consecutive scenes match
    bool check = false;        // --gx-check: replay every scene unchanged and compare the polygon lists
    bool interpolate = false;  // show a blended scene on frames where a new one arrives
    bool fill = true;          // with interpolate: blend every frame of a 3-4 frame step too (20 Hz scenes at 60)
    bool display_rate = false; // keep the last three scenes for render_between()
    bool worker = true;        // with interpolate: blend on a thread of its own
    // Smooth cuts: when the camera jumps to another shot of the same place, the view goes from the old shot to the
    // game's camera over kCutFrames frames instead of cutting. Not across a fade to somewhere else or two-screen 3D.
    bool smooth_cuts = false;
    static constexpr int kCutFrames = 42;  // 0.7 s
    static constexpr int kCutFade = 8;     // a cut with the screen this far faded (of 16) stays a cut
    uint64_t dump_at_vblank = 0;  // debugging: write the first scene swapped in at or after this VBlank to a file

    // 3D at the display's refresh rate, between emulated frames. A displayed frame `x` (0 to 1) of an emulated frame
    // after the end of the current one shows the scene the game-frame clock (Pacer) gives for that moment: about a
    // scene and a half behind the latest, on an even pace however long the game held each scene. Between the latest
    // two scenes (A and B) that is A and B blended; further back, the one before A and A. Makes that the render list,
    // calls `render`, and puts the real render list back. Returns what `render` returned, or 0 when the latest scene
    // as the emulated frame shows it is right (no steady stream of scenes yet, a cut, a long gap).
    uint32_t render_between(double x, const std::function<uint32_t()>& render);

    // After a save state is loaded: forgets the scenes kept so far (they are of the time before the load), and a
    // blended render list waiting to be swapped back for the real one (the load replaced both), so the first frames
    // after a load show the loaded scene and are never blended with one from before it.
    void reset();

    // Before the console's state is saved or loaded: the render list is the real scene's, in the console's own memory.
    void settle();

    // Logs the statistics every 60 frames (the blending's alone: every 600).
    void report(uint64_t frame);

private:
    static void command_hook(void* self, uint8_t op, uint32_t param);
    static void vblank_hook(void* self, bool flushed);
    void on_command(uint8_t op, uint32_t param);
    void on_vblank(bool flushed);
    static void render_hook(void* self);
    void before_render();

    void add_probe(const Scene& prev, const Scene& scene);
    void dump(const Scene& prev, const Scene& scene);
    void check_replay(const Scene& scene);
    void interpolate_scene(const Scene& prev, const Scene& scene);
    static bool blendable(const Scene& a, const Scene& b);
    // Runs `entries` from `scene`'s start state through the geometry engine and makes the result the render list,
    // keeping the rest of the engine's state as it was. `real` is the scene in the render list (`scene`, or a later one
    // when an older scene is replayed). restore_real() brings back the real render list.
    void replay(const Scene& scene, const std::vector<Entry>& entries, const Scene& real);
    // Whether scenes a and b (one after the other) can be blended for render_between().
    bool pair_ok(const Scene& a, bool have_a, const Scene& b) const;
    // Renders `a` blended towards `b` by t (0 to 1) with `render`, the real render list being `real`. 0 when it cannot.
    uint32_t render_pair(const Scene& a, const Scene& b, double t, const Scene& real,
                         const std::function<uint32_t()>& render);
    void restore_real();
    std::vector<Entry> viewed(const std::vector<Entry>& e);  // `e` with an active smooth-cut transition applied
    void check_cut(const Scene& prev, const Scene& scene);   // at a new scene: start a smooth-cut transition?
    double cut_progress() const;                             // 0 to 1 of the transition at the frame being drawn

    melonDS::GPU3D& g_;
    // prev_: the latest scene (B); with display_rate, older_ the one before it (A) and oldest_ the one before that (Z).
    Scene current_, prev_, older_, oldest_;
    std::vector<Scene> done_;
    bool have_prev_ = false, prev_flushed_ = false, have_older_ = false, have_oldest_ = false;
    uint64_t serial_ = 0;  // scenes so far
    Pacer pacer_;          // when to show which scene (display_rate)
    bool capture_seen_ = false;  // a display capture ran since the last scene arrived
    uint64_t vblanks_ = 0;

    // Saved around a replay: the engine state, and the real scene's part of vertex and polygon RAM.
    std::vector<uint8_t> post_;
    std::vector<melonDS::Vertex> real_vertices_;
    std::vector<melonDS::Polygon> real_polygons_;
    std::array<melonDS::Polygon*, 2048> real_list_{};
    uint32_t real_count_ = 0, real_bank_ = 0;
    int real_iris_[2] = {0, 0};  // (FfccIris of the emulated frame, while a replayed scene has its own)
    // And, when an older scene is replayed (it builds in the other bank, where the game is building its next scene),
    // the part of that bank in use.
    std::vector<melonDS::Vertex> build_vertices_;
    std::vector<melonDS::Polygon> build_polygons_;
    uint32_t build_bank_ = 0;
    bool restore_pending_ = false;
    std::unique_ptr<Worker> worker_;
    bool install_pending_ = false;  // the worker's scene goes in before the next 3D is drawn
    struct Cut {
        bool on = false;
        bool look = false;   // aimed at what the cameras look at (camera_look_between), else turned about a point
        uint64_t start = 0;  // the VBlank it began
        Camera from;         // the shot it leaves
        double from_depth = 0, to_depth = 0;
        Camera last;         // the camera it showed last (where a transition that starts during one begins)
        double last_depth = 0;
    } cut_;
    double between_x_ = 0;  // (render_between: x of the frame being drawn)
    std::vector<std::vector<Entry>> later_blends_;  // fill: remaining sub-frames of a 20 Hz step
    Pairs pairs_;  // cached chunk alignment across consecutive scenes and sub-frames (this thread's blends only)

    // Statistics since the last report.
    std::string pattern_;
    int scenes_ = 0, identical_ = 0;
    uint64_t entries_ = 0, matrix_params_ = 0, vertex_params_ = 0;
    uint64_t same_matrix_ = 0, same_vertex_ = 0;                    // params in identical-opcode pairs
    uint64_t diff_matrix_ = 0, diff_vertex_ = 0, diff_other_ = 0;  // of which changed
    uint64_t diff_projection_ = 0;                                  // of which in the projection matrix
    uint64_t chunk_entries_ = 0, chunk_matched_ = 0;                // in the other pairs
    int checked_ = 0, check_failed_ = 0;
    int interpolated_ = 0, not_interpolated_ = 0, cuts_ = 0, snapped_ = 0, held_ = 0;
    double replay_ms_ = 0, waited_ms_ = 0, waited_worst_ = 0;
    int threaded_ = 0;
};

}  // namespace ntr::gx
