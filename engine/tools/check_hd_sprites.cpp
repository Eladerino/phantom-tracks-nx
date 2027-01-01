// Checks the HD pictures' sprite shader (third_party/ffcc_hd_sprite.glsl) on a real GL driver, with made-up sprites: no
// ROM, no game and no window. It draws them with the very shaders the renderer uses and compares the pixels:
//   - the option off is the DS's sprites as they were, at every scale, turned and flipped ones too;
//   - on, at the DS's own resolution, nothing changes;
//   - on, at 4x, a solid sprite is what xbr_scale() in third_party/texfilter makes of it on the CPU;
//   - a see-through texel's hidden colour and the sprites beside one in the atlas never show;
//   - a window's shape and a mosaic sprite stay as they were, and every drawn pixel is solid or not there.
// It can also write what it drew as a picture, off and on beside each other.
//
// Linux with Mesa (EGL without a display); not part of any build. From a build directory of the game:
//   g++ -std=c++20 -O1 -I engine/third_party/texfilter engine/tools/check_hd_sprites.cpp <build>/.../libntr_texfilter.a
//       -lEGL -lGL -o check_hd_sprites
//   ./check_hd_sprites gl <build>/third_party/melonds_patched/OpenGL_shaders [picture.ppm]
//   ./check_hd_sprites es <build with NTR_GLES_SHADERS>/third_party/melonds_gles/OpenGL_shaders
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "texfilter.h"

namespace {

int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) std::printf("FAILED: %s\n", what), failures++;
}

struct Oam {
    int32_t pos[2], flip[2], size[2], bound[2];
    uint32_t mode, type, pal, tile, stride, rot, prio, mosaic;
};
struct Config {
    uint32_t mask, pad[3];
    int32_t rotscale[32][4];
    Oam oam[128];
};
static_assert(sizeof(Oam) == 64 && sizeof(Config) == 16 + 512 + 128 * 64);

struct Sprite {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // 0xAARRGGBB, alpha 0 or 255
    uint32_t& at(int x, int y) { return px[size_t(y * w + x)]; }
};

std::string read(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream o;
    o << f.rdbuf();
    if (!f) std::printf("cannot read %s\n", path.c_str()), std::exit(2);
    return o.str();
}

unsigned program(const std::string& dir) {
    const unsigned p = glCreateProgram();
    for (const auto& [name, kind] : {std::pair<const char*, unsigned>{"2DSpriteVS", GL_VERTEX_SHADER}, {"2DSpriteFS", GL_FRAGMENT_SHADER}}) {
        const std::string src = read(dir + "/" + name + ".glsl");
        const char* text = src.c_str();
        const unsigned s = glCreateShader(kind);
        glShaderSource(s, 1, &text, nullptr);
        glCompileShader(s);
        int ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        char log[4096] = "";
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        if (log[0]) std::printf("%s: %s\n", name, log);
        if (!ok) std::exit(1);
        glAttachShader(p, s);
    }
    glBindAttribLocation(p, 0, "vPosition");
    glBindAttribLocation(p, 1, "vTexcoord");
    glBindAttribLocation(p, 2, "vSpriteIndex");
    if (!std::strstr(reinterpret_cast<const char*>(glGetString(GL_VERSION)), "ES")) {
        using Bind = void (*)(unsigned, unsigned, const char*);
        const auto bind = reinterpret_cast<Bind>(eglGetProcAddress("glBindFragDataLocation"));
        bind(p, 0, "oColor");
        bind(p, 1, "oFlags");
    }
    glLinkProgram(p);
    int ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    char log[4096] = "";
    glGetProgramInfoLog(p, sizeof log, nullptr, log);
    if (!ok) std::printf("link: %s\n", log), std::exit(1);
    return p;
}

// The renderer's sprite pass (GPU2D_OpenGL.cpp: PrerenderSprites' atlas, DoRenderSprites), for up to 128 sprites.
struct Pass {
    unsigned prog = 0, atlas = 0, ubo = 0, lines = 0, vao = 0, vbo = 0, fb = 0, out = 0, depth = 0, cap[2] = {};
    Config cfg{};
    int n = 0;
    std::vector<uint32_t> store = std::vector<uint32_t>(1024 * 512, 0xFF00FFFFu);  // (what was there before: seen if read)
    double ms = 0;

    void init(const std::string& dir) {
        prog = program(dir);
        glGenTextures(1, &atlas);
        glBindTexture(GL_TEXTURE_2D, atlas);
        for (const unsigned k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_NEAREST);
        glGenTextures(2, cap);
        for (const unsigned c : cap) {
            glBindTexture(GL_TEXTURE_2D_ARRAY, c);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 4, 4, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            for (const unsigned k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D_ARRAY, k, GL_NEAREST);
        }
        glGenBuffers(1, &ubo);
        glGenBuffers(1, &lines);
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        for (unsigned i = 0; i < 3; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribIPointer(i, i < 2 ? 2 : 1, GL_SHORT, 10, reinterpret_cast<void*>(size_t(i) * 4));
        }
        glGenFramebuffers(1, &fb);
        glGenTextures(1, &out);
        glGenTextures(1, &depth);
    }
    Oam& add(const Sprite& s, int x, int y) {
        for (int j = 0; j < s.h; j++)
            for (int i = 0; i < s.w; i++) {
                const uint32_t c = s.px[size_t(j * s.w + i)];
                store[size_t(((n >> 4) * 64 + j) * 1024 + (n & 15) * 64 + i)] =
                    (c & 0xFF00FF00u) | ((c >> 16) & 255) | ((c & 255) << 16);
            }
        Oam& o = cfg.oam[n++];
        o = {{x, y}, {0, 0}, {s.w, s.h}, {s.w, s.h}, 0, 0, 0, 0, 0, uint32_t(-1), 0, 0};
        return o;
    }
    // The colours drawn, 256 x 192 at `scale` (0xAARRGGBB, 0 where nothing is).
    std::vector<uint32_t> draw(int scale, bool hd, std::vector<uint32_t>* flags = nullptr) {
        const int w = 256 * scale, h = 192 * scale;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, out);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, w, h, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, out, 0, 0);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, out, 0, 1);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
        const unsigned at[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, at);
        check(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "framebuffer");
        glViewport(0, 0, w, h);
        glBindTexture(GL_TEXTURE_2D, atlas);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1024, 512, 0, GL_RGBA, GL_UNSIGNED_BYTE, store.data());
        for (int i = 0; i < 2; i++) glActiveTexture(GL_TEXTURE1 + unsigned(i)), glBindTexture(GL_TEXTURE_2D_ARRAY, cap[i]);
        glUseProgram(prog);
        const auto u = [&](const char* name) { return glGetUniformLocation(prog, name); };
        glUniform1i(u("SpriteTex"), 0);
        glUniform1i(u("Capture128Tex"), 1);
        glUniform1i(u("Capture256Tex"), 2);
        glUniform1i(u("uRenderTransparent"), 0);
        glUniform1i(u("uExtra"), 0);
        check(u("uHdSprites") >= 0, "the shader has the option");
        glUniform1i(u("uHdSprites"), hd);
        std::vector<float> hud(512, 0.0f);
        for (size_t i = 3; i < 512; i += 4) hud[i] = 1;
        glUniform4fv(u("uHud"), 128, hud.data());
        glUniformBlockBinding(prog, glGetUniformBlockIndex(prog, "ubSpriteConfig"), 1);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo);
        glBufferData(GL_UNIFORM_BUFFER, sizeof cfg, &cfg, GL_STREAM_DRAW);
        glBindBufferBase(GL_UNIFORM_BUFFER, 1, ubo);
        const unsigned lb = glGetUniformBlockIndex(prog, "ubSpriteScanlineConfig");
        int32_t line[192];
        for (int i = 0; i < 192; i++) line[i] = i;
        glBindBuffer(GL_UNIFORM_BUFFER, lines);
        glBufferData(GL_UNIFORM_BUFFER, sizeof line, line, GL_STREAM_DRAW);
        if (lb != GL_INVALID_INDEX) glUniformBlockBinding(prog, lb, 2), glBindBufferBase(GL_UNIFORM_BUFFER, 2, lines);
        std::vector<int16_t> v;
        for (int i = 0; i < n; i++) {
            const Oam& o = cfg.oam[i];
            const int x0 = o.pos[0], y0 = o.pos[1], x1 = x0 + o.bound[0], y1 = y0 + o.bound[1];
            for (const auto& q : {std::array{x0, y1, 0, 1}, {x1, y0, 1, 0}, {x1, y1, 1, 1}, {x0, y1, 0, 1}, {x0, y0, 0, 0}, {x1, y0, 1, 0}}) {
                for (const int k : q) v.push_back(int16_t(k));
                v.push_back(int16_t(i));
            }
        }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, long(v.size() * 2), v.data(), GL_STREAM_DRAW);
        glClearColor(0, 0, 0, 0);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glFinish();
        const auto t = std::chrono::steady_clock::now();
        glDrawArrays(GL_TRIANGLES, 0, int(v.size() / 5));
        glFinish();
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
        std::vector<uint32_t> px(size_t(w) * size_t(h));
        for (int l = 0; l < (flags ? 2 : 1); l++) {
            glReadBuffer(GL_COLOR_ATTACHMENT0 + unsigned(l));
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            for (uint32_t& c : px) c = (c & 0xFF00FF00u) | ((c >> 16) & 255) | ((c & 255) << 16);
            if (flags && l == 0) *flags = px;
        }
        if (flags) std::swap(*flags, px);
        check(glGetError() == GL_NO_ERROR, "no GL error");
        return px;
    }
};

// ---- made-up sprites ----
constexpr uint32_t kHidden = 0x00FF00FF;  // a see-through texel's colour: must never show

Sprite noise(std::mt19937& r, int w, int h, int colours, bool holes) {
    Sprite s{w, h, {}};
    std::vector<uint32_t> pal;
    for (int i = 0; i < colours; i++) pal.push_back(0xFF000000u | ((r() & 0xF8) << 16) | ((r() & 0xF8) << 8) | (r() & 0x78));
    for (int i = 0; i < w * h; i++) s.px.push_back(holes && r() % 3 == 0 ? kHidden : pal[r() % pal.size()]);
    return s;
}

// (a drawing by distances: inside(x, y) gives the palette's index, -1 see-through)
template <class F> Sprite drawn(int n, const std::vector<uint32_t>& pal, F inside) {
    Sprite s{n, n, std::vector<uint32_t>(size_t(n * n), kHidden)};
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (const int c = inside(x + 0.5 - n / 2.0, y + 0.5 - n / 2.0); c >= 0) s.at(x, y) = 0xFF000000u | pal[size_t(c)];
    return s;
}

std::vector<Sprite> shapes() {
    std::vector<Sprite> v;
    // a round place marker with a light in it
    v.push_back(drawn(16, {0x202028, 0xD03828, 0xF8C0A8}, [](double x, double y) {
        const double d = std::hypot(x, y);
        return d > 7 ? -1 : d > 5.4 ? 0 : std::hypot(x + 1.5, y + 1.5) < 2 ? 2 : 1;
    }));
    // a flag on a pole
    v.push_back(drawn(16, {0x302018, 0x2868C8, 0x88B8F0}, [](double x, double y) {
        if (x > -6 && x < -4 && y > -7 && y < 7) return 0;
        const double k = (x + 4) / 9;
        if (k < 0 || k > 1 || std::abs(y + 3) > 4 * (1 - k)) return -1;
        return std::abs(y + 3) > 4 * (1 - k) - 1 ? 0 : y < -3 ? 2 : 1;
    }));
    // a small engine from the side
    v.push_back(drawn(32, {0x181820, 0xC83020, 0xF0D060, 0x606878, 0xE88070}, [](double x, double y) {
        if (std::hypot(x + 7, y - 8) < 4.5 || std::hypot(x - 7, y - 8) < 4.5)
            return std::hypot(x + 7, y - 8) < 2 || std::hypot(x - 7, y - 8) < 2 ? 3 : 0;
        if (x > -13 && x < -3 && y > -10 && y < 6) return x < -12 || y < -9 || x > -4 ? 0 : x > -10 && x < -6 && y > -7 && y < -3 ? 2 : 1;
        if (std::abs(x - 4) < 9 && std::abs(y) < 5.5) return std::abs(y) > 4.5 || x > 12 ? 0 : y < -2 ? 4 : 1;
        if (x > 6 && x < 11 && y > -11 && y < -4) return x < 7 || x > 10 || y < -10 ? 0 : 3;
        return -1;
    }));
    // a bent throwing stick
    v.push_back(drawn(32, {0x282010, 0xE0A830, 0xF8E098, 0x3878B8}, [](double x, double y) {
        const double u = std::abs(x), t = y + 8 - u * 1.1;
        if (u > 13 || std::abs(t) > 3.6) return -1;
        return std::abs(t) > 2.5 || u > 12 ? 0 : u > 9 ? 3 : t < -0.6 ? 2 : 1;
    }));
    // a coiled cord
    v.push_back(drawn(32, {0x301808, 0x985028, 0xD89050}, [](double x, double y) {
        const double d = std::hypot(x, y), a = std::atan2(y, x), k = d - (3.2 + 1.35 * (a + 3.1416));
        const double b = k - std::round(k / 8.4) * 8.4;
        if (d > 14.5 || std::abs(b) > 2.3) return -1;
        return std::abs(b) > 1.4 ? 0 : b < 0 ? 2 : 1;
    }));
    // a heart
    v.push_back(drawn(16, {0x400810, 0xE02840, 0xF8A8B0}, [](double x, double y) {
        const double u = x / 6.6, w = -(y - 0.5) / 6.2, q = u * u + w * w - 0.9;
        const double f = q * q * q - u * u * w * w * w;
        return f > 0 ? -1 : f > -0.06 ? 0 : x < -1.5 && y < -2 ? 2 : 1;
    }));
    return v;
}

uint32_t texel(const Sprite& s, int x, int y) { return s.px[size_t(y * s.w + x)]; }

int apart(uint32_t a, uint32_t b) {
    int m = 0;
    for (int i = 0; i < 32; i += 8) m = std::max(m, std::abs(int((a >> i) & 255) - int((b >> i) & 255)));
    return m;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) return std::printf("check_hd_sprites gl|es <shader directory> [picture.ppm]\n"), 2;
    const bool es = !std::strcmp(argv[1], "es");
    const EGLDisplay dpy = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (!eglInitialize(dpy, nullptr, nullptr)) return std::printf("no EGL\n"), 2;
    eglBindAPI(es ? EGL_OPENGL_ES_API : EGL_OPENGL_API);
    const EGLint want[] = {EGL_SURFACE_TYPE, 0, EGL_RENDERABLE_TYPE, es ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_BIT, EGL_NONE};
    EGLConfig conf = nullptr;
    EGLint count = 0;
    eglChooseConfig(dpy, want, &conf, 1, &count);
    const EGLint ctx_want[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE};
    const EGLContext ctx = eglCreateContext(dpy, conf, EGL_NO_CONTEXT, ctx_want);
    if (!ctx || !eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) return std::printf("no context\n"), 2;
    std::printf("%s, %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    std::mt19937 rng(7);

    // 1. Off: each DS pixel a square of its own colour; flipped ones too; and on at 1x: the same as off.
    {
        Pass p;
        p.init(argv[2]);
        std::vector<Sprite> s;
        for (int i = 0; i < 12; i++) s.push_back(noise(rng, 32, 32, 2 + i % 5, i % 2));
        for (int i = 0; i < 12; i++) {
            Oam& o = p.add(s[size_t(i)], (i % 6) * 40 + 3, (i / 6) * 40 + 5);
            o.flip[0] = i & 1, o.flip[1] = (i >> 1) & 1;
        }
        for (const int k : {1, 2, 3, 4, 5}) {
            const auto off = p.draw(k, false);
            bool same = true;
            for (int i = 0; i < 12; i++)
                for (int y = 0; y < 32 * k; y++)
                    for (int x = 0; x < 32 * k; x++) {
                        const int tx = (i & 1) ? 31 - x / k : x / k, ty = ((i >> 1) & 1) ? 31 - y / k : y / k;
                        const uint32_t c = texel(s[size_t(i)], tx, ty);
                        const uint32_t got = off[size_t((((i / 6) * 40 + 5) * k + y) * 256 * k + ((i % 6) * 40 + 3) * k + x)];
                        same &= got == ((c >> 24) ? c : 0u);
                    }
            check(same, "off: the DS's own pixels");
            if (k == 1) check(p.draw(1, true) == off, "on at the DS's resolution: nothing changes");
            else check(p.draw(k, true) != off, "on: something changes");
        }
    }
    // 2. On at 4x: as the CPU's xBR, solid sprites within a rounding; those with see-through parts in shape and colour.
    {
        int solid = 0, solid_off = 0, off_shape = 0, off_colour = 0, total = 0;
        for (int round = 0; round < 8; round++) {
            Pass p;
            p.init(argv[2]);
            std::vector<Sprite> s;
            const int size[] = {8, 16, 32, 64};
            for (int i = 0; i < 12; i++) s.push_back(noise(rng, size[(round + i) % 4], size[(round + i / 2) % 4], 2 + i % 6, i >= 6));
            for (int i = 0; i < 12; i++) p.add(s[size_t(i)], (i % 4) * 64, (i / 4) * 64);
            const auto got = p.draw(4, true);
            for (int i = 0; i < 12; i++) {
                const Sprite& q = s[size_t(i)];
                std::vector<uint32_t> cpu(q.px.size() * 16);
                check(texfilter_argb(TF_XBR4, q.px.data(), q.w, q.h, cpu.data()) != 0, "texfilter");
                for (int y = 0; y < q.h * 4; y++)
                    for (int x = 0; x < q.w * 4; x++) {
                        const uint32_t g = got[size_t(((i / 4) * 256 + y) * 1024 + (i % 4) * 256 + x)];
                        const uint32_t c = cpu[size_t(y * q.w * 4 + x)];
                        if (i < 6) solid++, solid_off += apart(g, c) > 2;
                        else {
                            total++;
                            if ((g >> 24) != ((c >> 24) >= 128 ? 255u : 0u)) off_shape++;
                            else if ((g >> 24) && (c >> 24) == 255 && apart(g, c) > 2) off_colour++;
                        }
                    }
            }
        }
        std::printf("4x against the CPU's xBR: %.3f%% of solid sprites' pixels differ; with holes: outline %.2f%% and colour %.2f%% of pixels differ\n",
                    100.0 * solid_off / solid, 100.0 * off_shape / total, 100.0 * off_colour / total);
        // (noise is full of exact ties, which the last bit of a sum settles differently on a CPU and a GPU)
        check(solid_off < solid / 200, "on: solid sprites as the CPU's xBR");
        check(off_shape < total / 50 && off_colour < total / 20, "on: sprites with holes nearly so");
    }
    // 3. Hidden colours and neighbours never show, pixels are solid or not there; turned, grown and shrunk ones too.
    {
        Pass p;
        p.init(argv[2]);
        std::vector<Sprite> s;
        for (int i = 0; i < 16; i++) {
            Sprite q = noise(rng, 32, 32, 1, true);  // (one dark colour and holes: anything else drawn came from elsewhere)
            for (uint32_t& c : q.px)
                if (c >> 24) c = 0xFF104010;
            s.push_back(q);
        }
        const double turn[] = {0, 0.3, 0.8, 1.57, 2.4, 3.5};
        for (int i = 0; i < 16; i++) {
            Oam& o = p.add(s[size_t(i)], (i % 4) * 64, (i / 4) * 48 - 8);
            o.rot = uint32_t(i), o.bound[0] = o.bound[1] = 64;
            const double a = turn[i % 6], z = i % 3 == 0 ? 256 : i % 3 == 1 ? 170 : 400;
            p.cfg.rotscale[i][0] = p.cfg.rotscale[i][3] = int(std::cos(a) * z);
            p.cfg.rotscale[i][1] = int(std::sin(a) * z), p.cfg.rotscale[i][2] = -p.cfg.rotscale[i][1];
        }
        for (const int k : {2, 4, 6}) {
            bool clean = true;
            for (const uint32_t c : p.draw(k, true)) clean &= c == 0 || apart(c, 0xFF104010) <= 1;
            check(clean, "on: hidden colours and other sprites never show");
        }
    }
    // 4. A window's shape and mosaic sprites: as they were. The flags (order, blending) are the same for both.
    {
        Pass p;
        p.init(argv[2]);
        std::vector<Sprite> s;
        for (int i = 0; i < 4; i++) s.push_back(noise(rng, 32, 32, 3, true));
        p.add(s[0], 0, 0).mode = 2;
        p.add(s[1], 40, 0).mosaic = 1;
        std::vector<uint32_t> f0, f1;
        check(p.draw(4, true, &f1) == p.draw(4, false, &f0), "windows and mosaic: as they were");
        check(f0 == f1, "windows and mosaic: the same flags");
        Oam& semi = p.add(s[2], 80, 0);
        semi.mode = 1, semi.prio = 2;
        Oam& bitmap = p.add(s[3], 120, 0);
        bitmap.mode = 3, bitmap.pal = 16, bitmap.type = 2;
        const auto px = p.draw(4, true, &f1);
        bool flags = true, alpha = true;
        for (int y = 0; y < 128; y++)
            for (int x = 320; x < 608; x++) {
                const uint32_t c = px[size_t(y * 1024 + x)], f = f1[size_t(y * 1024 + x)];
                if (!c) continue;
                flags &= f == (x < 448 ? 0x02010000u : 0x00020000u);
                alpha &= (c >> 24) == (x < 448 ? 255u : 132u);
            }
        check(flags, "see-through and bitmap sprites keep their flags");
        check(alpha, "a bitmap sprite keeps its own alpha");
    }
    // 5. Two sprites side by side as one picture: no gap and no step where a flat shape crosses.
    {
        Pass p;
        p.init(argv[2]);
        Sprite a{32, 32, std::vector<uint32_t>(1024, kHidden)}, b = a;
        for (int y = 9; y < 20; y++)
            for (int x = 0; x < 32; x++) a.at(x, y) = b.at(x, y) = 0xFF3060A0;
        p.add(a, 10, 10), p.add(b, 42, 10);
        check(p.draw(4, true) == p.draw(4, false), "a bar across two sprites stays whole");
    }
    // 6. Cost: a screen full of sprites (software GL: only the two beside each other mean anything).
    {
        Pass p;
        p.init(argv[2]);
        std::vector<Sprite> s;
        for (int i = 0; i < 12; i++) s.push_back(noise(rng, 64, 64, 6, true));
        for (int i = 0; i < 12; i++) p.add(s[size_t(i)], (i % 4) * 64, (i / 4) * 64);
        p.draw(4, false), p.draw(4, false);
        const double off = p.ms;
        p.draw(4, true), p.draw(4, true);
        std::printf("a full screen of noise at 4x: %.1f ms off, %.1f ms on (this machine's software GL)\n", off, p.ms);
    }
    if (argc > 3) {  // off above, on below, at 6x
        Pass p;
        p.init(argv[2]);
        int x = 4;
        const auto all = shapes();
        for (const Sprite& s : all) p.add(s, x, 4 + (32 - s.h) / 2), x += s.w + 6;
        const int k = 6, w = 256 * k, h = 40 * k;
        const auto off = p.draw(k, false), on = p.draw(k, true);
        std::ofstream f(argv[3], std::ios::binary);
        f << "P6\n" << w << " " << h * 2 << "\n255\n";
        for (const auto* q : {&off, &on})
            for (int i = 0; i < w * h; i++) {
                const uint32_t c = (*q)[size_t(i)] ? (*q)[size_t(i)] : 0xFFD8CCA8;
                f.put(char(c >> 16)), f.put(char(c >> 8)), f.put(char(c));
            }
    }
    std::printf(failures ? "%d check(s) failed\n" : "all good\n", failures);
    return failures ? 1 : 0;
}
