// Route table web_route.h (FORMAL-02 wave 7, docs/web-server-seams-20261127.md 6.3, 7.2 B1/B2).
//
//   pio test -e native_web_route
//
// 1. Unit cases per row (exact match, case, trailing bytes, wrong method, selector forms).
// 2. Equivalence with today's router on the request corpus of test/test_web_diff/: for every corpus request the golden
//    record (profile "open") says which handler today's router ran; webRouteMatch must name the same handler. The
//    requests where it does not, only because of B1 (unknown path or method: today the scaffold or a branch of its
//    own, target 404/405), B2 (a non-exact match reaches a handler today), B3 (a request line webReqParse refuses:
//    target 400), ENV (build variant) or CORPUS (a request no browser sends), are listed in kDeltas below, each with
//    the B-ID and the reason. The test asserts the table is exact: no unlisted difference, no stale entry, and every
//    label agrees with the verdict of webReqParse (B3 and CORPUS rows are refused, all others parse WRQ_OK).
#include <unity.h>

#include "../support/repo_file.h"
#include "web_route.h"

#include <stdio.h>
#include <stdlib.h>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

void setUp(void) {}
void tearDown(void) {}

// ---------------------------------------------------------------------------------------------------- helpers

static WebSpan sp(const char *s)
{
    WebSpan r;
    r.p = s;
    r.n = (uint16_t)strlen(s);
    return r;
}

// route of "METHOD target HTTP/1.1": through webReqParse, as the dispatcher will
static uint8_t routeOf(const char *method, const char *target)
{
    std::string rl = std::string(method) + " " + target + " HTTP/1.1\r\n\r\n";
    WebReq rq;
    webReqParse(rl.data(), rl.size(), false, &rq);
    return webRouteMatch(rq.method, rq.path, rq.query);
}
static uint8_t G(const char *target) { return routeOf("GET", target); }

// ---------------------------------------------------------------------------------------------------- 1. unit

static void test_table_shape(void)
{
    uint8_t n = 0;
    const WebRouteDef *rows = webRouteRows(&n);
    TEST_ASSERT_EQUAL_UINT8(WEB_ROUTE_ROWS_FULL, n);
    // every route 1..WR_COUNT-1 has a row, no route has two rows with the same (path, key, val, method bit)
    bool seen[WR_COUNT];
    for (int i = 0; i < WR_COUNT; i++)
        seen[i] = false;
    for (uint8_t i = 0; i < n; i++)
    {
        TEST_ASSERT_TRUE(rows[i].route > WR_NONE && rows[i].route < WR_COUNT);
        TEST_ASSERT_FALSE_MESSAGE(seen[rows[i].route], rows[i].path);
        seen[rows[i].route] = true;
        TEST_ASSERT_TRUE(rows[i].methods != 0);
        TEST_ASSERT_EQUAL_CHAR('/', rows[i].path[0]);
        TEST_ASSERT_TRUE(strlen(rows[i].path) < WEB_ROUTE_STR_MAX);
        if (rows[i].key != NULL)
            TEST_ASSERT_TRUE(strlen(rows[i].key) < WEB_ROUTE_STR_MAX);
        if (rows[i].val != NULL)
            TEST_ASSERT_TRUE(strlen(rows[i].val) < WEB_ROUTE_STR_MAX);
        for (uint8_t j = 0; j < i; j++)
            TEST_ASSERT_FALSE_MESSAGE(strcmp(rows[i].path, rows[j].path) == 0 &&
                                          (rows[i].key == NULL) == (rows[j].key == NULL) &&
                                          (rows[i].key == NULL || strcmp(rows[i].key, rows[j].key) == 0) &&
                                          (rows[i].val == NULL) == (rows[j].val == NULL) &&
                                          (rows[i].val == NULL || strcmp(rows[i].val, rows[j].val) == 0) &&
                                          (rows[i].methods & rows[j].methods) != 0,
                                      rows[i].path);
    }
    for (int r = 1; r < WR_COUNT; r++)
        TEST_ASSERT_TRUE_MESSAGE(seen[r], "route without a row");
}

// each row hit by its own canonical request, with its own route
static void test_every_row_is_reachable(void)
{
    uint8_t n = 0;
    const WebRouteDef *rows = webRouteRows(&n);
    for (uint8_t i = 0; i < n; i++)
    {
        std::string target = rows[i].path;
        if (rows[i].key != NULL && rows[i].key[0] != 0)
        {
            target += "?";
            target += rows[i].key;
            if (rows[i].key[strlen(rows[i].key) - 1] != '=' && rows[i].val != NULL)
                target += "=";
            if (rows[i].val != NULL)
                target += rows[i].val;
        }
        const WebMethod m = (rows[i].methods & WRM_GET) ? WM_GET : WM_POST;
        std::string rl = std::string(m == WM_GET ? "GET" : "POST") + " " + target + " HTTP/1.1\r\n\r\n";
        WebReq rq;
        webReqParse(rl.data(), rl.size(), false, &rq);
        TEST_ASSERT_EQUAL_MESSAGE(rows[i].route, webRouteMatch(rq.method, rq.path, rq.query), target.c_str());
    }
}

static void test_scaffold_and_selectors(void)
{
    TEST_ASSERT_EQUAL(WR_SCAFFOLD, G("/"));
    TEST_ASSERT_EQUAL(WR_SCAFFOLD, G("/?")); // empty query
    TEST_ASSERT_EQUAL(WR_NONE, G("/?x=1"));  // B1: today the scaffold
    TEST_ASSERT_EQUAL(WR_NONE, G("/?&"));
    TEST_ASSERT_EQUAL(WR_PAGE_INFO, G("/?page=info"));
    TEST_ASSERT_EQUAL(WR_PAGE_INFO, G("/?page=info&x=1")); // the first pair decides, the rest is not read
    TEST_ASSERT_EQUAL(WR_NONE, G("/?x=1&page=info"));       // B2: not the first pair
    TEST_ASSERT_EQUAL(WR_NONE, G("/?page=infoX"));          // B2: trailing bytes
    TEST_ASSERT_EQUAL(WR_NONE, G("/?page=inf"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?page="));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?page"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?page=Info")); // case sensitive
    TEST_ASSERT_EQUAL(WR_NONE, G("/?Page=info"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?pageX=info"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?page=nosuchpage"));
    TEST_ASSERT_EQUAL(WR_PAGE_MCP23017, G("/?page=mcp23017"));
    TEST_ASSERT_EQUAL(WR_PAGE_REMOTE, G("/?page=remote"));
    TEST_ASSERT_EQUAL(WR_PAGE_NEIGHBOURS, G("/?page=neighbours&x=3"));
    // page names are not prefixes of each other in the table order that matters today (path / pins / position)
    TEST_ASSERT_EQUAL(WR_PAGE_PATH, G("/?page=path"));
    TEST_ASSERT_EQUAL(WR_PAGE_PINS, G("/?page=pins"));
    TEST_ASSERT_EQUAL(WR_PAGE_POSITION, G("/?page=position"));
    TEST_ASSERT_EQUAL(WR_PAGE_SETUP, G("/?page=setup"));
    TEST_ASSERT_EQUAL(WR_PAGE_WX, G("/?page=wx"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?page=wxx"));
}

// decision (a): a page-shaped request is answered with the login page whether the page is known or not
static bool shaped(const char *method, const char *target)
{
    std::string rl = std::string(method) + " " + target + " HTTP/1.1\r\n\r\n";
    WebReq rq;
    webReqParse(rl.data(), rl.size(), false, &rq);
    return webRouteIsPageShaped(rq.method, rq.path, rq.query);
}

static void test_page_shaped(void)
{
    // every table page is page-shaped, and so is a page the table does not know
    uint8_t n = 0;
    const WebRouteDef *rows = webRouteRows(&n);
    for (uint8_t i = 0; i < n; i++)
        if (rows[i].route >= WR_PAGE_BASE)
            TEST_ASSERT_TRUE_MESSAGE(shaped("GET", (std::string("/?page=") + rows[i].val).c_str()), rows[i].val);
    TEST_ASSERT_TRUE(shaped("GET", "/?page=nosuchpage"));
    TEST_ASSERT_TRUE(shaped("GET", "/?page="));
    TEST_ASSERT_TRUE(shaped("GET", "/?page"));
    TEST_ASSERT_TRUE(shaped("GET", "/?page=info&x=1"));
    TEST_ASSERT_TRUE(shaped("GET", "/?page&x=1"));
    TEST_ASSERT_TRUE(shaped("GET", "/?page=infoX")); // unknown page name: still page-shaped
    // not page-shaped: other method, other path, other first key
    TEST_ASSERT_FALSE(shaped("POST", "/?page=info"));
    TEST_ASSERT_FALSE(shaped("HEAD", "/?page=info"));
    TEST_ASSERT_FALSE(shaped("GET", "/x?page=info"));
    TEST_ASSERT_FALSE(shaped("GET", "/rmsend?page=info"));
    TEST_ASSERT_FALSE(shaped("GET", "/?x=1&page=info"));
    TEST_ASSERT_FALSE(shaped("GET", "/?pagex=info"));
    TEST_ASSERT_FALSE(shaped("GET", "/?Page=info"));
    TEST_ASSERT_FALSE(shaped("GET", "/"));
    TEST_ASSERT_FALSE(shaped("GET", "/?"));
    TEST_ASSERT_FALSE(shaped("GET", "/?login=x"));
    TEST_ASSERT_FALSE(shaped("GET", "/mc.js"));
    // a page route is page-shaped (the dispatcher never needs the helper for a known page, but it must not disagree)
    TEST_ASSERT_TRUE(shaped("GET", "/?page=setup") && G("/?page=setup") == WR_PAGE_SETUP);
    // spans of length 0 and a bad method value
    WebSpan e = sp("");
    TEST_ASSERT_FALSE(webRouteIsPageShaped(WM_GET, e, e));
    TEST_ASSERT_FALSE(webRouteIsPageShaped(WM_NONE, sp("/"), sp("page=info")));
    TEST_ASSERT_FALSE(webRouteIsPageShaped(200, sp("/"), sp("page=info")));
}

static void test_login_family(void)
{
    TEST_ASSERT_EQUAL(WR_LOGIN_NONCE, G("/?loginnonce"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?loginnonceX")); // B2
    TEST_ASSERT_EQUAL(WR_LOGIN, G("/?login=abc.def"));
    TEST_ASSERT_EQUAL(WR_LOGIN, G("/?login="));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?login")); // no '=': not the login route
    TEST_ASSERT_EQUAL(WR_LOGOUT, G("/?logout"));
    TEST_ASSERT_EQUAL(WR_LOGOUT, G("/?logout=1"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?logoutX")); // B2
    TEST_ASSERT_EQUAL(WR_LEGACY_PW, G("/?nodepassword"));
    TEST_ASSERT_EQUAL(WR_LEGACY_PW, G("/?nodepassword="));
    TEST_ASSERT_EQUAL(WR_LEGACY_PW, G("/?nodepassword=secret"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?nodepasswordX=1"));
    // B2 (decision d): today the scaffold (:1268 compares the whole line), now the one legacy route, handled as logout
    TEST_ASSERT_EQUAL(WR_LEGACY_PW, G("/?nodepassword&x=1"));
    TEST_ASSERT_EQUAL(WR_LEGACY_PW, G("/?nodepassword=&x=1"));
    TEST_ASSERT_EQUAL(WR_SENDMESSAGE, G("/?sendmessage&tocall=9999&message=hi"));
    TEST_ASSERT_EQUAL(WR_SENDMESSAGE, G("/?sendmessage"));
    TEST_ASSERT_EQUAL(WR_SENDMESSAGE, G("/?sendmessage=hi"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?sendmessagex"));
    TEST_ASSERT_EQUAL(WR_GETMESSAGES, G("/?getmessages"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?getmessagesX"));
}

static void test_exact_paths_and_case(void)
{
    TEST_ASSERT_EQUAL(WR_PIN_STATUS, G("/pinstatus"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/pinstatusX"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/pinstatu"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/PinStatus"));
    TEST_ASSERT_EQUAL(WR_NONE, G("pinstatus"));
    TEST_ASSERT_EQUAL(WR_NONE, G("//pinstatus"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/x/pinstatus"));
    TEST_ASSERT_EQUAL(WR_PIN_STATUS, G("/pinstatus?v=1")); // the query of a non-selector row is ignored
    TEST_ASSERT_EQUAL(WR_PIN_ASSIGN, G("/pinassign"));
    TEST_ASSERT_EQUAL(WR_GPIO_STATUS, G("/gpiostatus"));
    TEST_ASSERT_EQUAL(WR_AU_STATUS, G("/austatus"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/austatus/"));
    TEST_ASSERT_EQUAL(WR_SCREEN_RGB565, G("/screen.rgb565"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/screen.rgb565x"));
    TEST_ASSERT_EQUAL(WR_SCREEN_OLED, G("/screen.oled"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/screen.oledx"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/screenXoled")); // '.' is a literal byte, not a wildcard
    TEST_ASSERT_EQUAL(WR_ASSET_CSS, G("/mc.css?v=c9cedb8b"));
    TEST_ASSERT_EQUAL(WR_ASSET_JS, G("/mc.js"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/mc.jsX"));
    TEST_ASSERT_EQUAL(WR_ASSET_RMJS, G("/mcrm.js?v=1"));
    TEST_ASSERT_EQUAL(WR_ASSET_AUJS, G("/mcau.js"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/mc.JS"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/favicon.ico"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/ota/state"));
    TEST_ASSERT_EQUAL(WR_NONE, G(""));
    TEST_ASSERT_EQUAL(WR_NONE, G("/index.html"));
}

static void test_api_prefix_rows_keep_the_trailing_slash(void)
{
    TEST_ASSERT_EQUAL(WR_SETPARAM, G("/setparam/?display=on"));
    TEST_ASSERT_EQUAL(WR_SETPARAM, G("/setparam/"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/setparam"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/setparam/x/?a=b"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/SETPARAM/?a=b"));
    TEST_ASSERT_EQUAL(WR_GETPARAM, G("/getparam/?gateway"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/getparam?gateway"));
    TEST_ASSERT_EQUAL(WR_CALLFUNCTION, G("/callfunction/?sendpos=1"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/callfunction?sendpos=1"));
    // a route token in a query value never changes the route
    TEST_ASSERT_EQUAL(WR_NONE, G("/x?r=/setparam/?a=b"));
    TEST_ASSERT_EQUAL(WR_SCAFFOLD, G("/"));
    TEST_ASSERT_EQUAL(WR_NONE, G("/?r=/callfunction/"));
}

static void test_method_masks(void)
{
    TEST_ASSERT_EQUAL(WR_RM_SEND, routeOf("POST", "/rmsend"));
    TEST_ASSERT_EQUAL(WR_SENDMESSAGE_POST, routeOf("POST", "/sendmessage"));
    TEST_ASSERT_NOT_EQUAL(WR_SENDMESSAGE_POST, routeOf("GET", "/sendmessage"));
    TEST_ASSERT_EQUAL_UINT8(WRF_BODY | WRF_STATE, webRouteFlags(WR_SENDMESSAGE_POST));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("GET", "/rmsend")); // B1: today a 405 branch
    TEST_ASSERT_EQUAL(WR_RM_PASSWD, routeOf("POST", "/rmpasswd"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("GET", "/rmpasswd"));
    TEST_ASSERT_EQUAL(WR_WEB_PASSWD, routeOf("POST", "/rmwebpwd"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("GET", "/rmwebpwd"));
    TEST_ASSERT_EQUAL(WR_RM_NODES_GET, routeOf("GET", "/rmnodes"));
    TEST_ASSERT_EQUAL(WR_RM_NODES_POST, routeOf("POST", "/rmnodes"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("HEAD", "/rmnodes"));
    TEST_ASSERT_EQUAL(WR_RM_STATUS, routeOf("GET", "/rmstatus"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("POST", "/rmstatus"));
    TEST_ASSERT_EQUAL(WR_RM_HEARD, routeOf("GET", "/rmheard"));
    TEST_ASSERT_EQUAL(WR_CONFIG_GET, routeOf("GET", "/config.json"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("POST", "/config.json"));
    TEST_ASSERT_EQUAL(WR_CONFIG_POST, routeOf("POST", "/config"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("GET", "/config"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("OPTIONS", "/"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("OPTIONS", "/setparam/?a=b"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("DELETE", "/"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("POST", "/"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("POST", "/?page=info"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("get", "/"));
    TEST_ASSERT_EQUAL(WR_NONE, routeOf("", "/"));
    TEST_ASSERT_EQUAL(WR_NONE, webRouteMatch(WM_NONE, sp("/"), sp("")));
    TEST_ASSERT_EQUAL(WR_NONE, webRouteMatch(200, sp("/"), sp(""))); // out-of-range method value
}

static void test_span_edges(void)
{
    // the span is not NUL terminated: bytes after n are not read
    const char buf[] = "/pinstatusX";
    WebSpan p;
    p.p = buf;
    p.n = 10;
    WebSpan q;
    q.p = "";
    q.n = 0;
    TEST_ASSERT_EQUAL(WR_PIN_STATUS, webRouteMatch(WM_GET, p, q));
    p.n = 11;
    TEST_ASSERT_EQUAL(WR_NONE, webRouteMatch(WM_GET, p, q));
    // selector bytes after n are not read either
    const char qb[] = "page=infoX";
    WebSpan pq;
    pq.p = qb;
    pq.n = 9;
    WebSpan root = sp("/");
    TEST_ASSERT_EQUAL(WR_PAGE_INFO, webRouteMatch(WM_GET, root, pq));
    pq.n = 10;
    TEST_ASSERT_EQUAL(WR_NONE, webRouteMatch(WM_GET, root, pq));
    // a path longer than the literal bound
    char big[400];
    memset(big, 'a', sizeof(big));
    big[0] = '/';
    WebSpan bp;
    bp.p = big;
    bp.n = (uint16_t)sizeof(big);
    TEST_ASSERT_EQUAL(WR_NONE, webRouteMatch(WM_GET, bp, q));
    // an embedded NUL in the path is a byte like any other
    WebSpan nul;
    nul.p = "/pinstatus\0X";
    nul.n = 12;
    TEST_ASSERT_EQUAL(WR_NONE, webRouteMatch(WM_GET, nul, q));
}

static void test_flags(void)
{
    TEST_ASSERT_EQUAL_UINT8(WRF_PAGE, webRouteFlags(WR_PAGE_INFO));
    TEST_ASSERT_EQUAL_UINT8(WRF_PAGE, webRouteFlags(WR_PAGE_REMOTE));
    TEST_ASSERT_EQUAL_UINT8(WRF_NO_AUTH, webRouteFlags(WR_ASSET_JS));
    TEST_ASSERT_EQUAL_UINT8(WRF_NO_AUTH, webRouteFlags(WR_LOGIN_NONCE));
    TEST_ASSERT_EQUAL_UINT8(WRF_NO_AUTH | WRF_STATE, webRouteFlags(WR_LOGIN));
    TEST_ASSERT_EQUAL_UINT8(WRF_BODY | WRF_STATE, webRouteFlags(WR_RM_SEND));
    TEST_ASSERT_EQUAL_UINT8(WRF_BODY | WRF_STATE, webRouteFlags(WR_CONFIG_POST));
    TEST_ASSERT_EQUAL_UINT8(0, webRouteFlags(WR_RM_NODES_GET));
    TEST_ASSERT_EQUAL_UINT8(0, webRouteFlags(WR_NONE));
    TEST_ASSERT_EQUAL_UINT8(0, webRouteFlags(WR_COUNT));
}

// WRF_STATE mirrors webGuardIsStateChanging: for the canonical request of every row, the guard says "state changing"
// exactly when the row has WRF_STATE (a POST always is)
static void test_state_flag_mirrors_the_guard(void)
{
    uint8_t n = 0;
    const WebRouteDef *rows = webRouteRows(&n);
    for (uint8_t i = 0; i < n; i++)
    {
        std::string target = rows[i].path;
        if (rows[i].key != NULL && rows[i].key[0] != 0)
        {
            target += "?";
            target += rows[i].key;
            if (rows[i].key[strlen(rows[i].key) - 1] != '=' && rows[i].val != NULL)
                target += "=";
            if (rows[i].val != NULL)
                target += rows[i].val;
        }
        const bool post = (rows[i].methods & WRM_POST) != 0;
        const bool guard = webGuardIsStateChanging(target.c_str(), post);
        TEST_ASSERT_EQUAL_MESSAGE(guard ? 1 : 0, (rows[i].flags & WRF_STATE) ? 1 : 0, target.c_str());
    }
}

// ---------------------------------------------------------------------------------- decision core (B2, wave 7b)

// the decision of a parsed request as webRouteDecide (web_functions.cpp) gathers it: parse, table, page shape, refusal
struct Dec
{
    uint8_t route;
    uint8_t allow;
    bool page_shaped;
};
static Dec decideLine(const std::string &rl, uint8_t built)
{
    WebReq rq;
    const bool parsed = webReqParse(rl.data(), rl.size(), false, &rq) == WRQ_OK;
    Dec d = {WR_NONE, 0, false};
    uint8_t table = WR_NONE, refusal = WRD_NOT_FOUND;
    if (parsed)
    {
        table = webRouteMatch(rq.method, rq.path, rq.query);
        d.page_shaped = webRouteIsPageShaped(rq.method, rq.path, rq.query);
        refusal = webRouteRefusal(rq.path, rq.query, built, &d.allow);
    }
    d.route = webRouteDecideCore(parsed, table, d.page_shaped, refusal, built);
    return d;
}
static Dec decideOf(const char *method, const char *target, uint8_t built)
{
    return decideLine(std::string(method) + " " + target + " HTTP/1.1\r\n\r\n", built);
}

// the decision rules of webRouteDecideCore, with every feature built (a route that is not built is the next test)
static void test_decide_core_b1_rules(void)
{
    // the 404-page id continues the table numbering, the decision ids follow it
    TEST_ASSERT_EQUAL_UINT8(WR_COUNT, WRL_PAGE_UNKNOWN);
    TEST_ASSERT_EQUAL_UINT8(WR_COUNT + 1, WRD_NOT_FOUND);
    TEST_ASSERT_EQUAL_UINT8(WR_COUNT + 4, WRD_UNAUTH);
    // a table route goes to the table, page-shaped or not
    TEST_ASSERT_EQUAL_UINT8(WR_PAGE_INFO, webRouteDecideCore(true, WR_PAGE_INFO, true, WRD_NOT_FOUND, WRB_ALL));
    TEST_ASSERT_EQUAL_UINT8(WR_RM_SEND, webRouteDecideCore(true, WR_RM_SEND, false, WRD_NOT_FOUND, WRB_ALL));
    // GET / is the scaffold, GET /?x=1 is a 404 (never the scaffold)
    TEST_ASSERT_EQUAL_UINT8(WR_SCAFFOLD, decideOf("GET", "/", WRB_ALL).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideOf("GET", "/?x=1", WRB_ALL).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideOf("GET", "/favicon.ico", WRB_ALL).route);
    // a loose match of the old router (Referer, query value, longer path) is a 404
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteDecideCore(true, WR_NONE, false, WRD_NOT_FOUND, WRB_ALL));
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideOf("GET", "/setparam/x/1x", WRB_ALL).route);
    // page-shaped with an unknown page: the 404 page
    TEST_ASSERT_EQUAL_UINT8(WRL_PAGE_UNKNOWN, decideOf("GET", "/?page=nosuch", WRB_ALL).route);
    TEST_ASSERT_EQUAL_UINT8(WRL_PAGE_UNKNOWN, decideOf("GET", "/?page=", WRB_ALL).route);
    TEST_ASSERT_EQUAL_UINT8(WRL_PAGE_UNKNOWN, decideOf("GET", "/?page", WRB_ALL).route);
    // an exact row for another method: 405 with the union of the rows' masks (HEAD is in no mask)
    Dec d = decideOf("GET", "/rmsend", WRB_ALL); // the generic 405 (B1), not the old router's own 405 branch
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, d.route);
    TEST_ASSERT_EQUAL_UINT8(WRM_POST, d.allow);
    d = decideOf("POST", "/rmstatus", WRB_ALL);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, d.route);
    TEST_ASSERT_EQUAL_UINT8(WRM_GET, d.allow);
    d = decideOf("GET", "/config", WRB_ALL);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, d.route);
    TEST_ASSERT_EQUAL_UINT8(WRM_POST, d.allow);
    d = decideOf("HEAD", "/?page=info", WRB_ALL); // not page-shaped (GET only), the page row says GET
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, d.route);
    TEST_ASSERT_EQUAL_UINT8(WRM_GET, d.allow);
    d = decideOf("HEAD", "/rmsend", WRB_ALL);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, d.route);
    TEST_ASSERT_EQUAL_UINT8(WRM_POST, d.allow);
    d = decideOf("POST", "/", WRB_ALL);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, d.route);
    TEST_ASSERT_EQUAL_UINT8(WRM_GET, d.allow);
    d = decideOf("PUT", "/rmnodes", WRB_ALL); // two rows: GET and POST
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, d.route);
    TEST_ASSERT_EQUAL_UINT8(WRM_GET | WRM_POST, d.allow);
    d = decideOf("HEAD", "/rmnodes", WRB_ALL);
    TEST_ASSERT_EQUAL_UINT8(WRM_GET | WRM_POST, d.allow);
    // an unknown path with another method is a 404, not a 405
    d = decideOf("POST", "/nosuch", WRB_ALL);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, d.route);
    TEST_ASSERT_EQUAL_UINT8(0, d.allow);
    // a refused parse never routes to a handler: it is a 400 before the router, and the route reads WRD_NOT_FOUND
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteDecideCore(false, WR_NONE, false, WRD_NOT_FOUND, WRB_ALL));
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteDecideCore(false, WR_PAGE_INFO, true, WRD_NOT_ALLOWED, WRB_ALL));
    // real unparsed requests (no version, bad version)
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideLine("GET /?page=info\r\n\r\n", WRB_ALL).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideLine("GET /rmsend\r\n\r\n", WRB_ALL).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideLine("GET /nosuch HTTP/9.9\r\n\r\n", WRB_ALL).route);
}

// REGRESSION (wave 7b step 2 rework): a table route whose feature is not compiled into the build is answered like
// WR_NONE (web_route.h). This env defines none of the feature macros.
#if defined(ESP32) || defined(ENABLE_MSGSTORE) || OLED_SHOT_WEB || INSTRUMENT_ENABLED
#error "native_web_route must define none of ESP32, ENABLE_MSGSTORE, OLED_SHOT_WEB, INSTRUMENT_ENABLED"
#endif
static void test_decide_core_unbuilt_route_is_none(void)
{
    // classic ESP32 without ENABLE_MSGSTORE: GET /?page=mailbox is the 404 page (page-shaped, as before)
    TEST_ASSERT_EQUAL_UINT8(WRL_PAGE_UNKNOWN, decideOf("GET", "/?page=mailbox", 0).route);
    TEST_ASSERT_EQUAL_UINT8(WR_PAGE_MAILBOX, decideOf("GET", "/?page=mailbox", WRB_MSGSTORE).route);
    // the other guarded routes: no built row at all, so a 404 JSON (also for another method: no row, no 405)
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideOf("GET", "/austatus", 0).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideOf("POST", "/austatus", 0).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideOf("GET", "/screen.rgb565", 0).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideOf("GET", "/screen.oled", 0).route);
    TEST_ASSERT_EQUAL_UINT8(WR_AU_STATUS, decideOf("GET", "/austatus", WRB_ESP32).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, decideOf("POST", "/austatus", WRB_ESP32).route);
    // WEBUI-EXT-APRSWX B.6: GET /aprswxpreview, ESP32 only, behind the login (flags 0), GET only
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, decideOf("GET", "/aprswxpreview", 0).route);
    TEST_ASSERT_EQUAL_UINT8(WR_APRSWX_PREVIEW, decideOf("GET", "/aprswxpreview", WRB_ESP32).route);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, decideOf("POST", "/aprswxpreview", WRB_ESP32).route);
    TEST_ASSERT_EQUAL_UINT8(0, webRouteFlags(WR_APRSWX_PREVIEW));
    // not built and a loose legacy match: a 404 as for any unmatched path
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteDecideCore(true, WR_AU_STATUS, false, WRD_NOT_FOUND, 0));
}

// B1 classifier: 404 vs 405 and the allowed-method mask, built rows only
static void test_refusal_classifier(void)
{
    uint8_t allow = 0xFF;
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteRefusal(sp("/nosuch"), sp(""), WRB_ALL, &allow));
    TEST_ASSERT_EQUAL_UINT8(0, allow);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteRefusal(sp("/"), sp("x=1"), WRB_ALL, NULL)); // allow may be NULL
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteRefusal(sp("/RMSEND"), sp(""), WRB_ALL, &allow)); // case-sensitive
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, webRouteRefusal(sp("/rmsend"), sp(""), WRB_ALL, &allow));
    TEST_ASSERT_EQUAL_UINT8(WRM_POST, allow);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, webRouteRefusal(sp("/rmnodes"), sp(""), WRB_ALL, &allow));
    TEST_ASSERT_EQUAL_UINT8(WRM_GET | WRM_POST, allow);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, webRouteRefusal(sp("/"), sp(""), WRB_ALL, &allow));
    TEST_ASSERT_EQUAL_UINT8(WRM_GET, allow);
    // a not built row is no row
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteRefusal(sp("/austatus"), sp(""), 0, &allow));
    TEST_ASSERT_EQUAL_UINT8(0, allow);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, webRouteRefusal(sp("/austatus"), sp(""), WRB_ESP32, &allow));
    TEST_ASSERT_EQUAL_UINT8(WRM_GET, allow);
    // every refusal of a path with a built row agrees with webRouteExactOther
    TEST_ASSERT_EQUAL(webRouteExactOther(sp("/rmsend"), sp(""), 0), webRouteRefusal(sp("/rmsend"), sp(""), 0, NULL) == WRD_NOT_ALLOWED);
}

// the Allow header: one method, several, the empty mask, a buffer that is too small (never truncated)
static void test_format_allow(void)
{
    char b[64];
    memset(b, 'x', sizeof(b));
    TEST_ASSERT_EQUAL_size_t(11, webRouteFormatAllow(b, sizeof(b), WRM_POST));
    TEST_ASSERT_EQUAL_STRING("Allow: POST", b);
    TEST_ASSERT_EQUAL_size_t(10, webRouteFormatAllow(b, sizeof(b), WRM_GET));
    TEST_ASSERT_EQUAL_STRING("Allow: GET", b);
    TEST_ASSERT_EQUAL_size_t(16, webRouteFormatAllow(b, sizeof(b), WRM_GET | WRM_POST));
    TEST_ASSERT_EQUAL_STRING("Allow: GET, POST", b);
    const uint8_t all = (uint8_t)((1u << WM_GET) | (1u << WM_POST) | (1u << WM_HEAD) | (1u << WM_OPTIONS));
    TEST_ASSERT_EQUAL_size_t(31, webRouteFormatAllow(b, sizeof(b), all));
    TEST_ASSERT_EQUAL_STRING("Allow: GET, POST, HEAD, OPTIONS", b);
    TEST_ASSERT_EQUAL_size_t(0, webRouteFormatAllow(b, sizeof(b), 0));
    TEST_ASSERT_EQUAL_CHAR(0, b[0]);
    // exact fit and one byte short
    TEST_ASSERT_EQUAL_size_t(11, webRouteFormatAllow(b, 12, WRM_POST));
    TEST_ASSERT_EQUAL_STRING("Allow: POST", b);
    memset(b, 'x', sizeof(b));
    TEST_ASSERT_EQUAL_size_t(0, webRouteFormatAllow(b, 11, WRM_POST));
    TEST_ASSERT_EQUAL_CHAR(0, b[0]);
    TEST_ASSERT_EQUAL_size_t(0, webRouteFormatAllow(b, 15, WRM_GET | WRM_POST)); // needs 17
    TEST_ASSERT_EQUAL_CHAR(0, b[0]);
    TEST_ASSERT_EQUAL_size_t(0, webRouteFormatAllow(b, 1, WRM_GET));
    TEST_ASSERT_EQUAL_CHAR(0, b[0]);
    TEST_ASSERT_EQUAL_size_t(0, webRouteFormatAllow(b, 0, WRM_GET));
    TEST_ASSERT_EQUAL_size_t(0, webRouteFormatAllow(NULL, 8, WRM_GET));
    // the longest real answer fits the dispatcher's 40-byte buffer
    char h[40];
    TEST_ASSERT_EQUAL_size_t(31, webRouteFormatAllow(h, sizeof(h), all));
}

// no session (a password is set): the gate of a parsed request, every branch (decision (a), B1)
static void test_no_session_gate(void)
{
    const uint8_t B = WRB_ALL;
    const char *pages[] = {"/?page=info", "/?page=nosuch", "/?page=", "/?page", "/?page=info&x=1", "/?page=mailbox"};
    for (const char *t : pages) // page-shaped: the login page, known or unknown
    {
        const Dec d = decideOf("GET", t, B);
        TEST_ASSERT_TRUE_MESSAGE(d.page_shaped, t);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(WRD_LOGIN_PAGE, webRouteNoSession(d.page_shaped, d.route), t);
    }
    // unbuilt page: still the login page
    Dec d = decideOf("GET", "/?page=mailbox", 0);
    TEST_ASSERT_EQUAL_UINT8(WRD_LOGIN_PAGE, webRouteNoSession(d.page_shaped, d.route));
    // GET /: the login scaffold
    d = decideOf("GET", "/", B);
    TEST_ASSERT_EQUAL_UINT8(WR_SCAFFOLD, webRouteNoSession(d.page_shaped, d.route));
    // a built table route: 401
    const char *routes[] = {"/rmstatus", "/pinstatus", "/config.json", "/getparam/?gateway", "/?getmessages", "/setparam/?a=1", "/callfunction/?x=1"};
    for (const char *t : routes)
    {
        d = decideOf("GET", t, B);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(WRD_UNAUTH, webRouteNoSession(d.page_shaped, d.route), t);
    }
    d = decideOf("POST", "/rmsend", B);
    TEST_ASSERT_EQUAL_UINT8(WRD_UNAUTH, webRouteNoSession(d.page_shaped, d.route));
    // other method of a known path (HEAD included): 405 + Allow; unknown path: 404; unbuilt route: 404
    d = decideOf("GET", "/rmsend", B);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, webRouteNoSession(d.page_shaped, d.route));
    d = decideOf("HEAD", "/?page=info", B);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_ALLOWED, webRouteNoSession(d.page_shaped, d.route));
    TEST_ASSERT_EQUAL_UINT8(WRM_GET, d.allow);
    d = decideOf("GET", "/nosuch", B);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteNoSession(d.page_shaped, d.route));
    d = decideOf("GET", "/?x=1", B);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteNoSession(d.page_shaped, d.route));
    d = decideOf("GET", "/austatus", 0);
    TEST_ASSERT_EQUAL_UINT8(WRD_NOT_FOUND, webRouteNoSession(d.page_shaped, d.route));
}

// every route is built when every feature is on; each feature switches exactly its routes
static void test_built_for_flags(void)
{
    for (uint8_t r = 0; r < WR_COUNT; r++)
        TEST_ASSERT_TRUE_MESSAGE(webRouteBuiltFor(r, true, true, true, true), "all features on");
    for (uint8_t r = 0; r < WR_COUNT; r++)
    {
        const bool esp32 = (r == WR_ASSET_AUJS || r == WR_AU_STATUS || r == WR_APRSWX_PREVIEW);
        TEST_ASSERT_EQUAL_MESSAGE(esp32 ? 1 : 0, webRouteBuiltFor(r, false, true, true, true) ? 0 : 1, "esp32 off");
        TEST_ASSERT_EQUAL_MESSAGE(r == WR_PAGE_MAILBOX ? 1 : 0, webRouteBuiltFor(r, true, false, true, true) ? 0 : 1, "msgstore off");
        TEST_ASSERT_EQUAL_MESSAGE(r == WR_SCREEN_OLED ? 1 : 0, webRouteBuiltFor(r, true, true, false, true) ? 0 : 1, "oled off");
        TEST_ASSERT_EQUAL_MESSAGE(r == WR_SCREEN_RGB565 ? 1 : 0, webRouteBuiltFor(r, true, true, true, false) ? 0 : 1, "rgb565 off");
    }
}

// an empty feature mask: exactly the six guarded routes are not built
static void test_built_in_this_env(void)
{
    for (uint8_t r = 0; r < WR_COUNT; r++)
    {
        const bool guarded = (r == WR_ASSET_AUJS || r == WR_AU_STATUS || r == WR_APRSWX_PREVIEW || r == WR_PAGE_MAILBOX ||
                              r == WR_SCREEN_OLED || r == WR_SCREEN_RGB565);
        TEST_ASSERT_EQUAL_MESSAGE(guarded ? 0 : 1, webRouteBuiltMask(r, 0) ? 1 : 0, "built with no feature in the mask");
        TEST_ASSERT_TRUE_MESSAGE(webRouteBuiltMask(r, WRB_ALL), "built with every feature in the mask");
    }
}

// an exact row of another method only counts when its handler is built
static void test_exact_other_ignores_unbuilt_rows(void)
{
    TEST_ASSERT_TRUE(webRouteExactOther(sp("/rmnodes"), sp(""), 0));            // GET and POST rows, both built
    TEST_ASSERT_TRUE(webRouteExactOther(sp("/"), sp("page=info"), 0));          // GET row
    TEST_ASSERT_FALSE(webRouteExactOther(sp("/nosuch"), sp(""), 0));            // no row at all
    TEST_ASSERT_FALSE(webRouteExactOther(sp("/austatus"), sp(""), 0));          // the only row is WR_AU_STATUS, not built here
    TEST_ASSERT_FALSE(webRouteExactOther(sp("/"), sp("page=mailbox"), 0));      // WR_PAGE_MAILBOX, not built here
    TEST_ASSERT_FALSE(webRouteExactOther(sp("/screen.oled"), sp(""), 0));       // WR_SCREEN_OLED, not built here
}

// The feature mask of webRouteDecide mirrors the #if lines of the router switch (and of deliver_web_asset): read
// web_functions.cpp, check that each guarded case sits right behind its guard line, that the switch carries no other guard,
// and that web_route.h spells every guard line.
static std::vector<std::string> linesOf(const std::string &text)
{
    std::vector<std::string> v;
    std::istringstream in(text);
    std::string l;
    while (std::getline(in, l))
    {
        const size_t a = l.find_first_not_of(" \t");
        const size_t b = l.find_last_not_of(" \t\r");
        v.push_back(a == std::string::npos ? std::string() : l.substr(a, b - a + 1));
    }
    return v;
}
static void test_built_guards_mirror_the_switch(void)
{
    const std::vector<std::string> wf = linesOf(repo_slurp("src/web_functions/web_functions.cpp"));
    const std::string route_h = repo_slurp("src/web_functions/web_route.h");
    struct G2
    {
        const char *case_line;
        const char *guard;
        const char *bit; // the mask line right after the guard in webRouteDecide
    };
    static const G2 guarded[] = {
        {"case WR_AU_STATUS:", "#if defined(ESP32)", "| WRB_ESP32"},
        {"case WR_SCREEN_RGB565:", "#if INSTRUMENT_ENABLED && (defined(BOARD_T_DECK) || defined(BOARD_T_DECK_PLUS))", "| WRB_RGB565"},
        {"case WR_SCREEN_OLED:", "#if OLED_SHOT_WEB", "| WRB_OLED_SHOT"},
        {"case WR_PAGE_MAILBOX:", "#if defined(ENABLE_MSGSTORE)", "| WRB_MSGSTORE"},
    };
    size_t sw = wf.size(), end = wf.size();
    for (size_t i = 0; i < wf.size(); i++)
    {
        if (sw == wf.size() && wf[i].find("switch (web_verdict.route)") == 0)
            sw = i;
        if (sw != wf.size() && i > sw && wf[i].find("default: // WR_SCAFFOLD") == 0)
        {
            end = i;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(end < wf.size(), "router switch not found in web_functions.cpp");
    size_t mask_at = wf.size(), mask_end = wf.size();
    for (size_t i = 0; i < wf.size(); i++)
        if (wf[i].find("static constexpr uint8_t built = 0") == 0)
        {
            mask_at = i;
            for (size_t j = i; j < wf.size(); j++)
                if (wf[j] == ";")
                {
                    mask_end = j;
                    break;
                }
            break;
        }
    TEST_ASSERT_TRUE_MESSAGE(mask_end < wf.size(), "feature mask of webRouteDecide not found");
    // web_route.h must not read a build macro (include-order trap)
    for (const std::string &l : linesOf(route_h))
        if (l.compare(0, 3, "#if") == 0 || l.compare(0, 5, "#elif") == 0)
            TEST_ASSERT_TRUE_MESSAGE(l.find("ESP32") == std::string::npos && l.find("OLED_SHOT_WEB") == std::string::npos &&
                                         l.find("ENABLE_MSGSTORE") == std::string::npos && l.find("INSTRUMENT_ENABLED") == std::string::npos,
                                     (std::string("web_route.h reads a feature macro: ") + l).c_str());
    size_t guards = 0;
    for (size_t i = sw; i < end; i++)
        if (wf[i].find("#if") == 0)
            guards++;
    TEST_ASSERT_EQUAL_MESSAGE((int)(sizeof(guarded) / sizeof(guarded[0])), (int)guards, "router switch: a guard the feature mask does not know");
    for (const G2 &g : guarded)
    {
        size_t at = wf.size();
        for (size_t i = sw; i < end; i++)
            if (wf[i].find(g.case_line) == 0)
                at = i;
        TEST_ASSERT_TRUE_MESSAGE(at < wf.size(), g.case_line);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(g.guard, wf[at - 1].c_str(), g.case_line);
        // the same guard feeds the feature mask in webRouteDecide (after every include of web_functions.cpp)
        bool in_mask = false;
        for (size_t i = mask_at; i + 1 < mask_end; i++)
            in_mask = in_mask || (wf[i] == g.guard && wf[i + 1] == g.bit); // the guard sets its own bit
        TEST_ASSERT_TRUE_MESSAGE(in_mask, (std::string("feature mask in webRouteDecide lacks: ") + g.guard).c_str());
    }
    // /mcau.js: the asset branch of deliver_web_asset
    size_t au = wf.size();
    for (size_t i = 0; i < wf.size(); i++)
        if (wf[i].find("else if (req.startsWith(\"GET /mcau.js\"))") == 0)
            au = i;
    TEST_ASSERT_TRUE_MESSAGE(au < wf.size() && au > 0, "GET /mcau.js asset branch not found");
    TEST_ASSERT_EQUAL_STRING("#if defined(ESP32)", wf[au - 1].c_str());
}

// ---------------------------------------------------------------------------------------- 2. corpus equivalence

static const char *const kCorpusDir = "test/test_web_diff/corpus/";
static const char *const kGoldenDir = "test/test_web_diff/golden/";

// the handler class the golden record shows for today's router, or a "skip:" reason when the request never reached the
// router (guard 403, 431, 503, nothing written) or left no evidence of a handler
static bool startsWith(const std::string &s, const char *p) { return s.compare(0, strlen(p), p) == 0; }
static bool has(const std::string &s, const char *p) { return s.find(p) != std::string::npos; }

static std::string openProfile(const std::string &golden)
{
    const std::string head = "== profile open\n";
    size_t a = golden.find(head);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, "golden without profile open");
    a += head.size();
    size_t b = golden.find("== profile ", a);
    return golden.substr(a, b == std::string::npos ? std::string::npos : b - a);
}

static std::string handlerClass(const std::string &name)
{
    static const struct
    {
        const char *trace;
        const char *cls;
    } map[] = {
        {"deliver_scaffold", "scaffold"},        {"sub_page_unknown", "page_unknown"},
        {"sub_rm_send", "rm_send"},              {"sub_rm_status", "rm_status"},
        {"sub_rm_passwd", "rm_passwd"},          {"sub_web_passwd", "web_passwd"},
        {"sub_rm_nodes_get", "rm_nodes_get"},    {"sub_rm_nodes_post", "rm_nodes_post"},
        {"sub_rm_heard", "rm_heard"},            {"sub_pin_status", "pin_status"},
        {"sub_pin_assign", "pin_assign"},        {"sub_gpio_status", "gpio_status"},
        {"sub_au_status", "au_status"},          {"sub_screen_oled", "screen_oled"},
        {"sub_screen_rgb565", "screen_rgb565"},  {"webFunctionCall", "callfunction"},
        {"msgstore", "callfunction"},            {"sendMessage", "sendmessage"},
        {"sub_content_messages", "getmessages"}, {"webSetup_setParam", "setparam"},
        {"webSetup_getParam", "getparam"},       {"sub_config_download", "config_get"},
        {"sub_config_upload", "config_post"},
    };
    const std::string o = openProfile(repo_slurp((std::string(kGoldenDir) + name + ".txt").c_str()));
    const size_t t0 = o.find("trace:\n");
    const size_t t1 = o.find("serial:");
    TEST_ASSERT_TRUE(t0 != std::string::npos && t1 != std::string::npos);
    std::istringstream tr(o.substr(t0 + 7, t1 - t0 - 7));
    for (std::string l; std::getline(tr, l);)
    {
        size_t i = 0;
        while (i < l.size() && l[i] == ' ')
            i++;
        l = l.substr(i);
        if (l.empty() || startsWith(l, "webTxBeginChunked") || startsWith(l, "setMsgOrigin"))
            continue;
        if (startsWith(l, "sub_page_"))
        {
            std::string p = l.substr(9);
            p = p.substr(0, p.find_first_of(" ("));
            return p == "unknown" ? "page_unknown" : "page:" + p;
        }
        for (size_t k = 0; k < sizeof(map) / sizeof(map[0]); k++)
            if (startsWith(l, map[k].trace))
                return map[k].cls;
        return "skip:unmapped trace " + l;
    }
    // no handler in the trace: classify by what was written
    if (has(o, "out: 0 bytes"))
        return "skip:nothing written";
    if (has(o, "Content-Encoding: gzip"))
    {
        if (has(o, "| CSS"))
            return "asset:css";
        if (has(o, "| JS"))
            return "asset:js";
        if (has(o, "| RM"))
            return "asset:rm";
        if (has(o, "| AU"))
            return "asset:au";
        return "skip:unknown asset";
    }
    if (has(o, "HTTP/1.1 403 Forbidden") && has(o, "\"err\":\"forbidden\""))
        return "skip:guard 403";
    if (has(o, "HTTP/1.1 431 "))
        return "skip:431";
    if (has(o, "HTTP/1.1 503 "))
        return "skip:503";
    if (has(o, "HTTP/1.1 405 ") && has(o, "use POST"))
        return "rm_send405";
    if (has(o, "\"err\":\"plaintext\""))
        return "logout"; // /?nodepassword=<pw>: the legacy branch of the login family
    if (has(o, "Set-Cookie: mcs=;"))
        return "logout";
    if (has(o, "sendmessage failed") || has(o, "sendmessage ok"))
        return "sendmessage";
    if (has(o, "\"err\":\"throttled\""))
        return "nonce";
    if (has(o, "Set-Cookie: mcs="))
        return "login";
    if (has(o, "\"err\":\"") && has(o, "HTTP/1.1 403 "))
        return "login"; // webAuthLogin refused: the only other 403 JSON of the login family
    // loginnonce answers a bare 32 character text body
    {
        std::istringstream in(o);
        for (std::string l; std::getline(in, l);)
            if (l.size() == 34 && startsWith(l, "| ") && l.find_first_not_of("0123456789abcdef", 2) == std::string::npos)
                return "nonce";
    }
    return "skip:no evidence";
}

static const char *const kPageNames[] = {"setup",  "position", "wx",   "mheard",   "neighbours", "messages", "mailbox",
                                         "rxlog",  "path",     "spectrum", "mcp23017", "pins",   "info",     "remote"};

static std::string routeClass(uint8_t r)
{
    switch (r)
    {
    case WR_NONE: return "none";
    case WR_SCAFFOLD: return "scaffold";
    case WR_ASSET_CSS: return "asset:css";
    case WR_ASSET_JS: return "asset:js";
    case WR_ASSET_RMJS: return "asset:rm";
    case WR_ASSET_AUJS: return "asset:au";
    case WR_LOGIN_NONCE: return "nonce";
    case WR_LOGIN: return "login";
    case WR_LOGOUT: return "logout";
    case WR_LEGACY_PW: return "logout";
    case WR_RM_SEND: return "rm_send";
    case WR_RM_STATUS: return "rm_status";
    case WR_RM_PASSWD: return "rm_passwd";
    case WR_WEB_PASSWD: return "web_passwd";
    case WR_RM_NODES_GET: return "rm_nodes_get";
    case WR_RM_NODES_POST: return "rm_nodes_post";
    case WR_RM_HEARD: return "rm_heard";
    case WR_PIN_STATUS: return "pin_status";
    case WR_PIN_ASSIGN: return "pin_assign";
    case WR_GPIO_STATUS: return "gpio_status";
    case WR_AU_STATUS: return "au_status";
    case WR_APRSWX_PREVIEW: return "aprswx_preview";
    case WR_SCREEN_RGB565: return "screen_rgb565";
    case WR_SENDMESSAGE_POST: return "sendmessage_post";
    case WR_SCREEN_OLED: return "screen_oled";
    case WR_CALLFUNCTION: return "callfunction";
    case WR_SENDMESSAGE: return "sendmessage";
    case WR_GETMESSAGES: return "getmessages";
    case WR_SETPARAM: return "setparam";
    case WR_GETPARAM: return "getparam";
    case WR_CONFIG_GET: return "config_get";
    case WR_CONFIG_POST: return "config_post";
    default: break;
    }
    if (r >= WR_PAGE_BASE && r < WR_COUNT)
        return std::string("page:") + kPageNames[r - WR_PAGE_BASE];
    return "invalid";
}

struct Cmp
{
    std::string name, line, today, target;
    uint8_t method;
    WebSpan path, query;
    int pr; // webReqParse verdict of the request
};

static std::string firstLine(const std::string &req)
{
    size_t e = req.find_first_of("\r\n");
    std::string l = req.substr(0, e == std::string::npos ? req.size() : e);
    return l.size() > 90 ? l.substr(0, 90) : l;
}

struct Corpus
{
    size_t total = 0, skipped = 0, identical = 0, outcomeSame = 0;
    std::map<std::string, size_t> skipReasons;
    std::map<std::string, std::string> skipNames; // reason -> last name
    std::vector<Cmp> diffs;
    std::set<uint8_t> hit; // routes with at least one identical request
    // same route as today, but webReqParse refuses the request (the wiring answers 400 before routing): name -> verdict
    std::map<std::string, int> refusedSame;
};

static Corpus runCorpus()
{
    Corpus c;
    std::istringstream idx(repo_slurp("test/test_web_diff/corpus/INDEX.txt"));
    for (std::string name; std::getline(idx, name);)
    {
        if (name.empty())
            continue;
        c.total++;
        const std::string today = handlerClass(name);
        if (startsWith(today, "skip:"))
        {
            c.skipped++;
            c.skipReasons[today]++;
            c.skipNames[today] += name + " ";
            continue;
        }
        const std::string req = repo_slurp((std::string(kCorpusDir) + name + ".req").c_str());
        WebReq rq;
        const WebParseRes pr = webReqParse(req.data(), req.size(), false, &rq);
        const uint8_t r = webRouteMatch(rq.method, rq.path, rq.query);
        const std::string target = routeClass(r);
        if (target == today && pr != WRQ_OK)
        {
            c.refusedSame[name] = (int)pr; // not identical: the wiring answers 400 (B3 / B6) before any route
            continue;
        }
        if (target == today)
        {
            c.identical++;
            c.hit.insert(r);
            continue;
        }
        // an unknown page: today the 404 page, target WR_NONE = 404 as well (same outcome, not a delta)
        if (today == "page_unknown" && r == WR_NONE && rq.path.n == 1 && rq.path.p[0] == '/' && rq.query.n >= 5 &&
            memcmp(rq.query.p, "page=", 5) == 0 && rq.method == WM_GET)
        {
            c.outcomeSame++;
            continue;
        }
        Cmp d;
        d.name = name;
        d.line = firstLine(req);
        d.today = today;
        d.target = target;
        d.method = rq.method;
        d.path = rq.path; // only .n is used later: the pointer dies with `req`
        d.query = rq.query;
        d.pr = (int)pr;
        c.diffs.push_back(d);
    }
    return c;
}

// Requests where webRouteMatch and today's router differ. Every row: the corpus request, the B-ID of
// docs/web-server-seams-20261127.md 7.2 (B1 unknown path/method, B2 non-exact match, B3 no version / bad request
// line, ENV build variant, CORPUS a request no browser sends), the handler class today's router ran, the route the table returns, and the reason.
struct Delta
{
    const char *name, *bid, *today;
    uint8_t target;
    const char *reason;
};
static const Delta kDeltas[] = {
    // clang-format off
    {"cap-007-favicon-ico", "B1", "scaffold", WR_NONE, "unknown path /favicon.ico: today the scaffold, target 404"},
    {"cap-033-config", "B2", "page:setup", WR_NONE, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"grd-091-x", "B2", "setparam", WR_SCAFFOLD, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"grd-093-index-js", "B1", "scaffold", WR_NONE, "unknown path /index.js: today the scaffold, target 404"},
    {"grd-108-ota-upload", "B1", "scaffold", WR_NONE, "unknown path /ota/upload (no row, whatever the method): today the scaffold, target 404"},
    {"grd-109-ota-upload", "B1", "scaffold", WR_NONE, "unknown path /ota/upload (no row, whatever the method): today the scaffold, target 404"},
    {"grd-320-img-rmsend-dst-x-cmd-reboot", "B1", "rm_send405", WR_NONE, "GET /rmsend: today its own 405 branch, target the generic 405 (same status)"},
    {"grd-322-img-rmpasswd-pw-x", "B1", "scaffold", WR_NONE, "GET on a POST-only route /rmpasswd: today the scaffold, target 405"},
    {"js-003-tmpl-config", "B1", "scaffold", WR_NONE, "GET on a POST-only route /config: today the scaffold, target 405"},
    {"js-005-tmpl-rmpasswd", "B1", "scaffold", WR_NONE, "GET on a POST-only route /rmpasswd: today the scaffold, target 405"},
    {"js-009-tmpl-rmwebpwd", "B1", "scaffold", WR_NONE, "GET on a POST-only route /rmwebpwd: today the scaffold, target 405"},
    {"js-014-tmpl-rmsend", "B1", "rm_send405", WR_NONE, "GET /rmsend: today its own 405 branch, target the generic 405 (same status)"},
    {"js-018-pageq-info", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-020-pageq-position", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-022-pageq-wx", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-024-pageq-setup", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-026-pageq-messages", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-028-pageq-mailbox", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-030-pageq-rxlog", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-032-pageq-path", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-034-pageq-mheard", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-036-pageq-neighbours", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-038-pageq-spectrum", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-040-pageq-mcp23017", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-042-pageq-pins", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-044-pageq-remote", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-046-pageq-nosuchpage", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-048-pageq", "CORPUS", "scaffold", WR_NONE, "corpus artifact: the generator kept the unresolved relative URL of xhttp.open(\"GET\",\"?page=\"+page) (web_functions.cpp ~:1606), so the request line is GET ?page=..., which no browser sends; the parser refuses it (400), today the scaffold"},
    {"js-059-get-screen-rgb565", "ENV", "scaffold", WR_SCREEN_RGB565, "route exists only in T-Deck INSTRUMENT builds; the rig has none, so today shows the scaffold"},
    {"js-067-get-favicon-ico", "B1", "scaffold", WR_NONE, "unknown path /favicon.ico: today the scaffold, target 404"},
    {"js-068-get-ota-state", "B1", "scaffold", WR_NONE, "unknown path /ota/state: today the scaffold, target 404"},
    {"js-296-post-cfg-config-json", "B1", "config_get", WR_NONE, "method POST not in the row mask (today any method reaches the handler)"},
    {"mut-009-nover", "B3", "scaffold", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-018-page-info-nover", "B3", "page:info", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-027-setparam-onewire-on-nover", "B3", "setparam", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-037-getparam-gateway-nover", "B3", "getparam", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-046-callfunction-sendpos-nover", "B3", "callfunction", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-056-sendmessage-tocall-9999-message-hi-20the", "B3", "sendmessage", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-066-pinstatus-nover", "B3", "pin_status", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-076-rmstatus-nover", "B3", "rm_status", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-086-mc-js-nover", "B3", "asset:js", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-088-meth-post", "B1", "scaffold", WR_NONE, "method POST not allowed on /: today the scaffold, target 405"},
    {"mut-089-meth-post-page-info", "B1", "page:info", WR_NONE, "method POST not in the row mask (today any method reaches the handler)"},
    {"mut-090-meth-post-setparam-x-1", "B1", "setparam", WR_NONE, "method POST not in the row mask (today any method reaches the handler)"},
    {"mut-093-meth-head", "B1", "scaffold", WR_NONE, "method HEAD not allowed on /: today the scaffold, target 405"},
    {"mut-094-meth-head-page-info", "B1", "page:info", WR_NONE, "method HEAD not in the row mask (today any method reaches the handler)"},
    {"mut-095-meth-head-setparam-x-1", "B1", "setparam", WR_NONE, "method HEAD not in the row mask (today any method reaches the handler)"},
    {"mut-096-meth-head-rmsend", "B1", "scaffold", WR_NONE, "method HEAD not allowed on /rmsend: today the scaffold, target 405"},
    {"mut-097-meth-head-config", "B1", "scaffold", WR_NONE, "method HEAD not allowed on /config: today the scaffold, target 405"},
    {"mut-098-meth-options", "B1", "scaffold", WR_NONE, "method OPTIONS not allowed on /: today the scaffold, target 405"},
    {"mut-099-meth-options-page-info", "B1", "page:info", WR_NONE, "method OPTIONS not in the row mask (today any method reaches the handler)"},
    {"mut-100-meth-options-setparam-x-1", "B1", "setparam", WR_NONE, "method OPTIONS not in the row mask (today any method reaches the handler)"},
    {"mut-101-meth-options-rmsend", "B1", "scaffold", WR_NONE, "method OPTIONS not allowed on /rmsend: today the scaffold, target 405"},
    {"mut-102-meth-options-config", "B1", "scaffold", WR_NONE, "method OPTIONS not allowed on /config: today the scaffold, target 405"},
    {"mut-103-meth-put", "B1", "scaffold", WR_NONE, "method PUT not allowed on /: today the scaffold, target 405"},
    {"mut-104-meth-put-page-info", "B1", "page:info", WR_NONE, "method PUT not in the row mask (today any method reaches the handler)"},
    {"mut-105-meth-put-setparam-x-1", "B1", "setparam", WR_NONE, "method PUT not in the row mask (today any method reaches the handler)"},
    {"mut-106-meth-put-rmsend", "B1", "scaffold", WR_NONE, "method PUT not allowed on /rmsend: today the scaffold, target 405"},
    {"mut-107-meth-put-config", "B1", "scaffold", WR_NONE, "method PUT not allowed on /config: today the scaffold, target 405"},
    {"mut-108-meth-delete", "B1", "scaffold", WR_NONE, "method DELETE not allowed on /: today the scaffold, target 405"},
    {"mut-109-meth-delete-page-info", "B1", "page:info", WR_NONE, "method DELETE not in the row mask (today any method reaches the handler)"},
    {"mut-110-meth-delete-setparam-x-1", "B1", "setparam", WR_NONE, "method DELETE not in the row mask (today any method reaches the handler)"},
    {"mut-111-meth-delete-rmsend", "B1", "scaffold", WR_NONE, "method DELETE not allowed on /rmsend: today the scaffold, target 405"},
    {"mut-112-meth-delete-config", "B1", "scaffold", WR_NONE, "method DELETE not allowed on /config: today the scaffold, target 405"},
    {"mut-113-meth-get", "B1", "scaffold", WR_NONE, "method get not allowed on /: today the scaffold, target 405"},
    {"mut-114-meth-get-page-info", "B1", "page:info", WR_NONE, "method get not in the row mask (today any method reaches the handler)"},
    {"mut-115-meth-get-setparam-x-1", "B1", "setparam", WR_NONE, "method get not in the row mask (today any method reaches the handler)"},
    {"mut-116-meth-get-rmsend", "B1", "scaffold", WR_NONE, "method get not allowed on /rmsend: today the scaffold, target 405"},
    {"mut-117-meth-get-config", "B1", "scaffold", WR_NONE, "method get not allowed on /config: today the scaffold, target 405"},
    {"mut-118-meth-get", "B1", "scaffold", WR_NONE, "method GET/ not allowed on /: today the scaffold, target 405"},
    {"mut-119-meth-get-page-info", "B1", "page:info", WR_NONE, "method GET/ not in the row mask (today any method reaches the handler)"},
    {"mut-120-meth-get-setparam-x-1", "B1", "setparam", WR_NONE, "method GET/ not in the row mask (today any method reaches the handler)"},
    {"mut-121-meth-get-rmsend", "B1", "scaffold", WR_NONE, "method GET/ not allowed on /rmsend: today the scaffold, target 405"},
    {"mut-122-meth-get-config", "B1", "scaffold", WR_NONE, "method GET/ not allowed on /config: today the scaffold, target 405"},
    {"mut-123-meth-none", "B3", "scaffold", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-124-meth-none-page-info", "B3", "page:info", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-125-meth-none-setparam-x-1", "B3", "setparam", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-126-meth-none-rmsend", "B3", "scaffold", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-127-meth-none-config", "B3", "scaffold", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-145-referer-root-page-info", "B2", "page:info", WR_SCAFFOLD, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-146-referer-unk-page-info", "B2", "page:info", WR_NONE, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-147-query-page-info", "B2", "page:info", WR_NONE, "route token in a query value (today indexOf over the whole header)"},
    {"mut-148-referer-setparam", "B2", "setparam", WR_PAGE_WX, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-149-referer-root-setparam", "B2", "setparam", WR_SCAFFOLD, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-150-referer-unk-setparam", "B2", "setparam", WR_NONE, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-151-query-setparam", "B2", "setparam", WR_NONE, "route token in a query value (today indexOf over the whole header)"},
    {"mut-152-referer-callfunction", "B2", "callfunction", WR_PAGE_WX, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-153-referer-root-callfunction", "B2", "callfunction", WR_SCAFFOLD, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-154-referer-unk-callfunction", "B2", "callfunction", WR_NONE, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-155-query-callfunction", "B2", "callfunction", WR_NONE, "route token in a query value (today indexOf over the whole header)"},
    {"mut-158-referer-unk-rmsend", "B1", "scaffold", WR_NONE, "unknown path /nothing: today the scaffold, target 404"},
    {"mut-159-query-rmsend", "B1", "scaffold", WR_NONE, "unknown path /nothing: today the scaffold, target 404"},
    {"mut-160-referer-config-json", "B2", "config_get", WR_PAGE_WX, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-161-referer-root-config-json", "B2", "config_get", WR_SCAFFOLD, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-162-referer-unk-config-json", "B2", "config_get", WR_NONE, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-163-query-config-json", "B2", "config_get", WR_NONE, "route token in a query value (today indexOf over the whole header)"},
    {"mut-164-referer-getparam", "B2", "getparam", WR_PAGE_WX, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-165-referer-root-getparam", "B2", "getparam", WR_SCAFFOLD, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-166-referer-unk-getparam", "B2", "getparam", WR_NONE, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-167-query-getparam", "B2", "getparam", WR_NONE, "route token in a query value (today indexOf over the whole header)"},
    {"mut-168-referer-sendmessage", "B2", "sendmessage", WR_PAGE_WX, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-169-referer-root-sendmessage", "B2", "sendmessage", WR_SCAFFOLD, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-170-referer-unk-sendmessage", "B2", "sendmessage", WR_NONE, "route token in the Referer header (today indexOf over the whole header); target routes the request line only"},
    {"mut-171-query-sendmessage", "B2", "sendmessage", WR_NONE, "route token in a query value (today indexOf over the whole header)"},
    {"mut-172-route-page-infox", "B2", "page:info", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-175-route-page-setupx", "B2", "page:setup", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-176-route-xpage-info", "B1", "scaffold", WR_NONE, "unknown query on /: today the scaffold, target 404"},
    {"mut-177-route-x-page-info", "B2", "page:info", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-178-route-pinstatusx", "B2", "pin_status", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-180-route-xpinstatus", "B1", "scaffold", WR_NONE, "unknown path /xpinstatus: today the scaffold, target 404"},
    {"mut-181-route-mc-jsx", "B2", "asset:js", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-182-route-mc-js-x", "B2", "asset:js", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-183-route-mc-js", "B1", "scaffold", WR_NONE, "unknown path /MC.JS: today the scaffold, target 404"},
    {"mut-184-route-rmstatus", "B2", "rm_status", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-185-route-rmsendx", "B2", "rm_send405", WR_NONE, "path /rmsend with trailing bytes: today startsWith reaches the 405 branch, target 404"},
    {"mut-186-route-screen-oledx", "B2", "screen_oled", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-187-route-config-jsonx", "B2", "config_get", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-188-route-post-config", "B3", "config_post", WR_NONE, "blank inside the target (GET /POST /config): the parser refuses the request line, target 400; today indexOf finds \"POST /config\" in it"},
    {"mut-192-route-austatusx", "B2", "au_status", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-193-route-loginnoncex", "B2", "nonce", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-196-route-logoutx", "B2", "logout", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-199-route-nodepasswordx", "B1", "scaffold", WR_NONE, "unknown query on /: today the scaffold, target 404"},
    {"mut-378-rm-get-rmpasswd", "B1", "scaffold", WR_NONE, "GET on a POST-only route /rmpasswd: today the scaffold, target 405"},
    {"mut-380-rm-get-rmwebpwd", "B1", "scaffold", WR_NONE, "GET on a POST-only route /rmwebpwd: today the scaffold, target 405"},
    {"mut-384-rm-get-rmsend", "B1", "rm_send405", WR_NONE, "GET /rmsend: today its own 405 branch, target the generic 405 (same status)"},
    {"mut-387-rm-post-rmstatus", "B1", "scaffold", WR_NONE, "method POST not allowed on /rmstatus: today the scaffold, target 405"},
    {"mut-389-rm-post-rmheard", "B1", "scaffold", WR_NONE, "method POST not allowed on /rmheard: today the scaffold, target 405"},
    {"mut-390-rm-get-config", "B1", "scaffold", WR_NONE, "GET on a POST-only route /config: today the scaffold, target 405"},
    {"mut-402-head-over-window-route-late", "B1", "scaffold", WR_NONE, "unknown path /nothing: today the scaffold, target 404"},
    {"mut-426-space-prefix", "B3", "page:info", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-427-double-space", "B3", "page:info", WR_NONE, "double blanks in the request line (target \" /\" after the split): the parser refuses it, target 400; today indexOf still finds the token"},
    {"mut-428-tab-sep", "B3", "page:info", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-429-http-in-path", "B2", "page:info", WR_NONE, "path or selector is not an exact match (trailing bytes or extra segment): today indexOf/startsWith finds the token"},
    {"mut-435-setparam-no-http", "B3", "setparam", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-436-setparam-http-first", "B3", "setparam", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-437-path-only", "B3", "setparam", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    // WEB-GUARD-OFF-01 (2026-12-02): the golden of these requests was the guard 403 (skipped) until the guard was removed
    {"grd-012-x", "B3", "scaffold", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"grd-028-x", "B1", "scaffold", WR_NONE, "POST on a GET-only route /: today the scaffold, target 405"},
    {"grd-071-x", "B1", "scaffold", WR_NONE, "POST on a GET-only route /: today the scaffold, target 405"},
    {"grd-072-rmsend", "B1", "scaffold", WR_NONE, "OPTIONS on a POST-only route /rmsend: today the scaffold, target 405"},
    {"grd-073-rmsend", "B1", "scaffold", WR_NONE, "OPTIONS on a POST-only route /rmsend: today the scaffold, target 405"},
    {"grd-090-index-js", "B1", "sendmessage", WR_NONE, "unknown path /index.js: today indexOf finds a route token elsewhere, target 404"},
    {"grd-094-x-setparam-a-b", "B1", "setparam", WR_NONE, "unknown path /x/setparam/: today indexOf finds /setparam, target 404"},
    {"grd-319-img-rmsend-dst-x-cmd-reboot", "B1", "rm_send405", WR_NONE, "GET /rmsend: today its own 405 branch, target the generic 405 (same status)"},
    {"grd-321-img-rmpasswd-pw-x", "B1", "scaffold", WR_NONE, "GET on a POST-only route /rmpasswd: today the scaffold, target 405"},
    {"grd-030-page-a-setparam-manualcommand-reboot", "B2", "setparam", WR_NONE, "route token inside the query value (?page=a/setparam/...): today indexOf routes to setparam; target routes the request line only (no such page)"},
    {"grd-036-x", "B2", "setparam", WR_SCAFFOLD, "route token in a header line (today indexOf over the whole header); target routes the request line only"},
    {"grd-037-x", "B2", "callfunction", WR_SCAFFOLD, "route token in a header line (today indexOf over the whole header); target routes the request line only"},
    {"grd-038-x", "B2", "config_get", WR_SCAFFOLD, "route token in a header line (today indexOf over the whole header); target routes the request line only"},
    {"grd-088-x", "B2", "setparam", WR_SCAFFOLD, "route token in a header line (today indexOf over the whole header); target routes the request line only"},
    {"grd-089-page-info", "B2", "callfunction", WR_PAGE_INFO, "route token in a header line (today indexOf over the whole header); target routes the request line only"},
    {"mut-019-page-info-nover-nohdr", "B3", "page:info", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-028-setparam-onewire-on-nover-nohdr", "B3", "setparam", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-038-getparam-gateway-nover-nohdr", "B3", "getparam", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-047-callfunction-sendpos-nover-nohdr", "B3", "callfunction", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-057-sendmessage-tocall-9999-message-hi-20the", "B3", "sendmessage", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-067-pinstatus-nover-nohdr", "B3", "pin_status", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-077-rmstatus-nover-nohdr", "B3", "rm_status", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-087-mc-js-nover-nohdr", "B3", "asset:js", WR_NONE, "request line without version or method: the parser yields no target, today routed by indexOf (target 400)"},
    {"mut-422-only-crlf", "B3", "scaffold", WR_NONE, "empty or blank-only request line: the parser refuses it, today the scaffold (target 400)"},
    {"mut-423-only-crlf__closed", "B3", "scaffold", WR_NONE, "empty or blank-only request line: the parser refuses it, today the scaffold (target 400)"},
    {"mut-424-double-blank", "B3", "scaffold", WR_NONE, "empty or blank-only request line: the parser refuses it, today the scaffold (target 400)"},
    // clang-format on
};
static const size_t kDeltaCount = sizeof(kDeltas) / sizeof(kDeltas[0]);


// Requests that route like today but that webReqParse refuses (B3 bad version / bad request line, B6 bad Content-Length,
// CORPUS a request no browser sends). Since wave 7b step 4 part B3 the wiring answers 400 right after the guard for every
// code webRouteBadRequest accepts (B3, B6 and CORPUS rows; B6 since part B6). Exact: no unlisted entry.
struct Refused
{
    const char *name, *bid;
    int pr;
    const char *reason;
};
static const Refused kRefused[] = {
    // clang-format off
    {"js-255-setval", "CORPUS", 1, "raw blank in the query: the GUI sends encodeURIComponent(value) (mc.js:99), the generator did not encode"},
    {"mut-005-http-2-0", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-007-http-1-1x", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-014-page-info-http-2-0", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-016-page-info-http-1-1x", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-023-setparam-onewire-on-http-2-0", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-025-setparam-onewire-on-http-1-1x", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-033-getparam-gateway-http-2-0", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-035-getparam-gateway-http-1-1x", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-042-callfunction-sendpos-http-2-0", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-044-callfunction-sendpos-http-1-1x", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-052-sendmessage-tocall-9999-message-hi-20the", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-054-sendmessage-tocall-9999-message-hi-20the", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-062-pinstatus-http-2-0", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-064-pinstatus-http-1-1x", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-072-rmstatus-http-2-0", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-074-rmstatus-http-1-1x", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-082-mc-js-http-2-0", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-084-mc-js-http-1-1x", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-337-cl-rmsend-content-length-5", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-338-cl-config-content-length-5", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-339-cl-rmsend-content-length-12abc", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-340-cl-config-content-length-12abc", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-341-cl-rmsend-content-length-abc", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-342-cl-config-content-length-abc", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-343-cl-rmsend-content-length-99999999999", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-344-cl-config-content-length-99999999999", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-345-cl-rmsend-content-length-2147483648", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-346-cl-config-content-length-2147483648", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-347-cl-rmsend-content-length-4294967296", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-348-cl-config-content-length-4294967296", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-359-cl-rmsend-content-length-65536", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-360-cl-config-content-length-65536", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-361-cl-rmsend-content-length", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-362-cl-config-content-length", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-368-cl-dup-diff", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-369-cl-dup-diff2", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-370-cl-huge-nobody", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-371-cl-huge-nobody__closed", "B6", 3, "Content-Length not plain digits, over 65535 or a second differing value: 400 before any handler"},
    {"mut-432-http-in-msg-raw", "B3", 1, "raw blank inside the target (request line no longer split by the last blank): 400"},
    // WEB-GUARD-OFF-01 (2026-12-02): the golden of these requests was the guard 403 (skipped) until the guard was removed
    {"mut-006-http-2-0-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-008-http-1-1x-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-015-page-info-http-2-0-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-017-page-info-http-1-1x-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-024-setparam-onewire-on-http-2-0-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-026-setparam-onewire-on-http-1-1x-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-034-getparam-gateway-http-2-0-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-036-getparam-gateway-http-1-1x-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-043-callfunction-sendpos-http-2-0-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-045-callfunction-sendpos-http-1-1x-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-053-sendmessage-tocall-9999-message-hi-20the", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-055-sendmessage-tocall-9999-message-hi-20the", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-063-pinstatus-http-2-0-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-065-pinstatus-http-1-1x-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-073-rmstatus-http-2-0-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-075-rmstatus-http-1-1x-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-083-mc-js-http-2-0-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-085-mc-js-http-1-1x-nohdr", "B3", 2, "version other than HTTP/1.0 or HTTP/1.1: 400"},
    {"mut-398-reqline-1022", "B3", 1, "request line longer than the 1023-byte window (no version inside it): 400"},
    {"mut-399-reqline-1023", "B3", 1, "request line longer than the 1023-byte window (no version inside it): 400"},
    // clang-format on
};
static const size_t kRefusedCount = sizeof(kRefused) / sizeof(kRefused[0]);

static void test_bad_request_codes(void)
{
    TEST_ASSERT_FALSE(webRouteBadRequest(WRQ_OK));
    TEST_ASSERT_TRUE(webRouteBadRequest(WRQ_BAD_REQUEST_LINE));
    TEST_ASSERT_TRUE(webRouteBadRequest(WRQ_BAD_VERSION));
    TEST_ASSERT_TRUE(webRouteBadRequest(WRQ_BAD_CONTENT_LENGTH)); // B6
    // every refusal of webReqParse is a 400: the router never sees a refused parse, the legacy chain is unreachable
    for (uint8_t c = WRQ_OK + 1; c <= WRQ_BAD_CONTENT_LENGTH; c++)
        TEST_ASSERT_TRUE_MESSAGE(webRouteBadRequest(c), "a non-OK WRQ code must be a bad request");
    TEST_ASSERT_FALSE(webRouteBadRequest(200));                    // an unknown code is not a 400
}

static void test_corpus_refused_requests_are_listed(void)
{
    Corpus c = runCorpus();
    size_t b3 = 0, b6 = 0, corp = 0;
    std::set<std::string> seen;
    for (size_t k = 0; k < kRefusedCount; k++)
    {
        TEST_ASSERT_TRUE_MESSAGE(seen.insert(kRefused[k].name).second, kRefused[k].name); // no duplicate row
        auto it = c.refusedSame.find(kRefused[k].name);
        TEST_ASSERT_TRUE_MESSAGE(it != c.refusedSame.end(), kRefused[k].name); // no stale entry
        TEST_ASSERT_EQUAL_INT_MESSAGE(kRefused[k].pr, it->second, kRefused[k].name);
        const std::string b = kRefused[k].bid;
        // every refused row (B3, B6, CORPUS) is a 400
        TEST_ASSERT_TRUE_MESSAGE(webRouteBadRequest((uint8_t)it->second), kRefused[k].name);
        if (b == "B3")
        {
            b3++;
            TEST_ASSERT_TRUE_MESSAGE(it->second == WRQ_BAD_REQUEST_LINE || it->second == WRQ_BAD_VERSION, kRefused[k].name);
        }
        else if (b == "B6")
        {
            b6++;
            TEST_ASSERT_EQUAL_INT_MESSAGE(WRQ_BAD_CONTENT_LENGTH, it->second, kRefused[k].name);
        }
        else if (b == "CORPUS")
            corp++;
        else
            TEST_FAIL_MESSAGE(kRefused[k].name);
    }
    TEST_ASSERT_EQUAL_UINT32(c.refusedSame.size(), kRefusedCount); // no unlisted entry
    printf("kRefused by ID: B3 %zu B6 %zu CORPUS %zu\n", b3, b6, corp);
    TEST_ASSERT_EQUAL_UINT32(39, b3);
    TEST_ASSERT_EQUAL_UINT32(20, b6);
    TEST_ASSERT_EQUAL_UINT32(1, corp);
}

static void test_corpus_equals_todays_router_except_listed_deltas(void)
{
    Corpus c = runCorpus();
    // the compared set is large enough to mean something
    TEST_ASSERT_TRUE(c.total >= 1200);
    TEST_ASSERT_TRUE(c.identical >= 700);
    TEST_ASSERT_EQUAL_UINT32(c.total, c.skipped + c.identical + c.outcomeSame + c.diffs.size() + c.refusedSame.size());
    std::map<std::string, const Cmp *> actual;
    for (size_t i = 0; i < c.diffs.size(); i++)
        actual[c.diffs[i].name] = &c.diffs[i];
    // no unlisted difference
    for (size_t i = 0; i < c.diffs.size(); i++)
    {
        bool listed = false;
        for (size_t k = 0; k < kDeltaCount; k++)
            listed = listed || c.diffs[i].name == kDeltas[k].name;
        if (!listed)
        {
            static char msg[300];
            snprintf(msg, sizeof(msg), "unlisted difference: %s: today %s, table %s: %s", c.diffs[i].name.c_str(),
                     c.diffs[i].today.c_str(), c.diffs[i].target.c_str(), c.diffs[i].line.c_str());
            TEST_FAIL_MESSAGE(msg);
        }
    }
    // no stale entry, every entry states what really happens
    size_t b1 = 0, b2 = 0, b3 = 0, env = 0, corp = 0;
    std::set<std::string> names;
    for (size_t k = 0; k < kDeltaCount; k++)
    {
        TEST_ASSERT_TRUE_MESSAGE(names.insert(kDeltas[k].name).second, kDeltas[k].name); // no duplicate row
        auto it = actual.find(kDeltas[k].name);
        TEST_ASSERT_TRUE_MESSAGE(it != actual.end(), kDeltas[k].name); // stale: no difference any more
        TEST_ASSERT_EQUAL_STRING_MESSAGE(kDeltas[k].today, it->second->today.c_str(), kDeltas[k].name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(routeClass(kDeltas[k].target).c_str(), it->second->target.c_str(), kDeltas[k].name);
        TEST_ASSERT_TRUE_MESSAGE(kDeltas[k].reason[0] != 0, kDeltas[k].name);
        const std::string b = kDeltas[k].bid;
        if (b == "B1")
            b1++;
        else if (b == "B2")
            b2++;
        else if (b == "B3")
            b3++;
        else if (b == "ENV")
            env++;
        else if (b == "CORPUS")
            corp++;
        else
            TEST_FAIL_MESSAGE(kDeltas[k].name);
        // the label agrees with the parser: B3 is a request line webReqParse refuses (400), a corpus artifact is the
        // relative target "GET ?page=..." (also refused), every other row is a request the parser accepts
        const int pr = it->second->pr;
        if (b == "B3")
            TEST_ASSERT_TRUE_MESSAGE(pr == WRQ_BAD_REQUEST_LINE || pr == WRQ_BAD_VERSION, kDeltas[k].name);
        else if (b == "CORPUS")
            TEST_ASSERT_TRUE_MESSAGE(pr == WRQ_BAD_REQUEST_LINE && it->second->path.n == 0 &&
                                         it->second->line.compare(0, 7, "GET ?pa") == 0,
                                     kDeltas[k].name);
        else
            TEST_ASSERT_EQUAL_INT_MESSAGE(WRQ_OK, pr, kDeltas[k].name);
    }
    TEST_ASSERT_EQUAL_UINT32(c.diffs.size(), kDeltaCount);
    // the counts per B-ID are pinned
    printf("kDeltas by B-ID: B1 %zu B2 %zu B3 %zu ENV %zu CORPUS %zu\n", b1, b2, b3, env, corp);
    TEST_ASSERT_EQUAL_UINT32(67, b1);
    TEST_ASSERT_EQUAL_UINT32(45, b2);
    TEST_ASSERT_EQUAL_UINT32(33, b3);
    TEST_ASSERT_EQUAL_UINT32(1, env);
    TEST_ASSERT_EQUAL_UINT32(16, corp);
    // the pinned shape of the comparison (printed by the report, pinned here)
    TEST_ASSERT_EQUAL_UINT32(1247, c.total);
    TEST_ASSERT_EQUAL_UINT32(38, c.skipped);
    TEST_ASSERT_EQUAL_UINT32(983, c.identical);
    TEST_ASSERT_EQUAL_UINT32(60, c.refusedSame.size());
    TEST_ASSERT_EQUAL_UINT32(4, c.outcomeSame);
}

// the corpus reaches (identically) every route that is not a build variant or a login that needs a password profile
static void test_corpus_reaches_every_route(void)
{
    Corpus c = runCorpus();
    std::string missing;
    for (int r = WR_SCAFFOLD; r < WR_COUNT; r++)
        if (c.hit.find((uint8_t)r) == c.hit.end())
            missing += routeClass((uint8_t)r) + "(" + std::to_string(r) + ") ";
    // aprswx_preview (WEBUI-EXT-APRSWX B.6) is new: today's router has no branch for it, so the corpus cannot show it identical
    // the same holds for POST /sendmessage (MC5-FORMAT-01, long text)
    TEST_ASSERT_EQUAL_STRING_MESSAGE("aprswx_preview(21) screen_rgb565(22) sendmessage_post(26) ", missing.c_str(), "routes without an identical corpus request");
}

static void test_corpus_dump(void)
{
    const char *path = getenv("WEB_ROUTE_DUMP"); // maintenance: write the differences as table rows to this file
    if (path == NULL)
        return;
    FILE *f = fopen(path, "w");
    TEST_ASSERT_NOT_NULL(f);
    Corpus c = runCorpus();
    fprintf(f, "CORPUS total=%zu skipped=%zu identical=%zu outcomeSame=%zu diffs=%zu\n", c.total, c.skipped,
            c.identical, c.outcomeSame, c.diffs.size());
    for (auto &kv : c.skipReasons)
        fprintf(f, "SKIP %zu %s : %s\n", kv.second, kv.first.c_str(), c.skipNames[kv.first].substr(0, 400).c_str());
    for (auto &d : c.diffs)
        fprintf(f, "DELTA|%s|%s|%s|%s|pr=%d\n", d.name.c_str(), d.today.c_str(), d.target.c_str(), d.line.c_str(), d.pr);
    for (auto &kv : c.refusedSame)
        fprintf(f, "REFUSED|%s|pr=%d\n", kv.first.c_str(), kv.second);
    fclose(f);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_table_shape);
    RUN_TEST(test_every_row_is_reachable);
    RUN_TEST(test_scaffold_and_selectors);
    RUN_TEST(test_page_shaped);
    RUN_TEST(test_login_family);
    RUN_TEST(test_exact_paths_and_case);
    RUN_TEST(test_api_prefix_rows_keep_the_trailing_slash);
    RUN_TEST(test_method_masks);
    RUN_TEST(test_span_edges);
    RUN_TEST(test_flags);
    RUN_TEST(test_state_flag_mirrors_the_guard);
    RUN_TEST(test_decide_core_b1_rules);
    RUN_TEST(test_decide_core_unbuilt_route_is_none);
    RUN_TEST(test_refusal_classifier);
    RUN_TEST(test_format_allow);
    RUN_TEST(test_no_session_gate);
    RUN_TEST(test_built_for_flags);
    RUN_TEST(test_built_in_this_env);
    RUN_TEST(test_exact_other_ignores_unbuilt_rows);
    RUN_TEST(test_built_guards_mirror_the_switch);
    RUN_TEST(test_corpus_equals_todays_router_except_listed_deltas);
    RUN_TEST(test_bad_request_codes);
    RUN_TEST(test_corpus_refused_requests_are_listed);
    RUN_TEST(test_corpus_reaches_every_route);
    RUN_TEST(test_corpus_dump);
    return UNITY_END();
}
