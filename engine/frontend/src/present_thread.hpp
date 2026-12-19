// The presenter thread (Switch; settings present_thread=1, both games): the frame's GL half and the wait for deko3d's
// picture run on a thread of their own, while the game thread emulates the next frame. One frame in flight: gate()
// waits for the last one before the next is prepared, so the two halves never overlap and no frame is dropped.
//
// Prep: what the game thread hands the render half (the frontend's PreparedDraw): every game state it reads, copied.
// Every method but the thread's own loop is called on the game thread.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <mutex>
#include <optional>
#include <utility>

#include <SDL3/SDL.h>

#include "gl_present.hpp"
#include "ntr/runtime.hpp"

namespace ntr {

template <class Prep>
class PresentThread {
public:
    // `render`: the GL half; false when the display was lost. `menu_open`: for the log's menu figures.
    using Render = std::function<bool(const Frame&, const Prep&, bool count)>;

    bool started() const { return started_; }

    // Before a frame is prepared. `wanted`: the setting, as it is now.
    void begin_frame(bool wanted) {
        if (!started_) return;
        if (lost_.load()) {
            stop();
            failed_ = true;  // (inline for the rest of the run)
            lost_ = false;
        } else if (!wanted) {
            stop();  // (the setting flipped off: the in-flight frame finished on the presenter)
        } else {
            gate();
        }
    }

    // Hands one prepared frame over; false when there is no presenter (the caller then draws it itself).
    bool present(GlPresenter* gl, Runtime* rt, const Render& render, const Frame& frame, const Prep& prep, bool count) {
        if (!gl || failed_) return false;
        if (!started_ && !start(gl, rt, render)) {
            failed_ = true;
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            job_ = Job{frame, prep, count};
            entered_++;
        }
        cv_.notify_all();
        if (entered_ % kLogFrames == 0) log_window();
        return true;
    }

    // Waits until everything handed over is drawn (a renderer change: the old renderer's pictures go with it).
    void drain() {
        if (!started_) return;
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [&] { return !job_.has_value() && !busy_; });
        collect_locked();
    }

    // Drains, joins the thread (it lets the GL context go on its way out) and takes the context back on the calling
    // thread. A no-op when the presenter is not running; the next present() starts it again.
    void stop() {
        if (!started_) return;
        drain();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        cv_.notify_all();
        SDL_WaitThread(thread_, nullptr);
        thread_ = nullptr;
        started_ = false;
        gl_->acquire();
    }

private:
    static constexpr uint64_t kLogFrames = 300;

    // What the presenter did over the last frames (ms a frame): where a frame it holds up spends its time.
    struct Window {
        double gate = 0, fence = 0, render = 0, render_worst = 0, acquire = 0, upload = 0, swap = 0;
        int draws_most = 0;
        uint64_t n = 0, draws = 0, gates = 0, menu = 0, slow = 0;  // (slow: over the DS's 16.7 ms)
    };

    void log_window() {
        const Window& w = window_;
        const double k = w.n ? 1.0 / double(w.n) : 0.0;
        std::fprintf(stderr,
                     "present-thread: frames %llu-%llu: gate wait %.2f (%llu frames) | fence %.2f render %.2f (worst %.1f, "
                     "%llu over 16.7) = buffer wait %.2f upload %.2f draw %.2f swap %.2f | draws %.0f (most %d) | menu open "
                     "%llu\n",
                     (unsigned long long)(entered_ - kLogFrames + 1), (unsigned long long)entered_, w.gate * k,
                     (unsigned long long)w.gates, w.fence * k, w.render * k, w.render_worst, (unsigned long long)w.slow,
                     w.acquire * k, w.upload * k, (w.render - w.acquire - w.upload - w.swap) * k, w.swap * k,
                     double(w.draws) * k, w.draws_most, (unsigned long long)w.menu);
        window_ = {};
    }

    struct Job {
        Frame frame;
        Prep prep;
        bool count = true;
    };

    static int SDLCALL entry(void* p) {
        static_cast<PresentThread*>(p)->run();
        return 0;
    }

    // Takes the GL context once, for its whole life, then renders one handed frame at a time until stopped with the
    // mailbox drained.
    void run() {
        const bool ok = gl_->acquire();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            acquire_ok_ = ok;
            acquire_done_ = true;
        }
        cv_.notify_all();
        if (!ok) return;
        using clock = std::chrono::steady_clock;
        const auto ms = [](clock::time_point a, clock::time_point b) {
            return std::chrono::duration<double, std::milli>(b - a).count();
        };
        for (;;) {
            std::optional<Job> job;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [&] { return stop_ || job_.has_value(); });
                if (!job_.has_value()) break;  // (stopped, with the mailbox drained)
                job = std::move(job_);
                job_.reset();
                busy_ = true;
            }
            const auto t0 = clock::now();
            // (This frame's pixels are complete and cache-flushed before they are read. fb_slot < 0: nothing to wait.)
            if (job->frame.fb_slot >= 0 && rt_) rt_->wait_frame_fence(job->frame.fb_slot);
            const auto t1 = clock::now();
            if (!render_(job->frame, job->prep, job->count)) lost_ = true;
            const auto t2 = clock::now();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                result_.render = ms(t1, t2), result_.fence = ms(t0, t1);
                result_.acquire = gl_->last_acquire_ms(), result_.upload = gl_->last_upload_ms();
                result_.swap = gl_->last_swap_ms(), result_.draws = uint64_t(gl_->last_draws());
                result_.menu = job->prep.menu_open;
                result_ready_ = true;
                busy_ = false;
            }
            cv_.notify_all();
        }
        gl_->release();
    }

    bool start(GlPresenter* gl, Runtime* rt, const Render& render) {
        gl_ = gl, rt_ = rt, render_ = render;
        gl_->release();  // (the game thread hands the context over for the presenter's lifetime)
        stop_ = acquire_done_ = acquire_ok_ = false;
        const SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, reinterpret_cast<void*>(&entry));
        SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, "presenter");
        SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 4 * 1024 * 1024);
        SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, this);
        thread_ = SDL_CreateThreadWithProperties(props);
        SDL_DestroyProperties(props);
        if (!thread_) {
            std::fprintf(stderr, "present-thread: could not create the presenter thread (%s); presenting on the game thread\n",
                         SDL_GetError());
            gl_->acquire();
            return false;
        }
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [&] { return acquire_done_; });
        }
        if (!acquire_ok_) {  // (the thread has ended)
            SDL_WaitThread(thread_, nullptr);
            thread_ = nullptr;
            std::fprintf(stderr, "present-thread: the presenter could not take the GL context; presenting on the game thread\n");
            gl_->acquire();
            return false;
        }
        started_ = true;
        std::fprintf(stderr, "present-thread: on (one frame in flight; the deko fence wait is on the presenter thread)\n");
        return true;
    }

    // Waits for the last frame's render to finish. The preparing half writes members the render half reads, so only
    // the game's own frame runs beside the render; the deko3d staging slot is not reused before it is read either.
    void gate() {
        std::unique_lock<std::mutex> lock(mutex_);
        if (job_.has_value() || busy_) {
            const auto w0 = std::chrono::steady_clock::now();
            cv_.wait(lock, [&] { return !job_.has_value() && !busy_; });
            window_.gate += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - w0).count();
            window_.gates++;
        }
        collect_locked();
    }

    // (mutex_ held) The last finished job's times, into the counters the log prints (game thread only).
    void collect_locked() {
        if (!result_ready_) return;
        result_ready_ = false;
        Window& w = window_;
        const Window& f = result_;
        w.n++;
        w.fence += f.fence, w.render += f.render, w.acquire += f.acquire, w.upload += f.upload, w.swap += f.swap;
        w.render_worst = std::max(w.render_worst, f.render);
        w.draws += f.draws, w.draws_most = std::max(w.draws_most, int(f.draws));
        w.menu += f.menu, w.slow += f.render > 16.7;
    }

    GlPresenter* gl_ = nullptr;
    Runtime* rt_ = nullptr;
    Render render_;
    SDL_Thread* thread_ = nullptr;
    bool started_ = false;
    bool failed_ = false;  // (could not start, or lost the display: inline for the rest of the run)
    std::atomic<bool> lost_{false};

    std::mutex mutex_;  // the fields below
    std::condition_variable cv_;
    bool stop_ = false, acquire_done_ = false, acquire_ok_ = false;
    std::optional<Job> job_;
    bool busy_ = false;
    bool result_ready_ = false;
    Window result_;  // (the last finished frame)

    uint64_t entered_ = 0;  // (game thread only, as the window)
    Window window_;
};

}  // namespace ntr
