#include "screen_filter.hpp"
#include "screen_filter_glsl.hpp"
#include "tr.hpp"

namespace ntr {

const char* screen_filter_name(ScreenFilter f) {
    switch (f) {
        case ScreenFilter::None: return tr_c("None", "Ninguno");
        case ScreenFilter::Sharp: return tr_c("Sharp pixels", "Píxeles nítidos");
        case ScreenFilter::Smooth: return tr_c("Smooth edges", "Bordes suaves");
        case ScreenFilter::Crt: return "CRT";
        case ScreenFilter::Scanlines: return tr_c("Scanlines", "Líneas");
        case ScreenFilter::LcdGrid: return tr_c("LCD Grid", "Rejilla LCD");
        case ScreenFilter::HandheldColor: return tr_c("Handheld Color", "Color portátil");
        case ScreenFilter::LcdGridHandheldColor: return tr_c("LCD + Handheld", "LCD + Portátil");
        case ScreenFilter::CrtPlus: return "CRT Plus";
        case ScreenFilter::EdgeSmoothing: return tr_c("Edge Smoothing", "Suavizado");
        case ScreenFilter::DsColour: return tr_c("DS Colour", "Color DS");
        default: return "?";
    }
}

const char* screen_filter_key(ScreenFilter f) {
    switch (f) {
        case ScreenFilter::None: return "none";
        case ScreenFilter::Sharp: return "sharp";
        case ScreenFilter::Smooth: return "smooth";
        case ScreenFilter::Crt: return "crt";
        case ScreenFilter::Scanlines: return "scanlines";
        case ScreenFilter::LcdGrid: return "lcd";
        case ScreenFilter::HandheldColor: return "handheld";
        case ScreenFilter::LcdGridHandheldColor: return "lcdhandheld";
        case ScreenFilter::CrtPlus: return "crtplus";
        case ScreenFilter::EdgeSmoothing: return "edgesmoothing";
        case ScreenFilter::DsColour: return "dscolour";
        default: return "none";
    }
}

const char* screen_filter_help(ScreenFilter f) {
    switch (f) {
        case ScreenFilter::None:
            return tr_c("The screens as drawn (follows Picture: Sharp pixels or Smooth scaling).",
                        "Las pantallas tal como se dibujan (sigue Imagen: Nítida o Suave).");
        case ScreenFilter::Sharp:
            return tr_c("Every pixel the same size at any window size, with clean edges.",
                        "Cada píxel del mismo tamaño en cualquier ventana, con bordes limpios.");
        case ScreenFilter::Smooth:
            return tr_c("Rounds stair-steps on diagonal edges (xBR-style); flat areas stay as drawn.",
                        "Suaviza escalones en bordes diagonales (estilo xBR); las zonas planas quedan igual.");
        case ScreenFilter::Crt:
            return tr_c("Scanlines and an aperture-grille mask, like a tube TV (best at 3x size and up).",
                        "Líneas de barrido y máscara RGB como un televisor de tubo (mejor a 3x o más).");
        case ScreenFilter::Scanlines:
            return tr_c("Clean horizontal scanlines per DS pixel row; strength controls line darkness.",
                        "Líneas horizontales limpias por fila de píxeles; la intensidad ajusta el contraste.");
        case ScreenFilter::LcdGrid:
            return tr_c("A DSi-style LCD subpixel grid with subtle gaps; strength controls grid visibility.",
                        "Rejilla LCD de subpíxeles estilo DSi con separación sutil.");
        case ScreenFilter::HandheldColor:
            return tr_c("Washed, warm gamma like early-2000s handheld LCDs; strength blends to the curve.",
                        "Gama cálida y suave como pantallas portátiles de principios de los 2000.");
        case ScreenFilter::LcdGridHandheldColor:
            return tr_c("The LCD subpixel grid and the handheld colour curve in one pass.",
                        "La rejilla LCD de subpíxeles y la curva de color portátil en una sola pasada.");
        case ScreenFilter::CrtPlus:
            return tr_c("Curved tube CRT with phosphor mask, beam scanlines, soft bloom and vignette.",
                        "CRT curvo con máscara de fósforo, haces, brillo suave y viñeta.");
        case ScreenFilter::EdgeSmoothing:
            return tr_c("Edge-aware 3x3 smoothing for pixel art diagonals.",
                        "Suavizado 3x3 por bordes para diagonales de pixel art.");
        case ScreenFilter::DsColour:
            return tr_c("Original DS/DSi LCD look: lifted blacks, softer contrast and cool tint.",
                        "Aspecto de LCD DS/DSi original: negros suaves, menor contraste y tono frío.");
        default: return "";
    }
}

ScreenFilter parse_screen_filter(std::string_view s) {
    std::string k;
    k.reserve(s.size());
    for (unsigned char c : s) {
        if (std::isalnum(c)) k += char(std::tolower(c));
    }
    if (k.empty() || k == "none" || k == "off" || k == "0") return ScreenFilter::None;
    if (k == "sharp" || k == "sharppixels" || k == "1") return ScreenFilter::Sharp;
    if (k == "smooth" || k == "smoothedges" || k == "2") return ScreenFilter::Smooth;
    if (k == "crt" || k == "3") return ScreenFilter::Crt;
    if (k == "scanlines" || k == "scanlines240p" || k == "4") return ScreenFilter::Scanlines;
    if (k == "lcd" || k == "lcdgrid" || k == "lcdgriddsisubpixel" || k == "5") return ScreenFilter::LcdGrid;
    if (k == "handheld" || k == "handheldcolor" || k == "handheldcolorgbalut" || k == "6")
        return ScreenFilter::HandheldColor;
    if (k == "lcdhandheld" || k == "lcdgridhandheld" || k == "lcdgridhandheldcolor" || k == "7")
        return ScreenFilter::LcdGridHandheldColor;
    if (k == "crtplus" || k == "8") return ScreenFilter::CrtPlus;
    if (k == "edgesmoothing" || k == "edge" || k == "9") return ScreenFilter::EdgeSmoothing;
    if (k == "dscolour" || k == "dscolor" || k == "10") return ScreenFilter::DsColour;
    return ScreenFilter::None;
}

bool screen_filter_has_strength(ScreenFilter f) {
    return f != ScreenFilter::None && f != ScreenFilter::Sharp && int(f) < kScreenFilterCount;
}

bool screen_filter_uses_nearest(ScreenFilter f) {
    return f == ScreenFilter::Smooth || f == ScreenFilter::Crt || f == ScreenFilter::CrtPlus ||
           f == ScreenFilter::EdgeSmoothing || f == ScreenFilter::DsColour;
}

const char* screen_filter_fragment_source(ScreenFilter f) {
    switch (f) {
        case ScreenFilter::Sharp: return detail::kFilterSharp;
        case ScreenFilter::Smooth: return detail::kFilterSmooth;
        case ScreenFilter::Crt: return detail::kFilterCrt;
        case ScreenFilter::Scanlines: return detail::kFilterScanlines;
        case ScreenFilter::LcdGrid: return detail::kFilterLcdGrid;
        case ScreenFilter::HandheldColor: return detail::kFilterHandheld;
        case ScreenFilter::LcdGridHandheldColor: return detail::kFilterLcdHandheld;
        case ScreenFilter::CrtPlus: return detail::kFilterCrtPlus;
        case ScreenFilter::EdgeSmoothing: return detail::kFilterEdgeSmoothing;
        case ScreenFilter::DsColour: return detail::kFilterDsColour;
        default: return nullptr;
    }
}

std::string screen_filter_glsl(ScreenFilter f, bool es) {
    const char* body = screen_filter_fragment_source(f);
    if (!body) return {};
    std::string out = es ? "#version 300 es\nprecision highp float;\nprecision highp int;\n"
                           "precision highp sampler2D;\nprecision highp sampler2DArray;\n"
                         : "#version 330 core\n";
    out += detail::kFilterCommon;
    out += body;
    return out;
}

}  // namespace ntr
