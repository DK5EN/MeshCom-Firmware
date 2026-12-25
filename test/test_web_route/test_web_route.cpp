// Route table web_route.h: exact path / query / method match.
//
//   pio test -e native_web_route
//
// 1. Unit cases per row (exact match, case, trailing bytes, wrong method, selector forms).
// 2. The requests of test/test_web_diff/cases.txt: parse verdict, route decision and Allow mask of each are fixed here.
#include <unity.h>

#include "../support/repo_file.h"
#include "../test_web_diff/rig/web_cases.h"
#include "web_route.h"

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

// ---------------------------------------------------------------------------------------- 2. the recorded requests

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

// path and method of every request of test/test_web_diff/cases.txt: verdict of webReqParse (anything but WRQ_OK is a 400
// before the router), the decision of webRouteDecideCore with every feature built, and the Allow mask of a 405
struct CaseRoute
{
    const char *name;
    uint8_t wrq, route, allow;
};
static const CaseRoute kCaseRoutes[] = {
    // clang-format off
    {"cap-001-root", WRQ_OK, WR_SCAFFOLD, 0}, // GET / HTTP/1.1
    {"cap-002-mc-css-v-c9cedb8b", WRQ_OK, WR_ASSET_CSS, 0}, // GET /mc.css?v=c9cedb8b HTTP/1.1
    {"cap-005-mcrm-js-v-80d5308f", WRQ_OK, WR_ASSET_RMJS, 0}, // GET /mcrm.js?v=80d5308f HTTP/1.1
    {"cap-006-austatus", WRQ_OK, WR_AU_STATUS, 0}, // GET /austatus HTTP/1.1
    {"cap-007-favicon-ico", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /favicon.ico HTTP/1.1
    {"cap-008-page-info", WRQ_OK, WR_PAGE_INFO, 0}, // GET /?page=info HTTP/1.1
    {"cap-010-page-messages", WRQ_OK, WR_PAGE_MESSAGES, 0}, // GET /?page=messages HTTP/1.1
    {"cap-011-page-mailbox", WRQ_OK, WR_PAGE_MAILBOX, 0}, // GET /?page=mailbox HTTP/1.1
    {"cap-013-page-wx", WRQ_OK, WR_PAGE_WX, 0}, // GET /?page=wx HTTP/1.1
    {"cap-014-page-pins", WRQ_OK, WR_PAGE_PINS, 0}, // GET /?page=pins HTTP/1.1
    {"cap-015-pinstatus", WRQ_OK, WR_PIN_STATUS, 0}, // GET /pinstatus HTTP/1.1
    {"cap-016-pinassign", WRQ_OK, WR_PIN_ASSIGN, 0}, // GET /pinassign HTTP/1.1
    {"cap-017-gpiostatus", WRQ_OK, WR_GPIO_STATUS, 0}, // GET /gpiostatus HTTP/1.1
    {"cap-018-page-position", WRQ_OK, WR_PAGE_POSITION, 0}, // GET /?page=position HTTP/1.1
    {"cap-019-page-remote", WRQ_OK, WR_PAGE_REMOTE, 0}, // GET /?page=remote HTTP/1.1
    {"cap-020-page-mheard", WRQ_OK, WR_PAGE_MHEARD, 0}, // GET /?page=mheard HTTP/1.1
    {"cap-021-page-path", WRQ_OK, WR_PAGE_PATH, 0}, // GET /?page=path HTTP/1.1
    {"cap-022-page-neighbours", WRQ_OK, WR_PAGE_NEIGHBOURS, 0}, // GET /?page=neighbours HTTP/1.1
    {"cap-023-page-rxlog", WRQ_OK, WR_PAGE_RXLOG, 0}, // GET /?page=rxlog HTTP/1.1
    {"cap-024-page-spectrum", WRQ_OK, WR_PAGE_SPECTRUM, 0}, // GET /?page=spectrum HTTP/1.1
    {"cap-025-page-setup", WRQ_OK, WR_PAGE_SETUP, 0}, // GET /?page=setup HTTP/1.1
    {"cap-028-rmstatus", WRQ_OK, WR_RM_STATUS, 0}, // GET /rmstatus HTTP/1.1
    {"cap-029-rmnodes", WRQ_OK, WR_RM_NODES_GET, 0}, // GET /rmnodes HTTP/1.1
    {"cap-030-rmheard", WRQ_OK, WR_RM_HEARD, 0}, // GET /rmheard HTTP/1.1
    {"cap-031-getparam-gateway", WRQ_OK, WR_GETPARAM, 0}, // GET /getparam/?gateway HTTP/1.1
    {"cap-033-config", WRQ_OK, WRD_NOT_ALLOWED, WRM_POST}, // GET /config HTTP/1.1
    {"cap-034-sendmessage-tocall-9999-message-formal-0", WRQ_OK, WR_SENDMESSAGE, 0}, // GET /?sendmessage&tocall=9999&message=FORMAL-02%20corpus%20t...
    {"doc-001-setparam-setcall", WRQ_OK, WR_SETPARAM, 0}, // GET /setparam/?setcall=AB1CDE-12 HTTP/1.1
    {"doc-096-getparam-setcall", WRQ_OK, WR_GETPARAM, 0}, // GET /getparam/?setcall HTTP/1.1
    {"doc-100-callfunction-functionname", WRQ_OK, WR_CALLFUNCTION, 0}, // GET /callfunction/?functionName=functionParameter HTTP/1.1
    {"doc-101-callfunction-sendpos", WRQ_OK, WR_CALLFUNCTION, 0}, // GET /callfunction/?sendpos HTTP/1.1
    {"grd-012-x", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /
    {"grd-028-x", WRQ_OK, WRD_NOT_ALLOWED, WRM_GET}, // POST / HTTP/1.1
    {"grd-030-page-a-setparam-manualcommand-reboot", WRQ_OK, WRL_PAGE_UNKNOWN, 0}, // GET /?page=a/setparam/?manualcommand=--reboot HTTP/1.1
    {"grd-032-nodepassword", WRQ_OK, WR_LEGACY_PW, 0}, // GET /?nodepassword= HTTP/1.1
    {"grd-034-login-aa-bb", WRQ_OK, WR_LOGIN, 0}, // GET /?login=aa.bb HTTP/1.1
    {"grd-036-x", WRQ_OK, WR_SCAFFOLD, 0}, // GET / HTTP/1.1
    {"grd-037-x", WRQ_OK, WR_SCAFFOLD, 0}, // GET / HTTP/1.1
    {"grd-038-x", WRQ_OK, WR_SCAFFOLD, 0}, // GET / HTTP/1.1
    {"grd-045-rmsend", WRQ_OK, WR_RM_SEND, 0}, // POST /rmsend HTTP/1.1
    {"grd-063-page-x", WRQ_OK, WRL_PAGE_UNKNOWN, 0}, // GET /?page=x HTTP/1.1
    {"grd-066-rmpasswd", WRQ_OK, WR_RM_PASSWD, 0}, // POST /rmpasswd HTTP/1.1
    {"grd-067-config", WRQ_OK, WR_CONFIG_POST, 0}, // POST /config HTTP/1.1
    {"grd-070-rmnodes", WRQ_OK, WR_RM_NODES_POST, 0}, // POST /rmnodes HTTP/1.1
    {"grd-089-page-info", WRQ_OK, WR_PAGE_INFO, 0}, // GET /?page=info HTTP/1.1
    {"grd-090-index-js", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /index.js HTTP/1.1
    {"grd-094-x-setparam-a-b", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /x/setparam/?a=b HTTP/1.1
    {"grd-095-config-json", WRQ_OK, WR_CONFIG_GET, 0}, // GET /config.json HTTP/1.1
    {"grd-096-rmstatus", WRQ_OK, WR_RM_STATUS, 0}, // GET /rmstatus HTTP/1.1
    {"grd-121-setparam-setcall-x-20-update-20install", WRQ_OK, WR_SETPARAM, 0}, // GET /setparam/?setcall=X%20--update%20install HTTP/1.1
    {"grd-205-fs-sendmessage-hi", WRQ_OK, WR_SENDMESSAGE, 0}, // GET /?sendmessage=hi HTTP/1.1
    {"grd-215-fs-nodepassword-pw", WRQ_OK, WR_LEGACY_PW, 0}, // GET /?nodepassword=pw HTTP/1.1
    {"grd-265-fs-rmnodes", WRQ_OK, WR_RM_NODES_GET, 0}, // GET /rmnodes HTTP/1.1
    {"grd-275-fs-rmheard", WRQ_OK, WR_RM_HEARD, 0}, // GET /rmheard HTTP/1.1
    {"grd-295-fs-getmessages", WRQ_OK, WR_GETMESSAGES, 0}, // GET /?getmessages HTTP/1.1
    {"grd-319-img-rmsend-dst-x-cmd-reboot", WRQ_OK, WRD_NOT_ALLOWED, WRM_POST}, // GET /rmsend?dst=X&cmd=reboot HTTP/1.1
    {"js-001-tmpl-setparam", WRQ_OK, WR_SETPARAM, 0}, // GET /setparam/? HTTP/1.1
    {"js-018-pageq-info", WRQ_BAD_REQUEST_LINE, WRD_NOT_FOUND, 0}, // GET ?page=info HTTP/1.1
    {"js-039-page-mcp23017", WRQ_OK, WR_PAGE_MCP23017, 0}, // GET /?page=mcp23017 HTTP/1.1
    {"js-058-get-screen-oled", WRQ_OK, WR_SCREEN_OLED, 0}, // GET /screen.oled HTTP/1.1
    {"js-255-setval", WRQ_BAD_REQUEST_LINE, WRD_NOT_FOUND, 0}, // GET /setparam/?atxt=x y HTTP/1.1
    {"js-264-call-mboxpurge-all", WRQ_OK, WR_CALLFUNCTION, 0}, // GET /callfunction/?mboxpurge=all HTTP/1.1
    {"js-265-call-mboxpurge-3", WRQ_OK, WR_CALLFUNCTION, 0}, // GET /callfunction/?mboxpurge=3 HTTP/1.1
    {"js-266-call-mboxdeliver-2", WRQ_OK, WR_CALLFUNCTION, 0}, // GET /callfunction/?mboxdeliver=2 HTTP/1.1
    {"js-270-msg", WRQ_OK, WR_SENDMESSAGE, 0}, // GET /?sendmessage&tocall=9999&message=hello HTTP/1.1
    {"js-290-post-rmwebpwd", WRQ_OK, WR_WEB_PASSWD, 0}, // POST /rmwebpwd HTTP/1.1
    {"js-296-post-cfg-config-json", WRQ_OK, WRD_NOT_ALLOWED, WRM_GET}, // POST /config.json HTTP/1.1
    {"js-301-login-bad", WRQ_OK, WR_LOGIN, 0}, // GET /?login=00000000000000000000000000000000.fffffffffffffff...
    {"js-303-session-info", WRQ_OK, WR_PAGE_INFO, 0}, // GET /?page=info HTTP/1.1
    {"js-304-session-set", WRQ_OK, WR_SETPARAM, 0}, // GET /setparam/?display=on HTTP/1.1
    {"mut-014-page-info-http-2-0", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /?page=info HTTP/2.0
    {"mut-020-setparam-onewire-on-http-1-0", WRQ_OK, WR_SETPARAM, 0}, // GET /setparam/?onewire=on HTTP/1.0
    {"mut-023-setparam-onewire-on-http-2-0", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /setparam/?onewire=on HTTP/2.0
    {"mut-028-setparam-onewire-on-nover-nohdr", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /setparam/?onewire=on
    {"mut-029-getparam-gateway-http-1-0", WRQ_OK, WR_GETPARAM, 0}, // GET /getparam/?gateway HTTP/1.0
    {"mut-033-getparam-gateway-http-2-0", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /getparam/?gateway HTTP/2.0
    {"mut-035-getparam-gateway-http-1-1x", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /getparam/?gateway HTTP/1.1x
    {"mut-038-getparam-gateway-nover-nohdr", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /getparam/?gateway
    {"mut-039-callfunction-sendpos-http-1-0", WRQ_OK, WR_CALLFUNCTION, 0}, // GET /callfunction/?sendpos HTTP/1.0
    {"mut-042-callfunction-sendpos-http-2-0", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /callfunction/?sendpos HTTP/2.0
    {"mut-044-callfunction-sendpos-http-1-1x", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /callfunction/?sendpos HTTP/1.1x
    {"mut-047-callfunction-sendpos-nover-nohdr", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /callfunction/?sendpos
    {"mut-048-sendmessage-tocall-9999-message-hi-20the", WRQ_OK, WR_SENDMESSAGE, 0}, // GET /?sendmessage&tocall=9999&message=hi%20there HTTP/1.0
    {"mut-052-sendmessage-tocall-9999-message-hi-20the", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /?sendmessage&tocall=9999&message=hi%20there HTTP/2.0
    {"mut-054-sendmessage-tocall-9999-message-hi-20the", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /?sendmessage&tocall=9999&message=hi%20there HTTP/1.1x
    {"mut-058-pinstatus-http-1-0", WRQ_OK, WR_PIN_STATUS, 0}, // GET /pinstatus HTTP/1.0
    {"mut-062-pinstatus-http-2-0", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /pinstatus HTTP/2.0
    {"mut-064-pinstatus-http-1-1x", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /pinstatus HTTP/1.1x
    {"mut-067-pinstatus-nover-nohdr", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /pinstatus
    {"mut-068-rmstatus-http-1-0", WRQ_OK, WR_RM_STATUS, 0}, // GET /rmstatus HTTP/1.0
    {"mut-072-rmstatus-http-2-0", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /rmstatus HTTP/2.0
    {"mut-074-rmstatus-http-1-1x", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /rmstatus HTTP/1.1x
    {"mut-077-rmstatus-nover-nohdr", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /rmstatus
    {"mut-082-mc-js-http-2-0", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /mc.js HTTP/2.0
    {"mut-086-mc-js-nover", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /mc.js
    {"mut-087-mc-js-nover-nohdr", WRQ_BAD_VERSION, WRD_NOT_FOUND, 0}, // GET /mc.js
    {"mut-089-meth-post-page-info", WRQ_OK, WRD_NOT_ALLOWED, WRM_GET}, // POST /?page=info HTTP/1.1
    {"mut-118-meth-get", WRQ_OK, WRD_NOT_ALLOWED, WRM_GET}, // GET/ / HTTP/1.1
    {"mut-126-meth-none-rmsend", WRQ_BAD_REQUEST_LINE, WRD_NOT_FOUND, 0}, //  /rmsend HTTP/1.1
    {"mut-128-noeq-setparam-webserver", WRQ_OK, WR_SETPARAM, 0}, // GET /setparam/?webserver HTTP/1.1
    {"mut-131-noeq-setparam", WRQ_OK, WR_SETPARAM, 0}, // GET /setparam/?= HTTP/1.1
    {"mut-136-noeq-getparam", WRQ_OK, WR_GETPARAM, 0}, // GET /getparam/? HTTP/1.1
    {"mut-145-referer-root-page-info", WRQ_OK, WR_SCAFFOLD, 0}, // GET / HTTP/1.1
    {"mut-146-referer-unk-page-info", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /nothing HTTP/1.1
    {"mut-148-referer-setparam", WRQ_OK, WR_PAGE_WX, 0}, // GET /?page=wx HTTP/1.1
    {"mut-150-referer-unk-setparam", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /nothing HTTP/1.1
    {"mut-154-referer-unk-callfunction", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /nothing HTTP/1.1
    {"mut-160-referer-config-json", WRQ_OK, WR_PAGE_WX, 0}, // GET /?page=wx HTTP/1.1
    {"mut-162-referer-unk-config-json", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /nothing HTTP/1.1
    {"mut-164-referer-getparam", WRQ_OK, WR_PAGE_WX, 0}, // GET /?page=wx HTTP/1.1
    {"mut-165-referer-root-getparam", WRQ_OK, WR_SCAFFOLD, 0}, // GET / HTTP/1.1
    {"mut-166-referer-unk-getparam", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /nothing HTTP/1.1
    {"mut-168-referer-sendmessage", WRQ_OK, WR_PAGE_WX, 0}, // GET /?page=wx HTTP/1.1
    {"mut-169-referer-root-sendmessage", WRQ_OK, WR_SCAFFOLD, 0}, // GET / HTTP/1.1
    {"mut-170-referer-unk-sendmessage", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /nothing HTTP/1.1
    {"mut-175-route-page-setupx", WRQ_OK, WRL_PAGE_UNKNOWN, 0}, // GET /?page=setupX HTTP/1.1
    {"mut-178-route-pinstatusx", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /pinstatusX HTTP/1.1
    {"mut-184-route-rmstatus", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /rmstatus/ HTTP/1.1
    {"mut-186-route-screen-oledx", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /screen.oledX HTTP/1.1
    {"mut-188-route-post-config", WRQ_BAD_REQUEST_LINE, WRD_NOT_FOUND, 0}, // GET /POST /config HTTP/1.1
    {"mut-192-route-austatusx", WRQ_OK, WRD_NOT_FOUND, 0}, // GET /austatusX HTTP/1.1
    {"mut-337-cl-rmsend-content-length-5", WRQ_BAD_CONTENT_LENGTH, WRD_NOT_FOUND, 0}, // POST /rmsend HTTP/1.1
    {"mut-338-cl-config-content-length-5", WRQ_BAD_CONTENT_LENGTH, WRD_NOT_FOUND, 0}, // POST /config HTTP/1.1
    {"mut-395-line-1024", WRQ_OK, WR_PAGE_INFO, 0}, // GET /?page=info HTTP/1.1
    {"mut-416-bare-cr", WRQ_BAD_REQUEST_LINE, WRD_NOT_FOUND, 0}, // GET /?page=info HTTP/1.1
    {"mut-418-nul-in-reqline", WRQ_OK, WR_SETPARAM, 0}, // GET /setparam/?atxt=a.b HTTP/1.1
    {"mut-420-empty-input", WRQ_BAD_REQUEST_LINE, WRD_NOT_FOUND, 0}, // 
    {"mut-426-space-prefix", WRQ_BAD_REQUEST_LINE, WRD_NOT_FOUND, 0}, //  GET /?page=info HTTP/1.1
    {"mut-434-msg-order", WRQ_OK, WR_SENDMESSAGE, 0}, // GET /?sendmessage&message=m&tocall=9999 HTTP/1.1
    // clang-format on
};
static const size_t kCaseRouteCount = sizeof(kCaseRoutes) / sizeof(kCaseRoutes[0]);

static void test_case_routes(void)
{
    const WebCaseFile f = webCasesLoad();
    TEST_ASSERT_EQUAL_size_t_MESSAGE(f.cases.size(), kCaseRouteCount, "cases.txt and kCaseRoutes must name the same cases");
    for (size_t i = 0; i < kCaseRouteCount; i++)
    {
        const CaseRoute &want = kCaseRoutes[i];
        const WebCase &c = f.cases[i];
        TEST_ASSERT_EQUAL_STRING(want.name, c.name.c_str());
        WebReq rq;
        const WebParseRes pr = webReqParse(c.req.data(), c.req.size(), false, &rq);
        const Dec d = decideLine(c.req, WRB_ALL);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(want.wrq, pr, want.name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(pr != WRQ_OK, webRouteBadRequest(pr), want.name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(want.route, d.route, want.name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(want.allow, d.route == WRD_NOT_ALLOWED ? d.allow : 0, want.name);
    }
}

// every route occurs among the recorded requests, except the ones named here (test_every_row_is_reachable covers those)
static void test_case_routes_reach_the_table(void)
{
    static const uint8_t absent[] = {WR_ASSET_JS, WR_ASSET_AUJS, WR_LOGIN_NONCE, WR_LOGOUT, WR_APRSWX_PREVIEW, WR_SCREEN_RGB565, WR_SENDMESSAGE_POST};
    for (uint8_t r = WR_SCAFFOLD; r < WR_COUNT; r++)
    {
        bool hit = false, listed = false;
        for (size_t i = 0; i < kCaseRouteCount; i++)
            hit = hit || kCaseRoutes[i].route == r;
        for (uint8_t a : absent)
            listed = listed || a == r;
        TEST_ASSERT_EQUAL_INT_MESSAGE(!listed, hit, ("route " + std::to_string(r)).c_str());
    }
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
    RUN_TEST(test_bad_request_codes);
    RUN_TEST(test_case_routes);
    RUN_TEST(test_case_routes_reach_the_table);
    return UNITY_END();
}
