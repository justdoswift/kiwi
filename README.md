# Sweetest

A minimal coding agent written entirely in [Blood](https://github.com/anomalyco/blood), with an embedded
QuickJS runtime for `codemode` (JavaScript that calls tools). Single small static-ish binary (~3.5 MB
on Linux), no external runtime, no Node/Bun.

## What it is

- **Blood** implements the agent loop, the OpenAI-compatible streaming client, the tool layer,
  the harness prompts and the JSONL tracer.
- **QuickJS** (vendored C, compiled into the binary) runs the model's `codemode` scripts; the model's
  only tool is `codemode`, and inside a script it calls `await tools.bash/read/write/edit/search/checklist`.
- **Harness prompts** are ported from Sweet 0.0.94 (the clean baseline without experimental
  toolmode/contract guidance): problem-solving, finishing checks, progress narration, time budget,
  codemode syntax, checklist, reasoning.

## Layout

| file | role |
|---|---|
| `main.blood` | CLI entry: `sweetest` (REPL in a terminal, help otherwise), `sweetest repl`, `sweetest tui`, `sweetest chat <prompt>`, `sweetest agent <prompt> [max_turns]`, `sweetest skills`, `sweetest sessions`, `sweetest serve --stdio`; the `@export("blood_tool_call")` bridge |
| `repl.blood` | interactive REPL: reads a line, runs one agent turn on a persistent session, streams the reply to stdout |
| `tui.blood` | full-screen TUI on `pkg/terminal`: Markdown-rendered transcript with scrolling, input box, streaming replies, thinking/elapsed timer, status bar, Ctrl-C abort; slash commands (`/help`, `/model`, `/image`, `/file`, `/new`, `/resume`, `/clear`, `/stats`, `/quit`) with a completion palette; image/file attachments via `/image`/`/file`, Ctrl+V clipboard image or pasted/dropped path; falls back to `repl` when stdin is not a TTY |
| `skills.blood` | Noodle-style skills: scans `.agents/skills/*/SKILL.md`, parses frontmatter (`name`, `description`, `schedule`), injects metadata-only into the prompt (body read on demand) |
| `agent.blood` | agent loop: messages, tool calls, retries, compaction, subagent recursion, trace events |
| `llm.blood` | OpenAI-compatible streaming chat client (SSE via `http.Client` + `http.SseParser`) |
| `tools.blood` | bash / read / write / edit / search / checklist implementations |
| `prompts.blood` | harness prompt text (from Sweet 0.0.94) |
| `trace.blood` | JSONL tracer (`sweetest-<wall_ns>-<pid>-agent.jsonl`) and `summary.jsonl` |
| `chat.blood` | `smoke_chat` / `simple_chat_body` helpers |
| `vendor/quickjs/` | QuickJS source (C) |
| `vendor/qjs_host.c` | C shim: runtime/context, memory+stack limits, timeout interrupt, `text()`, `store()`/`load()`, `tools` proxy to Blood, call timing, syntax errors with line/column/source line, conservative template-literal backtick repair |
| `eval/harbor/sweetest_agent.py` | Harbor adapter to run sweetest inside FHT tasks |
| `scripts/build-linux.sh` | builds `build/sweetest-linux-amd64` (Debian 12 + clang-16 + Blood 0.0.26 in docker) |
| `*_tests.blood` | `blood test` suite (22 tests) |

## Build and test

```bash
export PATH="$HOME/.blood/bin:$PATH"   # Blood 0.0.26+
blood check
blood test
blood build sweetest.main -o /tmp/sweetest
bash scripts/build-linux.sh            # Linux amd64 for FHT containers
```

The Linux build needs Docker (OrbStack) running. The script creates a persistent builder container
`sweetest-builder` on first use (clang-16 + Blood 0.0.26); later builds take ~40s.

## Run

```bash
export SWEETEST_BASE_URL=http://127.0.0.1:3425/v1   # OpenAI-compatible gateway
export SWEETEST_API_KEY=magpie
export SWEETEST_MODEL=openkodo/deepseek-v4.1-flash-1214
export SWEETEST_LOG_DIR=/tmp/sweetest-logs
export SWEETEST_TIME_BUDGET_SEC=1200

/tmp/sweetest --version
/tmp/sweetest --help
/tmp/sweetest                                  # interactive REPL (in a terminal)
/tmp/sweetest repl --resume <id>                # continue a saved session interactively
/tmp/sweetest tui                              # full-screen TUI (needs a TTY)
/tmp/sweetest skills
/tmp/sweetest agent "Fix the failing test in /app" 40
/tmp/sweetest agent --session work --max-turns 20 "First task..."
/tmp/sweetest agent --resume work "Follow-up question"
/tmp/sweetest sessions
/tmp/sweetest chat "Say hi in 3 words."
```

`agent` flags: `--session <id>` saves the run under a named session (continues it if it already exists), `--resume <id>` continues an existing session (errors if missing), `--max-turns N` sets a turn limit (default unlimited, like Sweet; a trailing numeric argument also works). Every agent run also auto-saves a session under a generated id and prints `session: <id>` on stderr at the end. The session file is JSONL (one message JSON object per line) at `$SWEETEST_SESSION_DIR` (default `~/.local/share/sweetest/sessions`). Content deltas stream to stderr live when stderr is a TTY (or `SWEETEST_STREAM=1`); stdout carries only the final answer. `sessions` lists saved sessions with message counts.

| env | meaning |
|---|---|
| `SWEETEST_BASE_URL` / `SWEETEST_API_KEY` / `SWEETEST_MODEL` | LLM endpoint |
| `SWEETEST_LOG_DIR` | where the trace JSONL and `summary.jsonl` are written (`SWEETEST_LOG=0` disables) |
| `SWEETEST_TIME_BUDGET_SEC` | time budget; adds the time-budget prompt and 50/75/90% reminders |
| `SWEETEST_OUTPUT_DIR` | where full bash outputs are saved when truncated (default `/tmp/sweetest-output`) |
| `SWEETEST_COMPACT_AT_TOKENS` | compact old tool results when the last prompt exceeded this (default 200000) |
| `SWEETEST_COMPACT_TOOL_CHARS` | max chars kept per old tool result when compacting (default 8000) |
| `SWEETEST_PROGRESS_REMINDER` | `1` (default) / `0` — disable the ephemeral progress reminder system message |
| `SWEETEST_RETRY_BASE_MS` | retry backoff base in ms (default 1000; retries transport/429/5xx/empty-stream up to 5 times) |
| `SWEETEST_SESSION_DIR` | where agent sessions are saved (default `~/.local/share/sweetest/sessions`) |
| `SWEETEST_STREAM` | `auto` (default: stderr is a TTY) / `1` / `0` — stream content deltas to stderr |
| `SWEETEST_MAX_TOKENS` | max completion tokens per request (default 65536) |
| `SWEETEST_REASONING_EFFORT` | `reasoning_effort` for the request (`none` / `low` / `high` / `max`; default unset (pass a value to send it as-is)) |
| `SWEETEST_BLOOD_SEARCH` | path to the `blood-search` binary used by `web_fetch` (default `~/.local/bin/blood-search`, else `blood-search` on PATH) |

## Tools (inside `codemode`)

- `await tools.bash({command, timeout_ms?, background?})` — `/bin/sh -c`; default timeout 300s (search commands 10s, download/install 30s); output over 12000 chars is truncated on line boundaries (head 1/3 + tail 2/3) and saved to `full_output_path`; `background: true` returns `pid`, `log_path`, `status_path`.
- `await tools.read({path, offset?, limit?})` — text lines (0-based offset, default limit 2000); image files (png/jpg/gif/webp/bmp) are attached to the tool result as an `image_url` block so the model can see them directly.
- `await tools.write({path, content})` — creates parent dirs if needed.
- `await tools.edit({path, old, new})` or `{path, edits: [{old, new}, ...]}` — exact replacement, each `old` must match exactly once; failures include a similarity-based hint with candidate lines.
- `await tools.search({pattern, path?, max_hits?, ignore_case?, glob?, files_only?})` — substring search across files (skips `.git`, `node_modules`, `target`, `build`, hidden files).
- `await tools.checklist({todos: [{text, status}]})` — renders the task checklist.
- `await tools.web_fetch({url, max_chars?, find?})` — fetch one `http(s)` URL as clean Markdown via [blood-search](https://github.com/lkukec22/blood-search) (`blood-search fetch <url> --max-chars=N [--find=TERM]`, 45s timeout, default max 12000 chars). Install: download the release binary to `~/.local/bin/blood-search` and `chmod +x` (or point `SWEETEST_BLOOD_SEARCH` at it). Returns `{output, chars, url}`.
- `store(key, value)` / `load(key)` — small JSON values that survive across `codemode` calls (committed only when the script succeeds; 256 KB per value, 1 MB total).

### subagent (top-level tool, alongside codemode)

`subagent({prompt, max_turns?})` runs a child agent synchronously: fresh context, its own QuickJS runtime, the same codemode tool (children do not get `subagent`, so depth is 1), its own trace file (`...-subagent.jsonl`), and returns the child's final report as the tool result. No parallel fan-out, no role registry — a simple delegation like fx's.
- `text(...)` — print output back to the model.

### Codemode syntax errors

A script that fails to parse never runs any tool. The error JSON carries the original line, column and source line (`"line"`, `"column"`, `"source"`, plus a readable `error` message). When the parse error looks like an unescaped backtick or `${...}` inside a JS template literal, the host retries once with inner backticks (and then interpolation markers) escaped; the repaired script is used only if the whole script parses (`"repaired": true`), otherwise the original error is returned.

## Trace

Each run writes `sweetest-<wall_ns>-<pid>-agent.jsonl` plus a one-line `summary.jsonl`:

`trace_start` → `user_prompt` → per turn: `turn_start`, `request` (duration_ms, ttft_ms, status, finish_reason, prompt_tokens, completion_tokens, content_chars, reasoning_chars, tool_calls), `assistant_content`, `assistant_reasoning`, `tool_call_start`, `tool_call_end` (duration_ms, ok, nested calls with per-tool ms/args/out_len), `turn_end` → optional `progress_reminder`, `time_reminder`, `stream_retry`, `compact`, `error` → `trace_end` (totals).

## FHT

```bash
PYTHONPATH=$PWD/eval/harbor harbor run \
  -d frontier-harness-eval/frontier-harness-eval@v1.1.0 \
  -a sweetest_agent:SweetestAgent -e docker --override-storage-mb 32768 \
  -i terminal-bench/bun-sourcemap-leak \
  --ak model=magpie/openkodo/deepseek-v4.1-flash-1214 --ak timeout_sec=1200 \
  -k 5 -n 5 --job-name sweetest-bun -o jobs-sweetest
```

Results so far: see `eval/FHT_RESULTS.md` (n=5: bun 0/5, failed mean 3.8; cargo 0/5, failed mean 10.0;
Sweet 0.0.94 baseline 0/5 with 2.4 / 7.4).

## serve --stdio (Candy client protocol)

`sweetest serve` speaks JSONL over stdio: stdin takes one request object per line, stdout emits
events and responses (nothing else is written to stdout; traces still go to `SWEETEST_LOG_DIR`).

Requests: `{"id":1,"method":"ping"}`, `session.list`, `session.new`, `session.load` (`session`),
`session.send` (`session`, `prompt`, optional `max_turns`).

Responses: `{"type":"response","id":1,"ok":true,"result":...}`.

Events during `session.send`: `turn.start`, `text.delta` (`text`), `content.end`, `tool.start`
(`id`, `name`, `args`), `tool.end` (`ok`, `duration_ms`, `output`, `error`, `nested`), `turn.end`
(`prompt_tokens`, `completion_tokens`), `error`, `run.end` (`turns`, `elapsed_ms`, token totals).
The process announces itself with `{"type":"ready"}`. Requests are handled one at a time.

