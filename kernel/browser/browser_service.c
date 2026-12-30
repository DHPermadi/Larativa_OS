#include "browser.h"
#include "../fs/vfs.h"
#include "../include/larativa_kernel.h"

static larativa_browser_page_t g_page;
static uint8_t g_html_buffer[4096];
static const char g_welcome_html[] =
    "<!doctype html><html><head><title>LARATIVA Browser</title></head><body>"
    "<h1>Welcome to LARATIVA</h1><p>This is the native local HTML preview engine.</p>"
    "<h2>M8 Browser Foundation</h2><p>HTML text, headings, paragraphs and links are parsed by native code.</p>"
    "<p>Network navigation is not active yet. TCP, TLS and a NIC DMA driver are future milestones.</p>"
    "<a href=\"https://larativa.local/roadmap\">Browser roadmap</a></body></html>";

bool larativa_browser_init(void) {
    bool ok = larativa_browser_parse_html(g_welcome_html, sizeof(g_welcome_html) - 1u, &g_page);
    if (!ok) return false;
    const char url[] = "larativa://welcome";
    for (uint32_t i = 0; i < sizeof(url); ++i) g_page.current_url[i] = url[i];
    g_page.local_document = true;
    (void)larativa_browser_load_local("/tmp/home.html");
    larativa_serial_write("[BROWSER] Native HTML preview initialized; built-in local welcome page loaded.\n");
    larativa_serial_write("[BROWSER] URL/HTTP parsers available; live network navigation is not enabled in M8.\n");
    return true;
}

bool larativa_browser_load_local(const char *vfs_path) {
    if (!vfs_path) return false;
    uint64_t bytes_read = 0;
    if (!larativa_vfs_read(vfs_path, 0, g_html_buffer, sizeof(g_html_buffer) - 1u, &bytes_read) || bytes_read == 0u)
        return false;
    g_html_buffer[bytes_read] = 0;
    if (!larativa_browser_parse_html((const char *)g_html_buffer, (size_t)bytes_read, &g_page)) return false;
    size_t i = 0; while (vfs_path[i] && i + 1u < sizeof(g_page.current_url)) { g_page.current_url[i] = vfs_path[i]; ++i; }
    g_page.current_url[i] = 0;
    g_page.local_document = true;
    return true;
}

const larativa_browser_page_t *larativa_browser_get_page(void) { return g_page.parsed ? &g_page : 0; }
