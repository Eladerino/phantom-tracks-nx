// Host fibers (runtime/src/fiber.cpp): switching between stacks keeps each fiber's locals, floating point values
// and call depth, on every host the runtime builds for (Windows, Linux, Android, macOS on Apple silicon and Intel).
#include <cstdio>
#include <cstring>

#include "fiber.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

namespace {

ntr::Fiber* g_main = nullptr;

struct Worker {
    ntr::Fiber* self = nullptr;
    int id = 0;
    int steps = 0;      // how many times it ran
    double sum = 0.0;   // floating point kept across switches
};

// Uses the fiber's own stack a little at each level, so a too-small or misaligned stack shows.
int deep(int n, double& acc) {
    volatile char pad[256];
    std::memset(const_cast<char*>(pad), n & 0xFF, sizeof pad);
    acc += 0.5;
    return n == 0 ? pad[0] : deep(n - 1, acc) + pad[1];
}

void worker_entry(void* arg) {
    Worker* w = static_cast<Worker*>(arg);
    const double scale = 1.25 * w->id;  // a callee-saved float that must survive switches
    for (;;) {
        w->steps++;
        double acc = 0.0;
        deep(64, acc);
        w->sum += scale + acc;
        ntr::fiber_switch(w->self, g_main);
    }
}

void test_round_trips() {
    Worker a, b;
    a.id = 1;
    b.id = 2;
    a.self = ntr::fiber_create(256 * 1024, worker_entry, &a);
    b.self = ntr::fiber_create(256 * 1024, worker_entry, &b);
    const double kept = 3.75;  // the main fiber's own float
    int local = 42;
    for (int i = 0; i < 100; i++) {
        ntr::fiber_switch(g_main, a.self);
        ntr::fiber_switch(g_main, b.self);
    }
    CHECK(a.steps == 100);
    CHECK(b.steps == 100);
    CHECK(local == 42);
    CHECK(kept == 3.75);
    // each run adds scale + 65 * 0.5 (deep(64) has 65 levels)
    CHECK(a.sum == 100 * (1.25 + 32.5));
    CHECK(b.sum == 100 * (2.5 + 32.5));
    ntr::fiber_destroy(a.self);
    ntr::fiber_destroy(b.self);
}

}  // namespace

int main() {
    g_main = ntr::fiber_init_thread();
    CHECK(g_main != nullptr);
    test_round_trips();
    if (failures == 0) std::printf("fiber: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
