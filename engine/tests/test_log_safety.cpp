#undef NDEBUG  // (a Release test must still run the assertions)
#include <cassert>
#include <string>

#include "ntr/log_redaction.hpp"

int main() {
    // Key-value secrets are redacted cleanly while non-sensitive fields remain.
    assert(ntr::redact_log_line("connecting token=secret123 host=relay.local") ==
           "connecting token=<redacted> host=relay.local");
    assert(ntr::redact_log_line("auth: Authorization: Bearer top.secret.jwt") ==
           "auth: Authorization: <redacted>");
    assert(ntr::redact_log_line("api_key=\"abc-xyz\" ok=1") ==
           "api_key=<redacted> ok=1");

    // Local filesystem paths are scrubbed across platforms.
    assert(ntr::redact_log_line("rom: C:\\Users\\Alice\\roms\\game.nds") == "rom: <path>");
    assert(ntr::redact_log_line("rom=/home/alice/roms/game.nds loaded") == "rom=<path>");
    assert(ntr::redact_log_line("share=\\\\server\\share\\file") == "share=<path>");

    // Benign lines (including URLs) remain untouched.
    assert(ntr::redact_log_line("https://example.invalid/report?id=42") ==
           "https://example.invalid/report?id=42");
    return 0;
}
