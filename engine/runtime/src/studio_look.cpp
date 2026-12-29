#include "studio_look.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <unordered_set>
#include <vector>

namespace ntr {

namespace {

StudioLookError fail(const char* file, int line, const std::string& message) {
    StudioLookError e;
    e.ok = false;
    e.file = file;
    e.line = line;
    e.message = message;
    return e;
}

int line_at(const std::string& text, std::size_t pos) {
    int line = 1;
    for (std::size_t i = 0; i < pos && i < text.size(); i++)
        if (text[i] == '\n') line++;
    return line;
}

// The characters a look may use at all. No '#' (no preprocessor directives can be written), no quotes
// (no string or character literals), no backslash. Everything the subset needs is here.
bool char_allowed(char c) {
    if (c >= 'a' && c <= 'z') return true;
    if (c >= 'A' && c <= 'Z') return true;
    if (c >= '0' && c <= '9') return true;
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') return true;
    return std::strchr("_(){}[];,.<>+-*/%=!&|?:", c) != nullptr;
}

// Comments replaced by spaces (newlines kept, so line numbers survive). An unterminated block
// comment blanks the rest of the file, which the later checks then judge on what remains.
std::string strip_comments(const std::string& text) {
    std::string out = text;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '/') {
            while (i < text.size() && text[i] != '\n') out[i++] = ' ';
        } else if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '*') {
            out[i] = ' ', out[i + 1] = ' ';
            i += 2;
            while (i < text.size()) {
                if (text[i] == '*' && i + 1 < text.size() && text[i + 1] == '/') {
                    out[i] = ' ', out[i + 1] = ' ';
                    i += 2;
                    break;
                }
                if (text[i] != '\n') out[i] = ' ';
                i++;
            }
        } else {
            i++;
        }
    }
    return out;
}

struct Token {
    enum Kind { Ident, Number, Punct } kind;
    std::string text;
    std::size_t begin = 0, end = 0;  // byte span in the (comment-stripped) source
    int line = 1;
};

std::vector<Token> tokenize(const std::string& text) {
    std::vector<Token> out;
    const auto ident_start = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; };
    const auto ident_char = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    std::size_t i = 0;
    int line = 1;
    while (i < text.size()) {
        const char c = text[i];
        if (c == '\n') {
            line++;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        Token t;
        t.begin = i;
        t.line = line;
        if (ident_start(c)) {
            while (i < text.size() && ident_char(text[i])) i++;
            t.kind = Token::Ident;
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            while (i < text.size() && (ident_char(text[i]) || text[i] == '.')) i++;
            t.kind = Token::Number;
        } else {
            i++;
            if (i < text.size()) {  // the two-character operators
                const std::string two = text.substr(t.begin, 2);
                if (two == "++" || two == "--" || two == "<=" || two == ">=" || two == "==" || two == "!=" ||
                    two == "&&" || two == "||" || two == "+=" || two == "-=" || two == "*=" || two == "/=" ||
                    two == "%=" || two == "<<" || two == ">>")
                    i++;
            }
            t.kind = Token::Punct;
        }
        t.end = i;
        t.text = text.substr(t.begin, t.end - t.begin);
        out.push_back(std::move(t));
    }
    return out;
}

const std::unordered_set<std::string>& banned_idents() {
    static const std::unordered_set<std::string> banned = {
        // GLSL's own machinery a look must not touch: declarations of host things, the control flow
        // the scanner does not meter, and every way of naming a texture or an image directly.
        "layout", "uniform", "attribute", "varying", "in", "out", "inout", "discard", "main", "while",
        "do", "struct", "sampler", "sampler2D", "sampler3D", "samplerCube", "sampler2DShadow", "texture",
        "texture2D", "textureProj", "texelFetch", "image", "image2D", "atomic", "subpass", "buffer",
        "shared", "coherent", "volatile", "restrict", "readonly", "writeonly", "patch", "sample",
        "common", "partition", "asm", "class", "union", "enum", "typedef", "template", "this", "goto",
        "inline", "noinline", "public", "unsigned", "namespace", "extern", "fixed", "superp",
        // The host's own names in the assembled program. (The helpers ptSample / ptDepth and the values
        // pixel / time / dayTime are checked separately: they may be used, not remade.)
        "ptScene", "ptDepthTex", "ptIntensity", "ptFragColor", "pt_loop_ctr",
    };
    return banned;
}

bool is_type(const std::string& s) {
    static const std::unordered_set<std::string> types = {
        "void", "float", "int", "uint", "bool", "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4",
        "uvec2", "uvec3", "uvec4", "bvec2", "bvec3", "bvec4", "mat2", "mat3", "mat4",
    };
    return types.count(s) != 0;
}

struct Edit {
    std::size_t begin, end;  // span in the file's source
    std::string text;        // what replaces it (an insertion when begin == end)
};

// Checks one file. `loops_used` is the look's shared loop allowance, in and out. When the file holds
// the loop, its rewrite is appended to `edits` (spans in this file's source, applied by the caller).
StudioLookError validate_file(const char* file, const std::string& raw, int source_id, int& loops_used,
                              std::vector<Edit>* edits) {
    if (raw.size() > kStudioMaxFileBytes)
        return fail(file, line_at(raw, kStudioMaxFileBytes), "the file is larger than 16 KiB");
    for (std::size_t i = 0; i < raw.size(); i++)
        if (!char_allowed(raw[i]))
            return fail(file, line_at(raw, i), std::string("the character '") + raw[i] + "' is not allowed in a look");
    const std::string text = strip_comments(raw);
    const std::vector<Token> toks = tokenize(text);
    int brace_depth = 0, paren_depth = 0;
    int shade_defs = 0;
    for (std::size_t i = 0; i < toks.size(); i++) {
        const Token& t = toks[i];
        const Token* prev = i ? &toks[i - 1] : nullptr;
        const Token* next = i + 1 < toks.size() ? &toks[i + 1] : nullptr;
        if (t.kind == Token::Punct) {
            if (t.text == "{" && ++brace_depth > 16) return fail(file, t.line, "braces nest deeper than 16");
            if (t.text == "}") brace_depth--;
            if (t.text == "(" && ++paren_depth > 64)
                return fail(file, t.line, "parentheses nest deeper than 64");
            if (t.text == ")") paren_depth--;
            continue;
        }
        if (t.kind != Token::Ident) continue;
        const std::string& s = t.text;
        if (banned_idents().count(s)) return fail(file, t.line, "'" + s + "' is not allowed in a look");
        if (s.rfind("gl_", 0) == 0) return fail(file, t.line, "names starting with gl_ belong to the driver");
        if (s.rfind("pt_", 0) == 0) return fail(file, t.line, "names starting with pt_ belong to the host");
        if (s == "pixel" || s == "time" || s == "dayTime") {
            if (prev && prev->kind == Token::Ident && is_type(prev->text))
                return fail(file, t.line, "'" + s + "' is a value the host provides; it cannot be declared");
            if (next && next->text == "(") return fail(file, t.line, "'" + s + "' is a value, not a function");
            if (next && (next->text == "=" || next->text == "+=" || next->text == "-=" || next->text == "*=" ||
                         next->text == "/=" || next->text == "++" || next->text == "--"))
                return fail(file, t.line, "'" + s + "' is read-only");
            if (prev && (prev->text == "++" || prev->text == "--"))
                return fail(file, t.line, "'" + s + "' is read-only");
            continue;
        }
        if (s == "ptSample" || s == "ptDepth") {
            if (prev && prev->kind == Token::Ident && is_type(prev->text))
                return fail(file, t.line, "'" + s + "' is the host's helper; it cannot be redefined");
            if (!next || next->text != "(")
                return fail(file, t.line, "'" + s + "' is a function; call it, like " + s + "(uv)");
            continue;
        }
        if (s == "ptShade") {
            if (source_id == 1) return fail(file, t.line, "ptShade belongs in post.frag, not in common.glsl");
            // The one definition: vec3 ptShade ( vec3 name , vec2 name )
            const bool def = prev && prev->text == "vec3" && i + 7 < toks.size() && toks[i + 1].text == "(" &&
                             toks[i + 2].text == "vec3" && toks[i + 3].kind == Token::Ident &&
                             toks[i + 4].text == "," && toks[i + 5].text == "vec2" &&
                             toks[i + 6].kind == Token::Ident && toks[i + 7].text == ")";
            if (!def)
                return fail(file, t.line,
                            "ptShade is defined once, as 'vec3 ptShade(vec3 rgb, vec2 uv)', and not called");
            if (++shade_defs > 1) return fail(file, t.line, "ptShade is defined more than once");
            continue;
        }
        if (s == "for") {
            if (loops_used >= 1) return fail(file, t.line, "a look gets one loop; this is a second one");
            // The single accepted form: for ( int i = 0 ; i < N ; ++ i ) { ... } with N a literal 1..8.
            const auto at = [&](std::size_t k) -> const Token* {
                return i + k < toks.size() ? &toks[i + k] : nullptr;
            };
            const Token *open = at(1), *kw = at(2), *idx = at(3), *eq = at(4), *zero = at(5), *semi1 = at(6),
                        *idx2 = at(7), *lt = at(8), *bound = at(9), *semi2 = at(10), *inc = at(11),
                        *idx3 = at(12), *close = at(13), *body = at(14);
            const bool form = open && open->text == "(" && kw && kw->text == "int" && idx &&
                              idx->kind == Token::Ident && eq && eq->text == "=" && zero &&
                              zero->kind == Token::Number && zero->text == "0" && semi1 && semi1->text == ";" &&
                              idx2 && idx2->text == idx->text && lt && lt->text == "<" && bound &&
                              bound->kind == Token::Number && semi2 && semi2->text == ";" && inc &&
                              inc->text == "++" && idx3 && idx3->text == idx->text && close &&
                              close->text == ")" && body && body->text == "{";
            if (!form)
                return fail(file, t.line,
                            "the loop must be written exactly as 'for (int i = 0; i < N; ++i) { ... }' with N from 1 to 8");
            if (banned_idents().count(idx->text) || idx->text == "pixel" || idx->text == "time" ||
                idx->text == "dayTime" || idx->text == "ptSample" || idx->text == "ptDepth" ||
                idx->text == "ptShade" || idx->text.rfind("gl_", 0) == 0 || idx->text.rfind("pt_", 0) == 0)
                return fail(file, t.line, "the loop's counter name is not free to use");
            int n = 0;
            for (const char c : bound->text) {
                if (!std::isdigit(static_cast<unsigned char>(c)))
                    return fail(file, t.line, "the loop's bound must be a whole number from 1 to 8");
                n = n * 10 + (c - '0');
            }
            if (n < 1 || n > 8) return fail(file, t.line, "the loop's bound must be from 1 to 8");
            // The body's matching close brace, for the rewrite's closing insertion.
            int depth = 0;
            std::size_t close_at = toks.size();
            for (std::size_t j = i + 14; j < toks.size(); j++) {
                if (toks[j].text == "{") depth++;
                if (toks[j].text == "}" && --depth == 0) {
                    close_at = j;
                    break;
                }
            }
            if (close_at == toks.size()) return fail(file, t.line, "the loop's body does not close");
            loops_used++;
            // The rewrite: the host owns the counter; the author's name becomes a per-iteration copy
            // inside the body. Newlines the author's header spanned are padded back after the new
            // header, so every line after the loop keeps its number.
            const int header_lines = close->line - t.line;
            std::string header = "for (int pt_loop_ctr = 0; pt_loop_ctr < " + bound->text +
                                 "; ++pt_loop_ctr) { const int " + idx->text + " = pt_loop_ctr;";
            for (int k = 0; k < header_lines; k++) header += '\n';
            edits->push_back({t.begin, close->end, header});
            edits->push_back({toks[close_at].end, toks[close_at].end, " }"});
            continue;
        }
    }
    if (source_id == 2 && shade_defs != 1)
        return fail(file, 1, "post.frag must define 'vec3 ptShade(vec3 rgb, vec2 uv)' exactly once");
    return {};
}

std::string apply_edits(const std::string& text, const std::vector<Edit>& edits) {
    std::string out;
    std::size_t pos = 0;
    for (const Edit& e : edits) {  // recorded in scan order, so spans ascend
        out += text.substr(pos, e.begin - pos);
        out += e.text;
        pos = e.end;
    }
    out += text.substr(pos);
    return out;
}

}  // namespace

StudioLookError validate_studio_look(const std::string& common, const std::string& post,
                                     std::string* common_out, std::string* post_out) {
    if (common.size() + post.size() > kStudioMaxLookBytes)
        return fail("post.frag", 1, "the look is larger than 64 KiB in total");
    int loops = 0;
    std::vector<Edit> common_edits, post_edits;
    if (const StudioLookError e = validate_file("common.glsl", common, 1, loops, &common_edits); !e.ok) return e;
    if (const StudioLookError e = validate_file("post.frag", post, 2, loops, &post_edits); !e.ok) return e;
    if (common_out) *common_out = apply_edits(common, common_edits);
    if (post_out) *post_out = apply_edits(post, post_edits);
    return {};
}

std::string assemble_studio_fragment(const std::string& common, const std::string& post) {
    std::string out;
    out += "uniform sampler2D ptScene;\n";
    out += "uniform sampler2D ptDepthTex;\n";
    out += "uniform vec2 pixel;\n";
    out += "uniform float time;\n";
    out += "uniform float dayTime;\n";
    out += "uniform float ptIntensity;\n";
    out += "in vec2 uv;\n";
    out += "out vec4 ptFragColor;\n";
    out += "vec3 ptSample(vec2 p) { return texture(ptScene, clamp(p, vec2(0.002), vec2(0.998))).rgb; }\n";
    out += "float ptDepth(vec2 p) { return texture(ptDepthTex, clamp(p, vec2(0.002), vec2(0.998))).r; }\n";
    out += "#line 1 1\n";
    out += common;
    if (common.empty() || common.back() != '\n') out += '\n';
    out += "#line 1 2\n";
    out += post;
    if (post.empty() || post.back() != '\n') out += '\n';
    out += "void main() {\n";
    out += "    vec4 src = texture(ptScene, uv);\n";
    out += "    vec3 shaded = ptShade(src.rgb, uv);\n";
    out += "    if (any(isnan(shaded)) || any(isinf(shaded))) shaded = src.rgb;\n";
    out += "    ptFragColor = vec4(mix(src.rgb, clamp(shaded, 0.0, 1.0), ptIntensity), src.a);\n";
    out += "}\n";
    return out;
}

std::string studio_diagnostic(const std::string& driver_log) {
    // The first error-shaped line of the log; the #line markers make its numbers the author's.
    std::string first_line;
    std::size_t pos = 0;
    while (pos <= driver_log.size()) {
        const std::size_t nl = driver_log.find('\n', pos);
        std::string line = driver_log.substr(pos, (nl == std::string::npos ? driver_log.size() : nl) - pos);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) {
            if (first_line.empty()) first_line = line;
            // ANGLE and most GLES drivers: "ERROR: <source>:<line>: ..." (or "<source>:<line>: ...").
            // Mesa desktop: "0:<line>(<col>): error: ...".
            int source = -1, line_no = -1;
            std::string rest;
            const auto digits = [&](std::size_t from, int& value, std::size_t& after) {
                std::size_t j = from;
                value = 0;
                bool any = false;
                while (j < line.size() && std::isdigit(static_cast<unsigned char>(line[j]))) {
                    value = value * 10 + (line[j] - '0');
                    j++;
                    any = true;
                }
                after = j;
                return any;
            };
            std::size_t search = line.rfind("ERROR:");
            std::size_t start = search == std::string::npos ? 0 : search + 6;
            while (start < line.size() && line[start] == ' ') start++;
            int a = 0, b = 0;
            std::size_t after_a = 0, after_b = 0;
            if (digits(start, a, after_a) && after_a < line.size() && line[after_a] == ':' &&
                digits(after_a + 1, b, after_b)) {
                source = a;
                line_no = b;
                rest = after_b < line.size() && line[after_b] == ':' ? line.substr(after_b + 1) : line.substr(after_b);
            } else if (digits(start, a, after_a) && after_a < line.size() && line[after_a] == '(') {
                line_no = a;  // Mesa's shape carries the line alone
                rest = line.substr(after_a);
            }
            if (line_no > 0) {
                const char* file = source == 1 ? "common.glsl" : source == 2 ? "post.frag" : "the look's shader";
                std::string msg = rest;
                const std::size_t lead = msg.find_first_not_of(" ");
                msg = lead == std::string::npos ? "" : msg.substr(lead);
                // Mesa appends "(col): error: ..." after the line; keep from "error" when present.
                if (source < 0) {
                    const std::size_t err = msg.find("error");
                    if (err != std::string::npos) msg = msg.substr(err);
                }
                return std::string(file) + ":" + std::to_string(line_no) + (msg.empty() ? "" : ": " + msg);
            }
            if (line.find("error") != std::string::npos || line.find("ERROR") != std::string::npos) return line;
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return first_line.empty() ? "the shader did not build" : first_line;
}

}  // namespace ntr
