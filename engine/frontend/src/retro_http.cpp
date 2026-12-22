// The network for retro_achievements.hpp. Switch: devkitPro's libcurl, whose HTTPS is the console's own (its ssl
// service, with the system's certificates). Used from one thread, the worker.
#include "retro_achievements.hpp"

#include <curl/curl.h>
#include <switch.h>

#include <cstdio>
#include <memory>

namespace ntr {
namespace {

constexpr size_t kMaxBody = 16u << 20;

// The sockets and curl, from the first request to the end of the program's use of them.
struct Net {
    bool sockets = false, global = false;
    CURL* curl = nullptr;  // (kept between requests: the connection is used again)
    Net() {
        const Result rc = socketInitializeDefault();
        sockets = R_SUCCEEDED(rc);
        if (!sockets) std::fprintf(stderr, "retroachievements: no sockets (0x%x)\n", unsigned(rc));
        global = sockets && curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
        if (global) curl = curl_easy_init();
    }
    ~Net() {
        if (curl) curl_easy_cleanup(curl);
        if (global) curl_global_cleanup();
        if (sockets) socketExit();
    }
};

size_t take(char* data, size_t size, size_t count, void* to) {
    std::string& body = *static_cast<std::string*>(to);
    const size_t n = size * count;
    if (body.size() + n > kMaxBody) return 0;  // (curl ends the request)
    body.append(data, n);
    return n;
}

int progress(void* cancel, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return (*static_cast<const std::function<bool()>*>(cancel))() ? 1 : 0;
}

RetroResponse request(Net& net, const RetroRequest& q, const std::function<bool()>& cancel) {
    RetroResponse r;
    if (!net.curl || cancel()) return r;
    CURL* c = net.curl;
    curl_easy_reset(c);
    curl_easy_setopt(c, CURLOPT_URL, q.url.c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, q.user_agent.c_str());
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTPS));  // (the token never goes in the clear)
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, &take);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &r.body);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, &progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &cancel);
    curl_slist* headers = nullptr;
    if (!q.post.empty()) {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, q.post.c_str());
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, long(q.post.size()));
        if (!q.content_type.empty()) {
            headers = curl_slist_append(headers, ("Content-Type: " + q.content_type).c_str());
            curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
        }
    }
    const CURLcode rc = curl_easy_perform(c);
    if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r.status);
    else {
        r.body.clear();
        std::fprintf(stderr, "retroachievements: %s\n", curl_easy_strerror(rc));  // (never the address or what was sent)
    }
    curl_slist_free_all(headers);
    curl_easy_reset(c);  // (it points at this call's variables)
    return r;
}

}  // namespace

RetroHttp retro_http() {
    return [net = std::shared_ptr<Net>()](const RetroRequest& q, const std::function<bool()>& cancel) mutable {
        if (!net) net = std::make_shared<Net>();
        return request(*net, q, cancel);
    };
}

}  // namespace ntr
