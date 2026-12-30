// qjs_host.c - minimal QuickJS host for Blood: eval JS with tools.* bridged to Blood.
#include "quickjs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

extern int32_t blood_tool_call(const char *name, size_t name_len,
                               const char *args, size_t args_len,
                               char *out, size_t out_cap);

typedef struct {
    char *name;
    char *args;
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
    for (size_t i = 0; i < h->ncalls; i++) { free(h->calls[i].name); free(h->calls[i].args); }
    h->ncalls = 0;
}

static void calls_push(QjsHost *h, const char *name, const char *args, int64_t ms, int ok, size_t out_len) {
    if (h->ncalls == h->calls_cap) {
        size_t ncap = h->calls_cap ? h->calls_cap * 2 : 16;
        CallRec *p = (CallRec *)realloc(h->calls, ncap * sizeof(CallRec));
        if (!p) return;
        h->calls = p; h->calls_cap = ncap;
    }
    CallRec *c = &h->calls[h->ncalls++];
    c->name = strdup(name ? name : "");
    c->args = strdup(args ? args : "");
    c->ms = ms; c->ok = ok; c->out_len = out_len;
}

static int64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static JSValue js_call_tool(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
    QjsHost *h = (QjsHost *)JS_GetContextOpaque(ctx);
    if (argc < 1) return JS_ThrowTypeError(ctx, "tool name required");
    const char *name = JS_ToCString(ctx, argv[0]);
    if (!name) return JS_EXCEPTION;
    const char *args = argc > 1 ? JS_ToCString(ctx, argv[1]) : "";
    if (!args) { JS_FreeCString(ctx, name); return JS_EXCEPTION; }
    char *buf = (char *)malloc(1 << 20);
    if (!buf) { JS_FreeCString(ctx, name); JS_FreeCString(ctx, args); return JS_ThrowOutOfMemory(ctx); }
    int64_t t0 = now_ns();
    int32_t n = blood_tool_call(name, strlen(name), args, strlen(args), buf, 1 << 20);
    int64_t ms = (now_ns() - t0) / 1000000LL;
    int ok = 1;
    if (n >= 0 && strstr(buf, "\"is_error\":true") != NULL) ok = 0;
    calls_push(h, name, args, ms, ok, n >= 0 ? (size_t)n : 0);
    JS_FreeCString(ctx, name);
    JS_FreeCString(ctx, args);
    if (n < 0) { free(buf); return JS_ThrowInternalError(ctx, "tool bridge failed"); }
    JSValue r = JS_NewStringLen(ctx, buf, (size_t)n);
    free(buf);
    return r;
}

QjsHost *qjs_new(uint64_t mem_bytes, uint64_t stack_bytes) {
    QjsHost *h = (QjsHost *)calloc(1, sizeof(QjsHost));
    if (!h) return NULL;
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
        "globalThis.tools = new Proxy({}, { get: (_, name) => (args) => JSON.parse(__call_tool(String(name), JSON.stringify(args === undefined ? {} : args))) });"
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

// Appends ,"calls":[{"name":..,"ms":..,"ok":..,"args":..,"out_len":..}] to a JSON builder.
static void append_calls(QjsHost *dst, QjsHost *h) {
    if (h->ncalls == 0) { out_append(dst, ",\"calls\":[]", 12); return; }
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

// Evaluate code; writes a JSON object {"ok":bool,"output":str,"error":str} into out.
// Returns bytes written (excluding NUL) or -1 on internal error.
int32_t qjs_eval(QjsHost *h, const char *code, size_t code_len, uint32_t timeout_ms,
                 char *out, size_t out_cap) {
    h->out_len = 0;
    if (h->out) h->out[0] = 0;
    h->timed_out = 0;
    calls_reset(h);
    h->deadline_ms = timeout_ms ? now_ms() + (int64_t)timeout_ms : 0;

    // Wrap in async IIFE so top-level await works.
    const char *pre = "(async () => {\n";
    const char *post = "\n})()";
    size_t wlen = strlen(pre) + code_len + strlen(post) + 1;
    char *wrapped = (char *)malloc(wlen);
    if (!wrapped) return -1;
    memcpy(wrapped, pre, strlen(pre));
    memcpy(wrapped + strlen(pre), code, code_len);
    memcpy(wrapped + strlen(pre) + code_len, post, strlen(post) + 1);

    // Syntax preflight: compile only.
    JSValue compiled = JS_Eval(h->ctx, wrapped, wlen - 1, "<codemode>", JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(compiled)) {
        JSValue exc = JS_GetException(h->ctx);
        const char *msg = JS_ToCString(h->ctx, exc);
        QjsHost tmp = {0};
        out_append(&tmp, "{\"ok\":false,\"error\":", 21);
        json_escape(&tmp, msg ? msg : "syntax error", msg ? strlen(msg) : 13);
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
        call_global0(h, "__store_discard");
        if (msg) JS_FreeCString(h->ctx, msg);
        JS_FreeValue(h->ctx, exc);
        JS_FreeValue(h->ctx, compiled);
        free(wrapped);
        int32_t n = (int32_t)tmp.out_len;
        if ((size_t)n + 1 > out_cap) { free(tmp.out); return -1; }
        memcpy(out, tmp.out, (size_t)n + 1);
        free(tmp.out);
        return n;
    }
    JSValue val = JS_EvalFunction(h->ctx, compiled);
    free(wrapped);
    if (JS_IsException(val)) {
        JSValue exc = JS_GetException(h->ctx);
        const char *msg = JS_ToCString(h->ctx, exc);
        QjsHost tmp = {0};
        out_append(&tmp, "{\"ok\":false,\"error\":", 21);
        json_escape(&tmp, msg ? msg : "error", msg ? strlen(msg) : 5);
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
        call_global0(h, "__store_discard");
        if (msg) JS_FreeCString(h->ctx, msg);
        JS_FreeValue(h->ctx, exc);
        int32_t n = (int32_t)tmp.out_len;
        if ((size_t)n + 1 > out_cap) { free(tmp.out); return -1; }
        memcpy(out, tmp.out, (size_t)n + 1);
        free(tmp.out);
        return n;
    }
    // Drain pending jobs (promise resolution).
    JSContext *jobctx = NULL;
    int rc;
    while ((rc = JS_ExecutePendingJob(h->rt, &jobctx)) > 0) { }
    if (h->timed_out) {
        QjsHost tmp = {0};
        out_append(&tmp, "{\"ok\":false,\"error\":\"timed out\"", 29);
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
        call_global0(h, "__store_discard");
        int32_t n = (int32_t)tmp.out_len;
        if ((size_t)n + 1 > out_cap) { free(tmp.out); JS_FreeValue(h->ctx, val); return -1; }
        memcpy(out, tmp.out, (size_t)n + 1);
        free(tmp.out);
        JS_FreeValue(h->ctx, val);
        return n;
    }
    QjsHost tmp = {0};
    JSPromiseStateEnum st = JS_PromiseState(h->ctx, val);
    if (st == JS_PROMISE_REJECTED) {
        JSValue exc = JS_PromiseResult(h->ctx, val);
        const char *msg = JS_ToCString(h->ctx, exc);
        out_append(&tmp, "{\"ok\":false,\"error\":", 21);
        json_escape(&tmp, msg ? msg : "rejected", msg ? strlen(msg) : 8);
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
        call_global0(h, "__store_discard");
        if (msg) JS_FreeCString(h->ctx, msg);
        JS_FreeValue(h->ctx, exc);
    } else {
        call_global0(h, "__store_commit");
        out_append(&tmp, "{\"ok\":true,\"output\":", 20);
        json_escape(&tmp, h->out ? h->out : "", h->out_len);
        append_calls(&tmp, h);
        out_append(&tmp, "}", 1);
    }
    JS_FreeValue(h->ctx, val);
    int32_t n = (int32_t)tmp.out_len;
    if ((size_t)n + 1 > out_cap) { free(tmp.out); return -1; }
    memcpy(out, tmp.out, (size_t)n + 1);
    free(tmp.out);
    return n;
}
