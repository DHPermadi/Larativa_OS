#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../kernel/browser/browser.h"
int main(void) {
    const char html[] = "<html><head><title>DHP &amp; LARATIVA</title><script>ignored()</script></head>"
        "<body><h1>Welcome</h1><p>Native browser test &lt;safe&gt;.</p>"
        "<a href=\"https://example.com/path\">Example Link</a></body></html>";
    larativa_browser_page_t page;
    assert(larativa_browser_parse_html(html, sizeof(html) - 1u, &page));
    assert(page.parsed && strcmp(page.title, "DHP & LARATIVA") == 0);
    assert(page.line_count >= 2 && strstr(page.lines[0], "Welcome") != NULL);
    assert(page.link_count == 1 && strcmp(page.link_href[0], "https://example.com/path") == 0);
    assert(strcmp(page.link_text[0], "Example Link") == 0);
    larativa_browser_url_t url;
    assert(larativa_browser_parse_url("https://example.com:8443/docs", &url));
    assert(url.secure && url.port == 8443 && strcmp(url.host, "example.com") == 0 && strcmp(url.path, "/docs") == 0);
    assert(!larativa_browser_parse_url("javascript:alert(1)", &url));
    assert(!larativa_browser_parse_url("https:///missing-host", &url));
    const char response[] = "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nTEST";
    uint16_t status = 0; size_t body = 0;
    assert(larativa_browser_parse_http_response(response, sizeof(response) - 1u, &status, &body));
    assert(status == 200 && body < sizeof(response) && memcmp(response + body, "TEST", 4) == 0);
    assert(!larativa_browser_parse_http_response("BAD\r\n\r\n", 8, NULL, NULL));
    puts("PASS: HTML subset, URL validation and HTTP response header parser");
    return 0;
}
