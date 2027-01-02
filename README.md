# Kiwi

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
| `main.blood` | CLI entry: `kiwi` (REPL in a terminal, help otherwise), `kiwi repl`, `kiwi tui`, `kiwi chat <prompt>`, `kiwi agent <prompt> [max_turns]`, `kiwi skills`, `kiwi sessions`, `kiwi serve --stdio`; the `@export("blood_tool_call")` bridge |
| `repl.blood` | interactive REPL: reads a line, runs one agent turn on a persistent session, streams the reply to stdout |
| `tui.blood` | full-screen TUI on `pkg/terminal`: Markdown-rendered transcript with scrolling, input box, streaming replies, thinking/elapsed timer, status bar, Ctrl-C abort; slash commands (`/help`, `/model`, `/image`, `/file`, `/new`, `/resume`, `/compact`, `/autocompact`, `/tree`, `/fork`, `/name`, `/clear`, `/stats`, `/quit`) with a completion palette; `/compact [instructions]` summarizes the conversation into the session, `/autocompact <1-99|off>` compacts before sending once context usage reaches the threshold, `/tree [n]` / `/fork [n]` switch to or branch from a historical user message, `/name <name>` labels the session; image/file attachments via `/image`/`/file`, Ctrl+V clipboard image or pasted/dropped path; falls back to `repl` when stdin is not a TTY |
| `skills.blood` | Noodle-style skills: scans `.agents/skills/*/SKILL.md`, parses frontmatter (`name`, `description`, `schedule`), injects metadata-only into the prompt (body read on demand) |
| `agent.blood` | agent loop: messages, tool calls, retries, compaction, subagent recursion, trace events |
| `llm.blood` | OpenAI-compatible streaming chat client (SSE via `http.Client` + `http.SseParser`) |
| `tools.blood` | bash / read / write / edit / search / checklist implementations |
| `prompts.blood` | harness prompt text (from Sweet 0.0.94) |
| `trace.blood` | JSONL tracer (`kiwi-<wall_ns>-<pid>-agent.jsonl`) and `summary.jsonl` |
| `chat.blood` | `smoke_chat` / `simple_chat_body` helpers |
| `vendor/quickjs/` | QuickJS source (C) |
| `vendor/qjs_host.c` | C shim: runtime/context, memory+stack limits, timeout interrupt, `text()`, `store()`/`load()`, `tools` proxy to Blood, call timing, syntax errors with line/column/source line, conservative template-literal backtick and multiline string repair, non-empty diagnostics for empty exceptions/rejections |
| `eval/harbor/kiwi_agent.py` | Harbor adapter to run kiwi inside FHT tasks |
| `scripts/build-linux.sh` | builds `build/kiwi-linux-amd64` (Debian 12 + clang-16 + Blood 0.0.26 in docker) |
| `*_tests.blood` | `blood test` suite (149 tests) |

## Build and test

```bash
export PATH="$HOME/.blood/bin:$PATH"   # Blood 0.0.26+
blood check
blood test
blood build kiwi.main -o /tmp/kiwi
bash scripts/build-linux.sh            # Linux amd64 for FHT containers
```

The Linux build needs Docker (OrbStack) running. The script creates a persistent builder container
`kiwi-builder` on first use (clang-16 + Blood 0.0.26); later builds take ~40s.

## Run

```bash
export KIWI_BASE_URL=http://127.0.0.1:3425/v1   # OpenAI-compatible gateway
export KIWI_API_KEY=magpie
export KIWI_MODEL=openkodo/deepseek-v4.1-flash-1214
export KIWI_LOG_DIR=/tmp/kiwi-logs
export KIWI_TIME_BUDGET_SEC=1200

/tmp/kiwi --version
/tmp/kiwi --help
/tmp/kiwi                                  # interactive REPL (in a terminal)
/tmp/kiwi repl --resume <id>                # continue a saved session interactively
/tmp/kiwi tui                              # full-screen TUI (needs a TTY)
/tmp/kiwi skills
/tmp/kiwi agent "Fix the failing test in /app" 40
/tmp/kiwi agent --session work --max-turns 20 "First task..."
/tmp/kiwi agent --resume work "Follow-up question"
/tmp/kiwi sessions
/tmp/kiwi chat "Say hi in 3 words."
```

`agent` flags: `--session <id>` saves the run under a named session (continues it if it already exists), `--resume <id>` continues an existing session (errors if missing), `--max-turns N` sets a turn limit (default unlimited, like Sweet; a trailing numeric argument also works). Every agent run also auto-saves a session under a generated id and prints `session: <id>` on stderr at the end. The session file is JSONL (one message JSON object per line) at `$KIWI_SESSION_DIR` (default `~/.local/share/kiwi/sessions`). Content deltas stream to stderr live when stderr is a TTY (or `KIWI_STREAM=1`); stdout carries only the final answer. `sessions` lists saved sessions with message counts.

| env | meaning |
|---|---|
| `KIWI_BASE_URL` / `KIWI_API_KEY` / `KIWI_MODEL` | LLM endpoint |
| `KIWI_LOG_DIR` | where the trace JSONL and `summary.jsonl` are written (`KIWI_LOG=0` disables) |
| `KIWI_TIME_BUDGET_SEC` | time budget; adds the time-budget prompt and 50/75/90% reminders |
| `KIWI_OUTPUT_DIR` | where full bash outputs are saved when truncated (default `/tmp/kiwi-output`) |
| `KIWI_COMPACT_AT_TOKENS` | compact old tool results when the last prompt exceeded this (default 120000) |
| `KIWI_COMPACT_TOOL_CHARS` | max chars kept per old tool result when compacting (default 4000) |
| `KIWI_HISTORY_MAX_CHARS` | max chars of stored history sent per request, cut at user-turn boundaries (default 300000; `off` disables) |
| `KIWI_IMAGE_DESCRIBE` | `on` (default) / `off` — attached/read images are read into text by the vision model and stored as text, never base64 |
| `KIWI_VISION_MODEL` | model used to describe images (default: same as `KIWI_MODEL`) |
| `KIWI_IMAGE_KEEP` | legacy base64 images kept at full resolution per request (default 0); older image blocks become a text placeholder in the request only |
| `KIWI_IMAGE_PLACEHOLDER` | `off` disables the placeholder rewrite for legacy base64 images |
| `KIWI_PROGRESS_REMINDER` | `1` (default) / `0` — disable the ephemeral progress reminder system message |
| `KIWI_RETRY_BASE_MS` | retry backoff base in ms (default 1000; retries transport/429/5xx/empty-stream up to 5 times) |
| `KIWI_SESSION_DIR` | where agent sessions are saved (default `~/.local/share/kiwi/sessions`) |
| `KIWI_STREAM` | `auto` (default: stderr is a TTY) / `1` / `0` — stream content deltas to stderr |
| `KIWI_MAX_TOKENS` | max completion tokens per request (default 65536) |
| `KIWI_REASONING_EFFORT` | `reasoning_effort` for the request (`none` / `low` / `high` / `max`; default unset (pass a value to send it as-is)) |
| `KIWI_BLOOD_SEARCH` | path to the `blood-search` binary used by `web_fetch` (default `~/.local/bin/blood-search`, else `blood-search` on PATH) |

## Tools (inside `codemode`)

- `await tools.bash({command, timeout_ms?, background?})` — `/bin/sh -c`; default timeout 300s (search commands 10s, download/install 30s); output over 12000 chars is truncated on line boundaries (head 1/3 + tail 2/3) and saved to `full_output_path`; `background: true` returns `pid`, `log_path`, `status_path`; `wait_pid` (with optional `timeout_ms`) blocks once until that background job exits and returns its log output and exit code.
- `await tools.read({path, offset?, limit?})` — text lines (0-based offset, default limit 2000); image files (png/jpg/gif/webp/bmp) are read into text by the vision model (see `KIWI_IMAGE_DESCRIBE`) and returned with their path.
- `await tools.write({path, content})` — creates parent dirs if needed.
- `await tools.edit({path, old, new})` or `{path, edits: [{old, new}, ...]}` — exact replacement, each `old` must match exactly once; failures include a similarity-based hint with candidate lines.
- `await tools.search({pattern, path?, max_hits?, ignore_case?, glob?, files_only?})` — substring search across files (skips `.git`, `node_modules`, `target`, `build`, hidden files).
- `await tools.checklist({todos: [{text, status}]})` — renders the task checklist; every item needs a non-empty `text` and a `status` of `pending`/`in_progress`/`completed` (any invalid item rejects the whole call), and `todos: []` clears the list.
- `await tools.web_fetch({url, max_chars?, find?})` — fetch one `http(s)` URL as clean Markdown via [blood-search](https://github.com/lkukec22/blood-search) (`blood-search fetch <url> --max-chars=N [--find=TERM]`, 45s timeout, default max 12000 chars). Install: download the release binary to `~/.local/bin/blood-search` and `chmod +x` (or point `KIWI_BLOOD_SEARCH` at it). Returns `{output, chars, url}`.
- `await tools.ego_browser({script})` — run one [ego-browser](https://github.com/justdoswift/ego-browser) (ego lite) JavaScript round via `ego-browser nodejs -e <script>` (180s timeout); TaskSpace/Page API, not Playwright. Returns `{output, exit_code}`; the system prompt carries the API card. Requires `ego-browser` on PATH.
- `await tools.mcp__cua_driver__<tool>({...})` — call one CUA Driver MCP tool through `cua-driver call <tool> <json>` (120s timeout) for macOS desktop computer use: `list_windows`, `get_window_state`, `click`, `type_text`, `press_key`, `hotkey`, `set_value`, `scroll`, `drag`, `run_steps`, plus any other tool from `cua-driver list-tools`. `get_window_state`/`get_desktop_state` write a screenshot to a deterministic path and the agent loop attaches it to the tool result as an `image_url` block (the result also carries `screenshot_path`). Requires `cua-driver` on PATH.
- `store(key, value)` / `load(key)` — small JSON values that survive across `codemode` calls (committed only when the script succeeds; 256 KB per value, 1 MB total).

### subagent (top-level tool, alongside codemode)

`subagent({prompt, agent?, max_turns?, model?})` runs a child agent synchronously in-process: fresh context, its own QuickJS runtime, the same codemode tool (children do not get `subagent`), its own trace file, and returns the child's final report as the tool result. `agent` picks a role:
- `quick` (thinking off, read-only): fast recon, file/symbol lookup, simple checks. `tools.write`/`tools.edit` are disabled in its sandbox.
- `worker` (thinking high): scoped implementation and edits, with validation.
- `reviewer` (thinking high, read-only): review of code changes or plans.
- `oracle` (thinking max, read-only): hard bugs, architecture, tradeoffs, important decisions.

Parallel fan-out: `subagent({ tasks: [{ agent: "quick", prompt: "..." }, ...] })` (up to 3 tasks; `workflow: "parallel", args: { tasks: [...] }` also accepted) runs the tasks concurrently as child kiwi processes (each with its own role prompt, thinking tier, read-only enforcement and session-less run) and returns `{ parallel: true, results: [{ agent, ok, exit_code, output }], subagent_ms }`.
- `text(...)` — print output back to the model.

### Codemode syntax errors

A script that fails to parse never runs any tool. The error JSON carries the original line, column and source line (`"line"`, `"column"`, `"source"`, plus a readable `error` message). When the parse error looks like an unescaped backtick or `${...}` inside a JS template literal, the host retries once with inner backticks (and then interpolation markers) escaped; the repaired script is used only if the whole script parses (`"repaired": true`), otherwise the original error is returned.

## Trace

Each run writes `kiwi-<wall_ns>-<pid>-agent.jsonl` plus a one-line `summary.jsonl`:

`trace_start` → `user_prompt` → per turn: `turn_start`, `request` (duration_ms, ttft_ms, status, finish_reason, prompt_tokens, completion_tokens, content_chars, reasoning_chars, tool_calls), `assistant_content`, `assistant_reasoning`, `tool_call_start`, `tool_call_end` (duration_ms, ok, nested calls with per-tool ms/args/out_len), `turn_end` → optional `progress_reminder`, `time_reminder`, `stream_retry`, `compact`, `error` → `trace_end` (totals).

## FHT

```bash
PYTHONPATH=$PWD/eval/harbor harbor run \
  -d frontier-harness-eval/frontier-harness-eval@v1.1.0 \
  -a kiwi_agent:KiwiAgent -e docker --override-storage-mb 32768 \
  -i terminal-bench/bun-sourcemap-leak \
  --ak model=magpie/openkodo/deepseek-v4.1-flash-1214 --ak timeout_sec=1200 \
  -k 5 -n 5 --job-name kiwi-bun -o jobs-kiwi
```

Results so far: see `eval/FHT_RESULTS.md` (n=5: bun 0/5, failed mean 3.8; cargo 0/5, failed mean 10.0;
Sweet 0.0.94 baseline 0/5 with 2.4 / 7.4).

## serve --stdio (Candy client protocol)

`kiwi serve` speaks JSONL over stdio: stdin takes one request object per line, stdout emits
events and responses (nothing else is written to stdout; traces still go to `KIWI_LOG_DIR`).

Requests: `{"id":1,"method":"ping"}`, `session.list`, `session.new`, `session.load` (`session`),
`session.send` (`session`, `prompt`, optional `max_turns`).

Responses: `{"type":"response","id":1,"ok":true,"result":...}`.

Events during `session.send`: `turn.start`, `text.delta` (`text`), `content.end`, `tool.start`
(`id`, `name`, `args`), `tool.end` (`ok`, `duration_ms`, `output`, `error`, `nested`), `turn.end`
(`prompt_tokens`, `completion_tokens`), `error`, `run.end` (`depth`, `turns`, `elapsed_ms`, token totals, `finished` — true when the model gave a final answer with no tool call and `finish_reason` is `stop`; false on errors, aborts, max-turns exits and truncated answers. Subagent runs (`depth` > 0) report their own `finished`, so clients should require `depth` == 0, e.g. to close out the task checklist).
The process announces itself with `{"type":"ready"}`. Requests are handled one at a time.

