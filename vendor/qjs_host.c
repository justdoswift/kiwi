// qjs_host.c - minimal QuickJS host for Blood: eval JS with tools.* bridged to Blood.
#include "quickjs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <poll.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <malloc/malloc.h>
#else
#include <malloc.h>
#endif

// Line reader for serve --stdio. A single dynamic buffer is shared by the main
// request loop and the steer poller that runs inside handle_request, so no
// bytes are lost between them. Lines of any length are supported: when the
// caller's output buffer is too small, the pending line is kept and its full
// length is returned so the caller can retry with a larger buffer.
static char *g_inbuf = NULL;
static size_t g_inlen = 0;
static size_t g_incap = 0;
static char *g_line = NULL;
static size_t g_linelen = 0;
static int g_line_ready = 0;

static int ensure_inbuf(size_t need) {
    if (g_incap >= need) return 1;
    size_t ncap = g_incap ? g_incap : 65536;
    while (ncap < need) ncap *= 2;
    char *p = (char *)realloc(g_inbuf, ncap);
    if (!p) return 0;
    g_inbuf = p;
    g_incap = ncap;
    return 1;
}

// Reads one newline-terminated line from stdin into out (newline stripped).
// timeout_ms < 0 blocks until a line or EOF; 0 polls without blocking.
// Returns the line length, 0 on timeout, -1 on EOF. If the line does not fit
// in out_cap-1 bytes, it is kept pending and the full length is returned.
int32_t blood_stdin_readline(int32_t timeout_ms, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return -1;
    for (;;) {
        if (g_line_ready) {
            if (out_cap > g_linelen) {
                memcpy(out, g_line, g_linelen);
                out[g_linelen] = 0;
                g_line_ready = 0;
                return (int32_t)g_linelen;
            }
            out[0] = 0;
            return (int32_t)g_linelen;
        }
        if (g_inlen > 0) {
            char *nl = (char *)memchr(g_inbuf, '\n', g_inlen);
            if (nl) {
                size_t len = (size_t)(nl - g_inbuf);
                size_t n = len;
                if (n > 0 && g_inbuf[n - 1] == '\r') n -= 1;
                char *line = (char *)malloc(n + 1);
                if (!line) return -1;
                memcpy(line, g_inbuf, n);
                line[n] = 0;
                size_t rest = g_inlen - (len + 1);
                memmove(g_inbuf, g_inbuf + len + 1, rest);
                g_inlen = rest;
                free(g_line);
                g_line = line;
                g_linelen = n;
                g_line_ready = 1;
                continue;
            }
        }
        if (!ensure_inbuf(g_inlen + 65536)) return -1;
        struct pollfd pfd;
        pfd.fd = 0;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, timeout_ms);
        if (pr == 0) return 0;
        if (pr < 0) return -1;
        ssize_t r = read(0, g_inbuf + g_inlen, g_incap - g_inlen);
        if (r <= 0) return -1;
        g_inlen += (size_t)r;
    }
}

// Returns free heap pages to the OS. macOS malloc keeps freed large blocks
// resident ("Malloc Large (empty)"), which made idle serve processes hold
// 150MB+ after handling a session with base64 images; pressure relief releases
// them without touching live allocations.
void blood_release_memory(void) {
#ifdef __APPLE__
    malloc_zone_pressure_relief(NULL, 0);
#else
    malloc_trim(0);
#endif
}

// Writes the current executable's absolute path into out (NUL-terminated); returns length or -1.
int32_t blood_exe_path(char *out, size_t out_cap) {
    char buf[4096];
#ifdef __APPLE__
    uint32_t size = (uint32_t)sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) != 0) return -1;
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return -1;
    buf[n] = 0;
#endif
    size_t len = strlen(buf);
    if (len + 1 > out_cap) return -1;
    memcpy(out, buf, len + 1);
    return (int32_t)len;
}

extern int32_t blood_tool_call(const char *name, size_t name_len,
                               const char *args, size_t args_len,
                               char *out, size_t out_cap);

typedef struct {
    char *name;
    char *args;
    char *out;
    int64_t ms;
    int ok;
    size_t out_len;
} CallRec;

typedef struct {
    JSRuntime *rt;
    JSContext *ctx;
    char *out;
    size_t out_len, out_cap;
    int64_t deadline_ms;
    int timed_out;
    CallRec *calls;
    size_t ncalls, calls_cap;
    char *call_buf;
    size_t call_cap;
    char *res;
    size_t res_len;
    // Progress sink: nested tools.* calls are reported in real time to the run's
    // trace file and (in serve mode) to the client event stream on event_fd.
    char *trace_path;
    uint64_t trace_t0_ms;
    int64_t sink_c0_ms;
    uint64_t trace_seq;
    int event_fd;
    uint64_t depth;
} QjsHost;

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int interrupt_cb(JSRuntime *rt, void *opaque) {
    QjsHost *h = (QjsHost *)opaque;
    if (h->deadline_ms > 0 && now_ms() > h->deadline_ms) { h->timed_out = 1; return 1; }
    return 0;
}

static void out_append(QjsHost *h, const char *s, size_t n) {
    if (h->out_len + n + 1 > h->out_cap) {
        size_t ncap = (h->out_cap ? h->out_cap * 2 : 4096);
        while (ncap < h->out_len + n + 1) ncap *= 2;
        char *p = (char *)realloc(h->out, ncap);
        if (!p) return;
        h->out = p; h->out_cap = ncap;
    }
    memcpy(h->out + h->out_len, s, n);
    h->out_len += n;
    h->out[h->out_len] = 0;
}

static JSValue js_text(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    QjsHost *h = (QjsHost *)JS_GetContextOpaque(ctx);
    for (int i = 0; i < argc; i++) {
        const char *s = JS_ToCString(ctx, argv[i]);
        if (!s) return JS_EXCEPTION;
        if (i) out_append(h, " ", 1);
        out_append(h, s, strlen(s));
        JS_FreeCString(ctx, s);
    }
    out_append(h, "\n", 1);
    return JS_UNDEFINED;
}

static void calls_reset(QjsHost *h) {
    for (size_t i = 0; i < h->ncalls; i++) { free(h->calls[i].name); free(h->calls[i].args); free(h->calls[i].out); }
    h->ncalls = 0;
}

static void calls_push(QjsHost *h, const char *name, const char *args, int64_t ms, int ok, size_t out_len, const char *out, size_t out_n) {
    if (h->ncalls == h->calls_cap) {
        size_t ncap = h->calls_cap ? h->calls_cap * 2 : 16;
        CallRec *p = (CallRec *)realloc(h->calls, ncap * sizeof(CallRec));
        if (!p) return;
        h->calls = p; h->calls_cap = ncap;
    }
    CallRec *c = &h->calls[h->ncalls++];
    c->name = strdup(name ? name : "");
    c->args = strdup(args ? args : "");
    // Keep a short snippet of the tool result so the harness can report
    // structured details (e.g. background job pid/state) to the client.
    size_t sn = (out && out_n < 600) ? out_n : (out ? 600 : 0);
    // Cut on a UTF-8 character boundary: drop continuation bytes and the
    // leading byte of a character that would be left incomplete, otherwise
    // the snippet is invalid UTF-8 and the whole eval output fails to decode.
    while (sn > 0) {
        unsigned char c = (unsigned char)out[sn - 1];
        if ((c & 0xC0) == 0x80) { sn--; continue; }
        if (c >= 0xC0) sn--;
        break;
    }
    c->out = (char *)malloc(sn + 1);
    if (c->out) { memcpy(c->out, out ? out : "", sn); c->out[sn] = 0; } else { c->out = strdup(""); }
    c->ms = ms; c->ok = ok; c->out_len = out_len;
}

static int64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void bridge_emit(QjsHost *h, int is_end, const char *tool, const char *args, int64_t ms, int ok, int out_len);

static JSValue js_call_tool(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    QjsHost *h = (QjsHost *)JS_GetContextOpaque(ctx);
    if (argc < 1) return JS_ThrowTypeError(ctx, "tool name required");
    const char *name = JS_ToCString(ctx, argv[0]);
    if (!name) return JS_EXCEPTION;
    const char *args = argc > 1 ? JS_ToCString(ctx, argv[1]) : "";
    if (!args) { JS_FreeCString(ctx, name); return JS_EXCEPTION; }
    if (!h->call_buf) { h->call_cap = 1 << 20; h->call_buf = (char *)malloc(h->call_cap); }
    char *buf = h->call_buf;
    if (!buf) { JS_FreeCString(ctx, name); JS_FreeCString(ctx, args); return JS_ThrowOutOfMemory(ctx); }
    int64_t t0 = now_ns();
    bridge_emit(h, 0, name, args, 0, 1, 0);
    int32_t n = blood_tool_call(name, strlen(name), args, strlen(args), buf, h->call_cap);
    int64_t ms = (now_ns() - t0) / 1000000LL;
    // Time spent waiting on a tool does not count against the JS execution budget:
    // the interrupt handler only sees JS code, so extend the deadline by the wait.
    if (h->deadline_ms > 0) h->deadline_ms += ms;
    int ok = 1;
    if (n >= 0 && strstr(buf, "\"is_error\":true") != NULL) ok = 0;
    bridge_emit(h, 1, name, args, ms, ok, n >= 0 ? (int)n : 0);
    calls_push(h, name, args, ms, ok, n >= 0 ? (size_t)n : 0, buf, n >= 0 ? (size_t)n : 0);
    JS_FreeCString(ctx, name);
    JS_FreeCString(ctx, args);
    if (n < 0) { return JS_ThrowInternalError(ctx, "tool bridge failed"); }
    JSValue r = JS_NewStringLen(ctx, buf, (size_t)n);
    return r;
}

QjsHost *qjs_new(uint64_t mem_bytes, uint64_t stack_bytes) {
    QjsHost *h = (QjsHost *)calloc(1, sizeof(QjsHost));
    if (!h) return NULL;
    h->event_fd = -1;
    h->rt = JS_NewRuntime();
    if (!h->rt) { free(h); return NULL; }
    if (mem_bytes) JS_SetMemoryLimit(h->rt, (size_t)mem_bytes);
    if (stack_bytes) JS_SetMaxStackSize(h->rt, (size_t)stack_bytes);
    JS_SetInterruptHandler(h->rt, interrupt_cb, h);
    h->ctx = JS_NewContext(h->rt);
    if (!h->ctx) { JS_FreeRuntime(h->rt); free(h); return NULL; }
    JS_SetContextOpaque(h->ctx, h);
    JSValue g = JS_GetGlobalObject(h->ctx);
    JS_SetPropertyStr(h->ctx, g, "text", JS_NewCFunction(h->ctx, js_text, "text", 1));
    JS_SetPropertyStr(h->ctx, g, "__call_tool", JS_NewCFunction(h->ctx, js_call_tool, "__call_tool", 2));
    JS_FreeValue(h->ctx, g);
    const char *boot =
        "globalThis.tools = new Proxy({}, { get: (_, name) => (args) => new Promise((resolve, reject) => { try { resolve(JSON.parse(__call_tool(String(name), JSON.stringify(args === undefined ? {} : args)))); } catch (e) { reject(e); } }) });"
        "globalThis.__store = Object.create(null);"
        "globalThis.__staged = null;"
        "globalThis.__staged_deleted = null;"
        "globalThis.store = function(key, value) {"
        "  const k = String(key);"
        "  if (globalThis.__staged === null) { globalThis.__staged = Object.create(null); globalThis.__staged_deleted = Object.create(null); }"
        "  if (value === undefined) { globalThis.__staged_deleted[k] = true; delete globalThis.__staged[k]; return; }"
        "  let json; try { json = JSON.stringify(value); } catch (e) { throw new Error('store: value is not JSON-serializable: ' + e.message); }"
        "  if (json === undefined) throw new Error('store: value is not JSON-serializable');"
        "  if (json.length > 262144) throw new Error('store: value for key ' + k + ' is ' + json.length + ' chars of JSON, over the 262144 limit');"
        "  let total = 0;"
        "  for (const kk in globalThis.__store) { if (!(kk in globalThis.__staged) && !(kk in globalThis.__staged_deleted)) total += globalThis.__store[kk].length; }"
        "  for (const kk in globalThis.__staged) total += globalThis.__staged[kk].length;"
        "  if (total > 1048576) throw new Error('store: total stored JSON is ' + total + ' chars, over the 1048576 limit');"
        "  globalThis.__staged[k] = json; delete globalThis.__staged_deleted[k];"
        "};"
        "globalThis.load = function(key) {"
        "  const k = String(key);"
        "  if (globalThis.__staged !== null && k in globalThis.__staged) return JSON.parse(globalThis.__staged[k]);"
        "  if (globalThis.__staged !== null && k in globalThis.__staged_deleted) return undefined;"
        "  if (k in globalThis.__store) return JSON.parse(globalThis.__store[k]);"
        "  return undefined;"
        "};"
        "globalThis.__store_commit = function() { if (globalThis.__staged !== null) { for (const k in globalThis.__staged_deleted) delete globalThis.__store[k]; for (const k in globalThis.__staged) globalThis.__store[k] = globalThis.__staged[k]; } globalThis.__staged = null; globalThis.__staged_deleted = null; };"
        "globalThis.__store_discard = function() { globalThis.__staged = null; globalThis.__staged_deleted = null; };";
    JSValue b = JS_Eval(h->ctx, boot, strlen(boot), "<boot>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(b)) { JS_FreeValue(h->ctx, b); return h; }
    JS_FreeValue(h->ctx, b);
    return h;
}

void qjs_free(QjsHost *h) {
    if (!h) return;
    if (h->ctx) JS_FreeContext(h->ctx);
    if (h->rt) JS_FreeRuntime(h->rt);
    calls_reset(h);
    free(h->calls);
    free(h->out);
    free(h->call_buf);
    free(h->res);
    free(h->trace_path);
    free(h);
}

static void json_escape(QjsHost *dst, const char *s, size_t n) {
    out_append(dst, "\"", 1);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            case '"': out_append(dst, "\\\"", 2); break;
            case '\\': out_append(dst, "\\\\", 2); break;
            case '\n': out_append(dst, "\\n", 2); break;
            case '\r': out_append(dst, "\\r", 2); break;
            case '\t': out_append(dst, "\\t", 2); break;
            default:
                if (c < 0x20) { char tmp[8]; snprintf(tmp, sizeof tmp, "\\u%04x", c); out_append(dst, tmp, 6); }
                else out_append(dst, (const char *)&c, 1);
        }
    }
    out_append(dst, "\"", 1);
}

// ---- progress sink ----

static uint64_t sink_wall_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

// Length of s after clipping to at most cap bytes on a UTF-8 boundary.
static size_t utf8_clip(const char *s, size_t n, size_t cap) {
    if (n <= cap) return n;
    size_t k = cap;
    while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) k--;
    return k;
}

static void sink_trace_append(const char *path, const char *line, size_t n) {
    FILE *f = fopen(path, "ab");
    if (!f) return;
    fwrite(line, 1, n, f);
    fclose(f);
}

// Emits one nested-tool event: a trace line (nested_tool_start/end, same shape
// as Blood's trace_emit) and, in serve mode, a client event on event_fd.
static void bridge_emit(QjsHost *h, int is_end, const char *tool, const char *args, int64_t ms, int ok, int out_len) {
    if (!h) return;
    int want_trace = h->trace_path && h->trace_path[0];
    if (!want_trace && h->event_fd < 0) return;
    const char *nm = tool ? tool : "";
    const char *ar = args ? args : "";
    size_t nm_n = strlen(nm), ar_n = strlen(ar);
    uint64_t t_ms = h->trace_t0_ms + (uint64_t)(now_ms() - h->sink_c0_ms);
    QjsHost tmp;
    memset(&tmp, 0, sizeof tmp);
    if (want_trace) {
        char head[256];
        int n = snprintf(head, sizeof head, "{\"type\":\"%s\",\"seq\":%llu,\"t_ms\":%llu,\"wall_ns\":%llu,\"depth\":%llu,\"tool\":",
            is_end ? "nested_tool_end" : "nested_tool_start",
            (unsigned long long)++h->trace_seq, (unsigned long long)t_ms,
            (unsigned long long)sink_wall_ns(), (unsigned long long)h->depth);
        out_append(&tmp, head, (size_t)n);
        json_escape(&tmp, nm, nm_n);
        out_append(&tmp, ",\"args\":", 8);
        json_escape(&tmp, ar, utf8_clip(ar, ar_n, 1000));
        if (is_end) {
            char tail[160];
            int m = snprintf(tail, sizeof tail, ",\"ms\":%lld,\"ok\":%s,\"out_len\":%d",
                (long long)ms, ok ? "true" : "false", out_len);
            out_append(&tmp, tail, (size_t)m);
        }
        out_append(&tmp, "}\n", 2);
        sink_trace_append(h->trace_path, tmp.out, tmp.out_len);
        tmp.out_len = 0;
        if (tmp.out) tmp.out[0] = 0;
    }
    if (h->event_fd >= 0) {
        char head[160];
        int n = snprintf(head, sizeof head, "{\"type\":\"%s\",\"depth\":%llu,\"tool\":",
            is_end ? "tool.nested.end" : "tool.nested.start", (unsigned long long)h->depth);
        out_append(&tmp, head, (size_t)n);
        json_escape(&tmp, nm, nm_n);
        out_append(&tmp, ",\"args\":", 8);
        json_escape(&tmp, ar, utf8_clip(ar, ar_n, 300));
        if (is_end) {
            char tail[128];
            int m = snprintf(tail, sizeof tail, ",\"ms\":%lld,\"ok\":%s", (long long)ms, ok ? "true" : "false");
            out_append(&tmp, tail, (size_t)m);
        }
        out_append(&tmp, "}\n", 2);
        size_t off = 0;
        while (off < tmp.out_len) {
            ssize_t w = write(h->event_fd, tmp.out + off, tmp.out_len - off);
            if (w <= 0) break;
            off += (size_t)w;
        }
    }
    free(tmp.out);
}

// Configures where the bridge reports nested tool progress. path "" disables
// trace output; event_fd < 0 disables client events (non-serve modes).
void qjs_set_sink(QjsHost *h, const char *path, size_t path_len, uint64_t elapsed_ms, uint64_t seq, int32_t event_fd, uint64_t depth) {
    if (!h) return;
    free(h->trace_path);
    h->trace_path = NULL;
    if (path && path_len > 0) {
        char *p = (char *)malloc(path_len + 1);
        if (p) { memcpy(p, path, path_len); p[path_len] = 0; h->trace_path = p; }
    }
    h->trace_t0_ms = elapsed_ms;
    h->sink_c0_ms = now_ms();
    h->trace_seq = seq;
    h->event_fd = event_fd;
    h->depth = depth;
}

uint64_t qjs_get_seq(QjsHost *h) { return h ? h->trace_seq : 0; }

// Appends ,"calls":[{"name":..,"ms":..,"ok":..,"args":..,"out_len":..}] to a JSON builder.
static void append_calls(QjsHost *dst, QjsHost *h) {
    if (h->ncalls == 0) { out_append(dst, ",\"calls\":[]", 11); return; }
    out_append(dst, ",\"calls\":[", 10);
    for (size_t i = 0; i < h->ncalls; i++) {
        CallRec *c = &h->calls[i];
        if (i) out_append(dst, ",", 1);
        out_append(dst, "{\"name\":", 8);
        json_escape(dst, c->name, strlen(c->name));
        char tmp[96];
        snprintf(tmp, sizeof tmp, ",\"ms\":%lld,\"ok\":%s,\"out_len\":%zu,\"args\":",
                 (long long)c->ms, c->ok ? "true" : "false", c->out_len);
        out_append(dst, tmp, strlen(tmp));
        json_escape(dst, c->args, strlen(c->args));
        out_append(dst, ",\"out\":", 7);
        json_escape(dst, c->out ? c->out : "", c->out ? strlen(c->out) : 0);
        out_append(dst, "}", 1);
    }
    out_append(dst, "]", 1);
}

static void call_global0(QjsHost *h, const char *name) {
    if (!h->ctx) return;
    JSValue g = JS_GetGlobalObject(h->ctx);
    JSValue fn = JS_GetPropertyStr(h->ctx, g, name);
    if (JS_IsFunction(h->ctx, fn)) {
        JSValue r = JS_Call(h->ctx, fn, g, 0, NULL);
        JS_FreeValue(h->ctx, r);
    }
    JS_FreeValue(h->ctx, fn);
    JS_FreeValue(h->ctx, g);
}

// Wrap code in an async IIFE and compile only (no execution).
static JSValue compile_wrapped(JSContext *ctx, const char *code, size_t code_len) {
    const char *pre = "(async () => {\n";
    const char *post = "\n})()";
    size_t wlen = strlen(pre) + code_len + strlen(post) + 1;
    char *wrapped = (char *)malloc(wlen);
    if (!wrapped) return JS_EXCEPTION;
    memcpy(wrapped, pre, strlen(pre));
    memcpy(wrapped + strlen(pre), code, code_len);
    memcpy(wrapped + strlen(pre) + code_len, post, strlen(post) + 1);
    JSValue compiled = JS_Eval(ctx, wrapped, wlen - 1, "<codemode>", JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
    free(wrapped);
    return compiled;
}

static int get_int_prop(JSContext *ctx, JSValueConst obj, const char *name, int *out) {
    JSValue v = JS_GetPropertyStr(ctx, obj, name);
    if (JS_IsException(v)) { JSValue e = JS_GetException(ctx); JS_FreeValue(ctx, e); return 0; }
    int ok = 0;
    if (!JS_IsUndefined(v) && !JS_IsNull(v)) {
        int32_t n = 0;
        if (JS_ToInt32(ctx, &n, v) == 0) { *out = (int)n; ok = 1; }
        else { JSValue e = JS_GetException(ctx); JS_FreeValue(ctx, e); }
    }
    JS_FreeValue(ctx, v);
    return ok;
}

static void get_line_text(const char *code, size_t len, int line, char *out, size_t cap) {
    if (cap == 0) return;
    out[0] = 0;
    if (line < 1) line = 1;
    size_t i = 0; int cur = 1;
    while (i < len && cur < line) { if (code[i] == '\n') cur++; i++; }
    size_t start = i;
    while (i < len && code[i] != '\n') i++;
    size_t end = i;
    if (end > start && code[end - 1] == '\r') end--;
    size_t n = end - start;
    if (n >= cap) n = cap - 1;
    memcpy(out, code + start, n);
    out[n] = 0;
}

static int backtick_escaped(const char *code, size_t i) {
    size_t j = i; int slashes = 0;
    while (j > 0 && code[j - 1] == '\\') { slashes++; j--; }
    return (slashes % 2) != 0;
}

// Escape inner unescaped backticks of one candidate template literal span
// (positions pos[a]..pos[b]); optionally also escape interpolation markers.
// Returns a malloc'd repaired source only if the whole result compiles.
static char *try_repair_template_literal(JSContext *ctx, const char *code, size_t len, int escape_interpolations) {
    size_t pos[97];
    int npos = 0;
    for (size_t i = 0; i < len; i++) {
        if (code[i] == '`' && !backtick_escaped(code, i)) {
            if (npos >= 96) return NULL;
            pos[npos++] = i;
        }
    }
    int min_gap = escape_interpolations ? 1 : 2;
    if (npos < min_gap + 1) return NULL;
    int attempts = 0;
    for (int a = 0; a < npos - min_gap; a++) {
        for (int b = npos - 1; b >= a + min_gap; b--) {
            if (++attempts > 2000) return NULL;
            size_t start = pos[a], end = pos[b];
            size_t cap = len * 2 + 64;
            char *cand = (char *)malloc(cap);
            if (!cand) return NULL;
            size_t w = 0;
            memcpy(cand, code, start + 1); w = start + 1;
            size_t last = start + 1;
            for (int k = a + 1; k < b; k++) {
                size_t pk = pos[k];
                memcpy(cand + w, code + last, pk - last); w += pk - last;
                cand[w++] = '\\'; cand[w++] = '`';
                last = pk + 1;
            }
            memcpy(cand + w, code + last, end - last); w += end - last;
            size_t tail_start = w;
            memcpy(cand + w, code + end, len - end); w += len - end;
            cand[w] = 0;
            if (escape_interpolations) {
                char *out2 = (char *)malloc(w * 2 + 64);
                if (!out2) { free(cand); return NULL; }
                size_t w2 = 0;
                for (size_t i = 0; i < w; i++) {
                    char c = cand[i];
                    if (i >= start + 1 && i < tail_start && c == '$' && i + 1 < tail_start && cand[i + 1] == '{' && !backtick_escaped(cand, i)) {
                        out2[w2++] = '\\';
                    }
                    out2[w2++] = c;
                }
                out2[w2] = 0;
                free(cand);
                cand = out2; w = w2;
            }
            JSValue c = compile_wrapped(ctx, cand, w);
            if (!JS_IsException(c)) {
                JS_FreeValue(ctx, c);
                return cand;
            }
            JSValue e = JS_GetException(ctx); JS_FreeValue(ctx, e);
            free(cand);
        }
    }
    return NULL;
}

// Conservative repair: escape inner backticks first; if that does not parse,
// also escape interpolation markers inside the candidate template literal.
// A script is changed only when the whole result parses; valid scripts are never touched.
static char *try_repair_template_backticks(JSContext *ctx, const char *code, size_t len) {
    char *r = try_repair_template_literal(ctx, code, len, 0);
    if (r) return r;
    return try_repair_template_literal(ctx, code, len, 1);
}

// Repair raw newlines inside single/double-quoted string literals: JS strings
// cannot span lines, so a shell command or JSON snippet pasted with real
// newlines fails with "unexpected end of string". Each raw newline inside a
// '...' or "..." literal becomes a \n escape. Comments and template literals
// are copied untouched (0x60 is a backtick). A script is changed only when the
// whole result compiles; valid scripts are never touched.
static char *try_repair_multiline_string(JSContext *ctx, const char *code, size_t len) {
    char *cand = (char *)malloc(len * 2 + 64);
    if (!cand) return NULL;
    size_t w = 0;
    int changed = 0;
    size_t i = 0;
    while (i < len) {
        char c = code[i];
        if (c == '/' && i + 1 < len && code[i + 1] == '/') {
            while (i < len && code[i] != '\n') cand[w++] = code[i++];
            continue;
        }
        if (c == '/' && i + 1 < len && code[i + 1] == '*') {
            cand[w++] = code[i++];
            cand[w++] = code[i++];
            while (i < len) {
                if (code[i] == '*' && i + 1 < len && code[i + 1] == '/') {
                    cand[w++] = code[i++];
                    cand[w++] = code[i++];
                    break;
                }
                cand[w++] = code[i++];
            }
            continue;
        }
        if (c == 0x60) {
            cand[w++] = code[i++];
            while (i < len) {
                char t = code[i];
                if (t == '\\' && i + 1 < len) {
                    cand[w++] = code[i++];
                    cand[w++] = code[i++];
                    continue;
                }
                cand[w++] = code[i++];
                if (t == 0x60) break;
            }
            continue;
        }
        if (c == '\'' || c == '"') {
            char q = c;
            cand[w++] = code[i++];
            while (i < len) {
                char t = code[i];
                if (t == '\\' && i + 1 < len) {
                    cand[w++] = code[i++];
                    cand[w++] = code[i++];
                    continue;
                }
                if (t == q) {
                    cand[w++] = code[i++];
                    break;
                }
                if (t == '\n') {
                    cand[w++] = '\\';
                    cand[w++] = 'n';
                    i++;
                    changed = 1;
                    continue;
                }
                if (t == '\r') { i++; continue; }
                cand[w++] = code[i++];
            }
            continue;
        }
        cand[w++] = code[i++];
    }
    cand[w] = 0;
    if (!changed) { free(cand); return NULL; }
    JSValue c2 = compile_wrapped(ctx, cand, w);
    if (!JS_IsException(c2)) {
        JS_FreeValue(ctx, c2);
        return cand;
    }
    JSValue e = JS_GetException(ctx); JS_FreeValue(ctx, e);
    free(cand);
    return NULL;
}


static void append_syntax_error_json(QjsHost *dst, JSContext *ctx, JSValueConst exc, const char *code, size_t code_len) {
    const char *raw = JS_ToCString(ctx, exc);
    const char *msg = raw ? raw : "syntax error";
    int line = 0, col = 0;
    int has_line = get_int_prop(ctx, exc, "lineNumber", &line);
    int has_col = get_int_prop(ctx, exc, "columnNumber", &col);
    int total = 1;
    for (size_t i = 0; i < code_len; i++) if (code[i] == '\n') total++;
    int user_line = 1;
    if (has_line && line > 1) user_line = line - 1;
    if (user_line > total) user_line = total;
    if (user_line < 1) user_line = 1;
    if (!has_col || col < 1) col = 1;
    char linetext[512];
    get_line_text(code, code_len, user_line, linetext, sizeof linetext);
    int strhint = (strstr(msg, "unexpected end of string") != NULL || strstr(msg, "unterminated string") != NULL);
    int hint = 0;
    if (strchr(code, '`') != NULL) {
        if (strstr(msg, "unexpected end") || strstr(msg, "unterminated") || strstr(msg, "unexpected token") || strstr(msg, "expecting") || strstr(msg, "Unexpected") || strstr(msg, "invalid")) hint = 1;
    }
    char composed[2048];
    if (has_line) {
        snprintf(composed, sizeof composed, "%s at line %d, column %d\nSource: %s\nNo commands or tools were run. Fix that line and retry.", msg, user_line, col, linetext);
    } else {
        snprintf(composed, sizeof composed, "%s\nNo commands or tools were run. Fix that line and retry.", msg);
    }
    out_append(dst, "{\"ok\":false,\"error\":", 20);
    json_escape(dst, composed, strlen(composed));
    char extra[128];
    snprintf(extra, sizeof extra, ",\"line\":%d,\"column\":%d,\"source\":", user_line, col);
    out_append(dst, extra, strlen(extra));
    json_escape(dst, linetext, strlen(linetext));
    if (strhint) {
        const char *h2 = ",\"hint\":\"Likely cause: a single- or double-quoted string literal contains a raw newline (JS strings cannot span lines). Keep the command on one line, escape newlines as \\\\n, or use a template literal (backticks); prefer tools.write for multi-line content.\"";
        out_append(dst, h2, strlen(h2));
    } else if (hint) {
        const char *h = ",\"hint\":\"Likely cause: an unescaped template-string backtick or ${} inside embedded Markdown/Python/code. Escape literal backticks as \\\\` and interpolation as \\\\${}, or pass the content through tools.write/tools.edit without a template literal.\"";
        out_append(dst, h, strlen(h));
    }
    if (raw) JS_FreeCString(ctx, raw);
}

// Evaluate code; writes a JSON object {"ok":bool,"output":str,"error":str} into out.
// Returns bytes written (excluding NUL) or -1 on internal error.
static int32_t qjs_eval_core(QjsHost *h, const char *code, size_t code_len, uint32_t timeout_ms, char **res_out) {
    h->out_len = 0;
    if (h->out) h->out[0] = 0;
    h->timed_out = 0;
    calls_reset(h);
    h->deadline_ms = timeout_ms ? now_ms() + (int64_t)timeout_ms : 0;

    // Syntax preflight: compile only; on failure try a conservative template-literal repair.
    JSValue compiled = compile_wrapped(h->ctx, code, code_len);
    int repaired = 0;
    if (JS_IsException(compiled)) {
        JSValue orig_exc = JS_GetException(h->ctx);
        char *fixed = try_repair_template_backticks(h->ctx, code, code_len);
        if (!fixed) {
            const char *m0 = JS_ToCString(h->ctx, orig_exc);
            int str_end = m0 && (strstr(m0, "unexpected end of string") || strstr(m0, "unterminated string"));
            if (m0) JS_FreeCString(h->ctx, m0);
            if (str_end) fixed = try_repair_multiline_string(h->ctx, code, code_len);
        }
        if (fixed) {
            JSValue c2 = compile_wrapped(h->ctx, fixed, strlen(fixed));
            if (!JS_IsException(c2)) {
                JS_FreeValue(h->ctx, orig_exc);
                compiled = c2;
                repaired = 1;
            } else {
                JSValue e2 = JS_GetException(h->ctx);
                JS_FreeValue(h->ctx, e2);
            }
            free(fixed);
        }
        if (!repaired) {
            QjsHost tmp = {0};
            append_syntax_error_json(&tmp, h->ctx, orig_exc, code, code_len);
            append_calls(&tmp, h);
            out_append(&tmp, "}", 1);
            call_global0(h, "__store_discard");
            JS_FreeValue(h->ctx, orig_exc);
            int32_t n = (int32_t)tmp.out_len;
            *res_out = tmp.out;
            return n;
        }
    }
    JSValue val = JS_EvalFunction(h->ctx, compiled);
    if (JS_IsException(val)) {
        JSValue exc = JS_GetException(h->ctx);
        const char *msg = JS_ToCString(h->ctx, exc);
        // An exception can stringify to "" (throw "", throw null); keep a
        // non-empty diagnostic so the model and the trace never see a bare
        // {"ok":false,"error":""} with no clue what happened.
        const char *emsg = h->timed_out ? "timed out" : ((msg && msg[0]) ? msg : "error: exception with empty message");
        QjsHost tmp = {0};
        out_append(&tmp, "{\"ok\":false,\"error\":", 20);
        json_escape(&tmp, emsg, strlen(emsg));
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
        call_global0(h, "__store_discard");
        if (msg) JS_FreeCString(h->ctx, msg);
        JS_FreeValue(h->ctx, exc);
        int32_t n = (int32_t)tmp.out_len;
        *res_out = tmp.out;
        return n;
    }
    // Drain pending jobs (promise resolution).
    JSContext *jobctx = NULL;
    int rc;
    while ((rc = JS_ExecutePendingJob(h->rt, &jobctx)) > 0) { }
    if (h->timed_out) {
        QjsHost tmp = {0};
        out_append(&tmp, "{\"ok\":false,\"error\":\"timed out\"", 31);
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
        call_global0(h, "__store_discard");
        int32_t n = (int32_t)tmp.out_len;
        *res_out = tmp.out;
        JS_FreeValue(h->ctx, val);
        return n;
    }
    QjsHost tmp = {0};
    JSPromiseStateEnum st = JS_PromiseState(h->ctx, val);
    if (st == JS_PROMISE_REJECTED) {
        JSValue exc = JS_PromiseResult(h->ctx, val);
        const char *msg = JS_ToCString(h->ctx, exc);
        const char *emsg = h->timed_out ? "timed out" : ((msg && msg[0]) ? msg : "rejected with an empty value");
        out_append(&tmp, "{\"ok\":false,\"error\":", 20);
        json_escape(&tmp, emsg, strlen(emsg));
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
        call_global0(h, "__store_discard");
        if (msg) JS_FreeCString(h->ctx, msg);
        JS_FreeValue(h->ctx, exc);
    } else {
        call_global0(h, "__store_commit");
        out_append(&tmp, "{\"ok\":true,\"output\":", 20);
        json_escape(&tmp, h->out ? h->out : "", h->out_len);
        if (repaired) out_append(&tmp, ",\"repaired\":true", 16);
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
    }
    JS_FreeValue(h->ctx, val);
    int32_t n = (int32_t)tmp.out_len;
    *res_out = tmp.out;
    return n;
}

// Evaluate code; writes a JSON object {"ok":bool,"output":str,"error":str} into out.
// Returns bytes written (excluding NUL) or -1 on internal error.
int32_t qjs_eval(QjsHost *h, const char *code, size_t code_len, uint32_t timeout_ms,
                 char *out, size_t out_cap) {
    char *res = NULL;
    int32_t n = qjs_eval_core(h, code, code_len, timeout_ms, &res);
    if (n < 0) { free(res); return -1; }
    if ((size_t)n + 1 > out_cap) { free(res); return -1; }
    memcpy(out, res, (size_t)n + 1);
    free(res);
    return n;
}

// Evaluate code; keeps the JSON result in the host (h->res) and returns its length, or -1.
int32_t qjs_eval_buf(QjsHost *h, const char *code, size_t code_len, uint32_t timeout_ms) {
    char *res = NULL;
    int32_t n = qjs_eval_core(h, code, code_len, timeout_ms, &res);
    free(h->res);
    h->res = res;
    h->res_len = n >= 0 ? (size_t)n : 0;
    return n;
}

// Copy the pending host result into out; returns length or -1 when it does not fit.
int32_t qjs_eval_copy(QjsHost *h, char *out, size_t out_cap) {
    if (!h->res || h->res_len + 1 > out_cap) return -1;
    memcpy(out, h->res, h->res_len + 1);
    return (int32_t)h->res_len;
}
