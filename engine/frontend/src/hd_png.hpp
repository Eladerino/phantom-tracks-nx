// A player's own HD picture (hd_pictures.hpp) from its PNG file, with SDL's reader: PC and the phones.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstring>
#include <filesystem>

#include "rom_art.hpp"

namespace ntr::hd {

inline RomPicture read_png_file(const std::filesystem::path& file) {
    RomPicture p;
    const std::u8string path = file.u8string();  // (SDL's paths are UTF-8)
    SDL_Surface* s = SDL_LoadPNG(reinterpret_cast<const char*>(path.c_str()));
    if (!s) return p;
    SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(s);
    if (!c) return p;
    if (c->w > 0 && c->h > 0 && c->w <= 4096 && c->h <= 4096) {
        p.w = c->w, p.h = c->h;
        p.argb.resize(size_t(p.w) * size_t(p.h));
        for (int y = 0; y < p.h; y++)
            std::memcpy(&p.argb[size_t(y) * size_t(p.w)],
                        static_cast<const uint8_t*>(c->pixels) + size_t(y) * size_t(c->pitch), size_t(p.w) * 4);
    }
    SDL_DestroySurface(c);
    return p;
}

}  // namespace ntr::hd
