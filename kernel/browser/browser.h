#ifndef LARATIVA_BROWSER_H
#define LARATIVA_BROWSER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define LARATIVA_BROWSER_MAX_LINES 18u
#define LARATIVA_BROWSER_LINE_BYTES 72u
#define LARATIVA_BROWSER_MAX_LINKS 8u
#define LARATIVA_BROWSER_URL_BYTES 256u
typedef struct {
    char title[72];
    char lines[LARATIVA_BROWSER_MAX_LINES][LARATIVA_BROWSER_LINE_BYTES];
    uint32_t line_count;
    char link_text[LARATIVA_BROWSER_MAX_LINKS][40];
    char link_href[LARATIVA_BROWSER_MAX_LINKS][LARATIVA_BROWSER_URL_BYTES];
    uint32_t link_count;
    char current_url[LARATIVA_BROWSER_URL_BYTES];
    bool local_document;
    bool parsed;
} larativa_browser_page_t;
typedef struct {
    bool secure;
    char host[128];
    char path[128];
    uint16_t port;
} larativa_browser_url_t;
bool larativa_browser_parse_html(const char *html, size_t length, larativa_browser_page_t *out_page);
bool larativa_browser_parse_url(const char *url, larativa_browser_url_t *out_url);
bool larativa_browser_parse_http_response(const void *response, size_t length,
                                          uint16_t *out_status, size_t *out_body_offset);
bool larativa_browser_init(void);
bool larativa_browser_load_local(const char *vfs_path);
const larativa_browser_page_t *larativa_browser_get_page(void);
#endif
