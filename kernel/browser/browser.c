#include "browser.h"

static void zero_bytes(void *memory, size_t length) { uint8_t *p = (uint8_t *)memory; for (size_t i = 0; i < length; ++i) p[i] = 0; }
static char lower_ascii(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
static bool eq_ci(const char *a, const char *b) {
    while (*a && *b) { if (lower_ascii(*a++) != lower_ascii(*b++)) return false; }
    return *a == 0 && *b == 0;
}
static void copy_text(char *out, size_t cap, const char *in, size_t n) {
    if (!out || cap == 0u) return;
    size_t i = 0;
    while (i + 1u < cap && i < n && in[i]) { out[i] = in[i]; ++i; }
    out[i] = 0;
}
static bool starts_with(const char *p, size_t remain, const char *s) {
    size_t i = 0; while (s[i]) { if (i >= remain || lower_ascii(p[i]) != lower_ascii(s[i])) return false; ++i; }
    return true;
}
static void begin_line(larativa_browser_page_t *page) {
    if (page->line_count == 0u) { page->line_count = 1u; return; }
    if (page->lines[page->line_count - 1u][0] == 0) return;
    if (page->line_count < LARATIVA_BROWSER_MAX_LINES) ++page->line_count;
}
static void append_char(larativa_browser_page_t *page, char ch) {
    if (!page || page->line_count == 0u) page->line_count = 1u;
    char *line = page->lines[page->line_count - 1u];
    size_t n = 0; while (n + 1u < LARATIVA_BROWSER_LINE_BYTES && line[n]) ++n;
    if (ch == '\r' || ch == '\n' || ch == '\t' || ch == ' ') {
        if (n == 0u || line[n - 1u] == ' ') return;
        if (n + 1u < LARATIVA_BROWSER_LINE_BYTES) line[n] = ' ';
        return;
    }
    if (n >= LARATIVA_BROWSER_LINE_BYTES - 2u) {
        begin_line(page); line = page->lines[page->line_count - 1u]; n = 0;
    }
    line[n] = ch; line[n + 1u] = 0;
}
static char decode_entity(const char *p, size_t n, size_t *used) {
    *used = 0;
    if (n >= 5u && p[0] == '&' && starts_with(p, n, "&amp;")) { *used = 5u; return '&'; }
    if (n >= 4u && p[0] == '&' && starts_with(p, n, "&lt;")) { *used = 4u; return '<'; }
    if (n >= 4u && p[0] == '&' && starts_with(p, n, "&gt;")) { *used = 4u; return '>'; }
    if (n >= 6u && p[0] == '&' && starts_with(p, n, "&quot;")) { *used = 6u; return '"'; }
    if (n >= 6u && p[0] == '&' && starts_with(p, n, "&nbsp;")) { *used = 6u; return ' '; }
    return p[0];
}
static bool is_block_tag(const char *tag) {
    return eq_ci(tag, "p") || eq_ci(tag, "div") || eq_ci(tag, "h1") || eq_ci(tag, "h2") ||
           eq_ci(tag, "h3") || eq_ci(tag, "li") || eq_ci(tag, "br") || eq_ci(tag, "hr") ||
           eq_ci(tag, "section") || eq_ci(tag, "article") || eq_ci(tag, "tr");
}
static void parse_href(const char *tag, size_t tag_len, char *out, size_t cap) {
    for (size_t i = 0; i + 5u < tag_len; ++i) {
        if (lower_ascii(tag[i]) == 'h' && lower_ascii(tag[i + 1u]) == 'r' &&
            lower_ascii(tag[i + 2u]) == 'e' && lower_ascii(tag[i + 3u]) == 'f') {
            size_t j = i + 4u; while (j < tag_len && (tag[j] == ' ' || tag[j] == '=')) ++j;
            if (j >= tag_len) return;
            char quote = 0; if (tag[j] == '\'' || tag[j] == '"') quote = tag[j++];
            size_t start = j;
            while (j < tag_len && ((quote && tag[j] != quote) || (!quote && tag[j] != ' ' && tag[j] != '>'))) ++j;
            copy_text(out, cap, tag + start, j - start); return;
        }
    }
}

bool larativa_browser_parse_html(const char *html, size_t length, larativa_browser_page_t *out_page) {
    if (!html || !out_page || length == 0u || length > 65536u) return false;
    zero_bytes(out_page, sizeof(*out_page));
    out_page->line_count = 1u;
    bool in_title = false, skip_raw = false, pending_space = false, in_anchor = false;
    char active_link[40] = {0};
    for (size_t i = 0; i < length;) {
        if (html[i] == '<') {
            size_t start = ++i;
            bool closing = false;
            if (i < length && html[i] == '/') { closing = true; ++i; ++start; }
            size_t end = i;
            while (end < length && html[end] != '>') ++end;
            if (end >= length) break;
            size_t tag_len = end - start;
            char tag[32] = {0}; size_t name_len = 0;
            while (name_len < tag_len && name_len < sizeof(tag) - 1u && html[start + name_len] != ' ' && html[start + name_len] != '/' && html[start + name_len] != '\t') {
                tag[name_len] = lower_ascii(html[start + name_len]); ++name_len;
            }
            if (eq_ci(tag, "script") || eq_ci(tag, "style")) skip_raw = !closing;
            if (eq_ci(tag, "title")) in_title = !closing;
            if (!skip_raw && !in_title && is_block_tag(tag)) begin_line(out_page);
            if (!closing && eq_ci(tag, "a") && out_page->link_count < LARATIVA_BROWSER_MAX_LINKS) {
                uint32_t slot = out_page->link_count++;
                parse_href(html + start, tag_len, out_page->link_href[slot], LARATIVA_BROWSER_URL_BYTES);
                active_link[0] = 0;
                in_anchor = true;
            }
            if (closing && eq_ci(tag, "a") && in_anchor && out_page->link_count) {
                uint32_t slot = out_page->link_count - 1u;
                copy_text(out_page->link_text[slot], sizeof(out_page->link_text[slot]), active_link, sizeof(active_link));
                active_link[0] = 0;
                in_anchor = false;
            }
            if (!closing && eq_ci(tag, "br")) begin_line(out_page);
            if (!closing && eq_ci(tag, "hr")) { append_char(out_page, '-'); append_char(out_page, '-'); begin_line(out_page); }
            i = end + 1u; pending_space = true; continue;
        }
        if (skip_raw) { ++i; continue; }
        if (html[i] == '&') {
            size_t used = 0; char decoded = decode_entity(html + i, length - i, &used);
            if (used) i += used; else ++i;
            if (in_title) {
                size_t n = 0; while (n + 1u < sizeof(out_page->title) && out_page->title[n]) ++n;
                if (n + 1u < sizeof(out_page->title)) { out_page->title[n] = decoded; out_page->title[n + 1u] = 0; }
            } else { if (pending_space) append_char(out_page, ' '); append_char(out_page, decoded); }
            pending_space = false; continue;
        }
        char ch = html[i++];
        if (in_title) {
            size_t n = 0; while (n + 1u < sizeof(out_page->title) && out_page->title[n]) ++n;
            if (n + 1u < sizeof(out_page->title)) out_page->title[n] = ch, out_page->title[n + 1u] = 0;
        } else if (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t') pending_space = true;
        else {
            if (pending_space) {
                append_char(out_page, ' ');
                if (in_anchor) {
                    size_t spaces = 0;
                    while (spaces + 1u < sizeof(active_link) && active_link[spaces]) ++spaces;
                    if (spaces > 0u && spaces + 1u < sizeof(active_link)) active_link[spaces] = ' ', active_link[spaces + 1u] = 0;
                }
            }
            append_char(out_page, ch);
            if (in_anchor) {
                size_t n = 0;
                while (n + 1u < sizeof(active_link) && active_link[n]) ++n;
                if (n + 1u < sizeof(active_link)) active_link[n] = ch, active_link[n + 1u] = 0;
            }
            pending_space = false;
        }
    }
    while (out_page->line_count > 1u && out_page->lines[out_page->line_count - 1u][0] == 0) --out_page->line_count;
    out_page->parsed = true;
    return true;
}

bool larativa_browser_parse_url(const char *url, larativa_browser_url_t *out_url) {
    if (!url || !out_url) return false;
    zero_bytes(out_url, sizeof(*out_url));
    const char *host = NULL;
    if (starts_with(url, 7u, "http://")) { out_url->secure = false; out_url->port = 80u; host = url + 7u; }
    else if (starts_with(url, 8u, "https://")) { out_url->secure = true; out_url->port = 443u; host = url + 8u; }
    else return false;
    size_t host_len = 0;
    while (host[host_len] && host[host_len] != '/' && host[host_len] != ':' && host[host_len] != '?' && host[host_len] != '#') ++host_len;
    if (host_len == 0u || host_len >= sizeof(out_url->host)) return false;
    copy_text(out_url->host, sizeof(out_url->host), host, host_len);
    size_t pos = host_len;
    if (host[pos] == ':') {
        ++pos; uint32_t port = 0; size_t digits = 0;
        while (host[pos] >= '0' && host[pos] <= '9') { port = port * 10u + (uint32_t)(host[pos++] - '0'); ++digits; if (port > 65535u) return false; }
        if (!digits || port == 0u || host[pos] == ':') return false;
        out_url->port = (uint16_t)port;
    }
    if (host[pos] == '?' || host[pos] == '#') return false;
    if (host[pos] == '/') copy_text(out_url->path, sizeof(out_url->path), host + pos, 127u);
    else out_url->path[0] = '/', out_url->path[1] = 0;
    return true;
}

bool larativa_browser_parse_http_response(const void *response, size_t length,
                                          uint16_t *out_status, size_t *out_body_offset) {
    if (!response || length < 12u) return false;
    const uint8_t *p = (const uint8_t *)response;
    if (!(p[0] == 'H' && p[1] == 'T' && p[2] == 'T' && p[3] == 'P' && p[4] == '/')) return false;
    size_t line_end = 0; while (line_end + 1u < length && !(p[line_end] == '\r' && p[line_end + 1u] == '\n')) ++line_end;
    if (line_end + 1u >= length) return false;
    size_t status_pos = 5u;
    while (status_pos < line_end && p[status_pos] != ' ') ++status_pos;
    while (status_pos < line_end && p[status_pos] == ' ') ++status_pos;
    if (status_pos + 2u >= line_end || p[status_pos] < '0' || p[status_pos] > '9' ||
        p[status_pos + 1u] < '0' || p[status_pos + 1u] > '9' ||
        p[status_pos + 2u] < '0' || p[status_pos + 2u] > '9') return false;
    uint16_t status = (uint16_t)((p[status_pos] - '0') * 100u + (p[status_pos + 1u] - '0') * 10u + (p[status_pos + 2u] - '0'));
    for (size_t i = line_end + 2u; i + 3u < length; ++i) {
        if (p[i] == '\r' && p[i + 1u] == '\n' && p[i + 2u] == '\r' && p[i + 3u] == '\n') {
            if (out_status) *out_status = status;
            if (out_body_offset) *out_body_offset = i + 4u;
            return true;
        }
    }
    return false;
}
