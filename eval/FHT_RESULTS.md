# Sweetest FHT measurements

All runs: `frontier-harness-eval/frontier-harness-eval@v1.1.0`, agent `sweetest_agent:SweetestAgent`,
model `magpie/openkodo/deepseek-v4.1-flash-1214` (gateway `openkodo/deepseek-v4.1-flash-1214`),
`--ak timeout_sec=1200`, `-k 5 -n 5`, Linux amd64 binary built on Debian 12 (bookworm, clang-16).

## n=5 (sweetest)

### bun-sourcemap-leak — job `jobs-sweetest/sweetest-bun-n5b` (after tool_calls comma fix)

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| 7hk777q | 0 | 9 | 12 | 234223 | 260502 | 20539 |
| Jif6s6f | 0 | 2 | 32 | 571874 | 1521614 | 43104 |
| LFF3Ep5 | 0 | 2 | 15 | 281675 | 324172 | 25061 |
| NSDoUKT | 0 | 4 | 19 | 388194 | 510436 | 23689 |
| rcyUexT | 0 | 2 | 9 | 184133 | 132040 | 24181 |

- pass 0/5; failed mean **3.8** ([9,2,2,4,2]); turns mean 17.4; elapsed mean 332s; prompt mean 549,753; completion mean 27,315.

### cargo-flight-dispatch — job `jobs-sweetest/sweetest-cargo-n5b` (after stream-retry fix)

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| KbaQ3YB | 0 | 8 | 17 | 268828 | 529691 | 22194 |
| LVq44Cy | 0 | 18 | 7 | 237000 | 102465 | 23113 |
| RhebhVt | 0 | 8 | 20 | 340073 | 626934 | 32425 |
| WebqmHn | 0 | 8 | 10 | 162725 | 220023 | 22643 |
| mbWR5zC | 0 | 8 | 14 | 212601 | 308430 | 29207 |

- pass 0/5; failed mean **10.0** ([8,18,8,8,8]); turns mean 13.6; elapsed mean 244s; prompt mean 357,509; completion mean 25,916.
- LVq44Cy hit `stream interrupted (no finish_reason)` three times in a row and stopped early (7 turns, 18 failed).
- stream_retry fired in 3 of 5 cargo trials (1, 3, 1 retries).

## Sweet 0.0.94 baseline (fht-variance-A, SWEET_TOOLMODE=0 SWEET_CONTRACT=0, n=5)

| task | pass | failed mean (list) | elapsed mean |
|---|---|---|---|
| bun-sourcemap-leak | 0/5 | 2.4 ([2,2,2,2,4]) | 259s (sd 35.6) |
| cargo-flight-dispatch | 0/5 | 7.4 ([6,7,8,8,8]) | 280s (sd 65.4) |

## Comparison

- bun: sweetest 0/5, failed mean 3.8 vs Sweet baseline 0/5, failed mean 2.4 (within/above baseline noise).
- cargo: sweetest 0/5, failed mean 10.0 vs Sweet baseline 0/5, failed mean 7.4.
- Sweet + task-specific toolmode guidance (overfit to these two tasks): bun 3/5, cargo 5/5 (fht-variance-B).
- Conclusion: sweetest (minimal agent, embedded QuickJS codemode, 0.0.94 harness prompts) does not beat the
  Sweet baseline on these two tasks; it matches on bun and is slightly worse on cargo. Both 0/5.

## Bugs found during measurement (fixed)

1. Multiple tool_calls in one turn were joined without commas -> HTTP 400 `invalid character '{' after array element`. Fixed in agent.blood; first bun n=5 run (`sweetest-bun-n5`) was invalidated.
2. Stream ending without finish_reason was treated as a final (empty) answer -> agent stopped with no output. Fixed: retry up to 3 times, then error. cargo run `sweetest-cargo-n5` (before fix) had 2 such early stops; rerun as `sweetest-cargo-n5b`.

## Build notes

- Linux binary: `build/sweetest-linux-amd64` (3.45MB), built in Debian 12 bookworm container with clang-16 and Blood 0.0.26 (glibc 2.36 matches the task images). A persistent builder container `sweetest-builder` holds clang-16 + `/opt/blood`.
- Harbor adapter: `eval/harbor/sweetest_agent.py`.

## n=5 (sweetest v2, after web_fetch / streaming / sessions / CLI / syntax-repair / tool fixes)

Jobs: `jobs-sweetest/sweetest-bun-v2`, `jobs-sweetest/sweetest-cargo-v2`. Same task, model, timeout (1200s), -k 5 -n 5, Linux binary rebuilt 2026-12-30 (3.55MB).

### bun-sourcemap-leak — job `jobs-sweetest/sweetest-bun-v2`

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| LqHMtNg | 0 | 9 | 12 | 393964 | 189061 | 24604 |
| SLSxQfR | 0 | 2 | 14 | 427189 | 262037 | 24470 |
| endcS9Z | 0 | 2 | 10 | 347607 | 134477 | 18143 |
| ph2Yvn9 | 0 | 2 | 11 | 245305 | 170417 | 15911 |
| tFn6Mbe | 0 | 2 | 18 | 417736 | 432804 | 25476 |

- pass 0/5; failed mean **3.4** ([9,2,2,2,2]); turns mean 13.0; elapsed mean 366s; prompt mean 237,759; completion mean 21,721.

### cargo-flight-dispatch — job `jobs-sweetest/sweetest-cargo-v2`

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| 8VAPL7h | 0 | 7 | 17 | 498906 | 515633 | 46228 |
| 8xXprsC | 0 | 8 | 13 | 429336 | 427749 | 42595 |
| Jy82Rxc | 0 | 8 | 19 | 495743 | 530212 | 38611 |
| SqUZovy | 0 | 8 | 25 | 706716 | 1067838 | 69364 |
| jgfyVAn | 0 | 8 | 13 | 418909 | 320923 | 30609 |

- pass 0/5; failed mean **7.8** ([7,8,8,8,8]); turns mean 17.4; elapsed mean 510s; prompt mean 572,471; completion mean 45,481.
- 0 stream_retry; 7 compact events (SqUZovy, turns 20-25); no subagent calls.

### v1 (previous sweetest) vs v2

| task | v1 pass / failed mean | v2 pass / failed mean |
|---|---|---|
| bun-sourcemap-leak | 0/5, 3.8 | 0/5, 3.4 |
| cargo-flight-dispatch | 0/5, 10.0 | 0/5, 7.8 |

Both still pass 0/5 on these two tasks; failed counts fell slightly (bun 3.8->3.4, cargo 10.0->7.8).
Sweet 0.0.94 baseline for reference: bun 2.4, cargo 7.4.

## n=5 (sweetest v3: added Sweet 0.0.94 codemode tool docs to the system prompt; read 1-based; bash timeout seconds)

Job: `jobs-sweetest/sweetest-cargo-v3`, task `terminal-bench/cargo-flight-dispatch`, same model / timeout / -k 5 -n 5. Linux binary rebuilt 2026-12-30 15:00 (3.55MB).

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| 72ULJeq | 0 | 8 | 23 | 444361 | 858097 | 46933 |
| HEg3ekz | 0 | 8 | 12 | 371161 | 360230 | 41291 |
| K3ZxTrY | 0 | 8 | 13 | 349284 | 396849 | 43573 |
| ftCV2UD | 0 | 8 | 9 | 287214 | 219104 | 36748 |
| hwHrQNN | 0 | 8 | 11 | 253342 | 274174 | 31932 |

- pass 0/5; failed mean **8.0** ([8,8,8,8,8]); turns mean **13.6**; elapsed mean **341s**; prompt mean 421,690; completion mean 40,095.
- Excluding the 23-turn outlier 72ULJeq: turns mean 11.25, elapsed mean 315s, prompt mean 312,589.
- 0 stream_retry, 0 subagent calls, 3 compact events.

### cargo comparison (baseline / v2 / v3)

| metric | Sweet 0.0.94 baseline | sweetest v2 | sweetest v3 |
|---|---|---|---|
| turns (requests) | 10.0 | 17.4 | **13.6** (11.25 without outlier) |
| prompt tokens/req | 31,788 | 32,900 | 31,006 |
| output tokens/req | 3,708 | 2,613 | 2,948 |
| elapsed/req | 27.6s | 29.3s | 25.1s |
| total elapsed | 276s | 510s | **341s** |
| total prompt tokens | 317,882 | 572,471 | **421,690** |

- Adding the codemode tool docs cut cargo turns from 17.4 to 13.6 and elapsed from 510s to 341s (single job run, 5 concurrent, so fairer than v2's 10-container run). Pass rate unchanged (0/5); failed count 8.0 vs baseline 7.4.

## n=5 (sweetest v4: transient reminders, rules batching hint, compaction skip already-clipped)

Job: `jobs-sweetest/sweetest-cargo-v4`, task `terminal-bench/cargo-flight-dispatch`, same model / timeout / -k 5 -n 5. Linux binary rebuilt 2026-12-30 15:27 (3.55MB).

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| XQGBjfS | 0 | 8 | 11 | 285078 | 270551 | 32167 |
| ebt3VzK | 0 | 8 | 12 | 348223 | 381160 | 30689 |
| kEHZuyz | 0 | 8 | 15 | 386484 | 461314 | 35102 |
| rVRRjX7 | 0 | 8 | 11 | 470763 | 321109 | 50390 |
| zu62YoG | 0 | 8 | 12 | 336307 | 340583 | 37338 |

- pass 0/5; failed mean **8.0** ([8,8,8,8,8]); turns mean **12.2** (sd 1.64); elapsed mean **365s**; prompt mean 354,943; completion mean 37,137.
- Elapsed/request mean: 365/12.2 = 29.9s (v3 25.1s, baseline 27.6s). rVRRjX7 alone took 471s for 11 turns: turn 8 had 28,600 completion tokens / 105,661 reasoning chars in one 183s request, turn 6 109s. Other 4 trials mean 339s / 12.5 turns = 27.1s per request ≈ baseline 27.6s.
- Prompt per request: 29,093 (baseline 31,788); output per request: 3,044 (baseline 3,708). Total prompt 354,943 vs baseline 317,882 (+12%) purely from 12.2 vs 10.0 turns.
- 0 compacts, 0 stream_retry; progress reminders now transient (not persisted in messages/session).

### cargo progression: baseline -> v2 -> v3 -> v4

| metric | Sweet 0.0.94 baseline | v2 | v3 | v4 |
|---|---|---|---|---|
| turns | 10.0 (sd 2.12) | 17.4 | 13.6 (sd 5.46) | **12.2** (sd 1.64) |
| total prompt tokens | 317,882 | 572,471 | 421,690 | 354,943 |
| total output tokens | 37,086 | 45,481 | 40,095 | 37,137 |
| total elapsed | 276s | 510s | 341s | 365s |
| pass | 0/5 | 0/5 | 0/5 | 0/5 |
| failed mean | 7.4 | 7.8 | 8.0 | 8.0 |

### Root causes of the gap (deep dive)

1. **Missing codemode tool docs in system prompt** (v2 -> v3): Sweet 0.0.94 ships a 13,305-char `<codemode>` section (per-tool descriptions + promptGuidelines + TS declarations + example result shapes); sweetest v2 only had a one-line summary. The model fell back to `cat/sed/python heredoc` exploration via bash. Adding an adapted 5,601-char tools section cut turns 17.4 -> 13.6 and elapsed 510 -> 341s.
2. **Reminders persisted into history** (v3 -> v4): sweetest pushed progress/time reminder system messages permanently into `msgs` (13 in the 23-turn outlier, 59 messages total); Sweet 0.0.94 injects them only into the current request payload (`before_provider_request`), never in the transcript. Fixed => transient, turns 13.6 -> 12.2 and no outlier (>15 turns) this run; turn sd 5.46 -> 1.64.
3. **Missing Sweet `rules` line**: "Use codemode to batch independent tool calls (Promise.allSettled), chain them, or filter large output, instead of many separate calls." Added to prompt in v4.
4. **Compaction bug** (v3): re-clipped already-clipped tool content every turn (`compacted:3` with `chars_before == chars_after`). Fixed to skip content containing "chars omitted" -> 0 compact events in v4.
5. **v3 23-turn outlier** was model behavior: turns 5-18 spent writing/debugging its own /tmp/analyze.py via bash python heredocs + sed (shadowed module names, mis-fixed reserve), and probed `/tmp/sweetest-instruction.txt` + `/opt/sweetest` for hidden tests; first edit at turn 19. Baseline Sweet trials also did python exploration (turns 4-7) before editing at turns 8-10, just fewer iterations.
6. **Remaining deltas**: sweetest prompt still lacks Sweet's `docs` (1,095 chars, Pi docs), `model` (129), `cwd` (17) and the full TS-declaration tool docs (5.6k vs 13.3k chars, mostly because Sweet lists ego_browser/workspace_snapshot tools we don't have); tool results return JSON objects with `output` field whereas Sweet's read/edit/write return plain strings. Pass rate 0/5 and failed mean 8.0 vs 7.4 unchanged across v2-v4.

## n=5 (sweetest v5: edit returns changed-lines diff, write returns lines/bytes)

Job: `jobs-sweetest/sweetest-cargo-v5`, task `terminal-bench/cargo-flight-dispatch`, same model / timeout / -k 5 -n 5. Linux binary 3.60MB (commit f6f12cd).

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| 2dmVwgz | 0 | 8 | 9 | 328219 | 220948 | 37215 |
| 6XXWjgP | 0 | 8 | 13 | 394932 | 382548 | 44469 |
| JTWxExp | 0 | 8 | 13 | 328182 | 327034 | 26953 |
| L6m9sMm | 0 | 8 | 13 | 324733 | 330074 | 27979 |
| TstW8iY | 0 | 8 | 22 | 499960 | 837683 | 50417 |

- pass 0/5; failed mean **8.0**; turns mean **14.0**; elapsed mean **375s**; prompt mean 419,657; completion mean 37,406.
- Phase breakdown (turns before first edit / edit block / turns after last edit):
  - v4: turns 12.2 = explore 6.4 + edit 2.8 + verify 3.0
  - v5: turns 14.0 = explore 10.4 + edit 1.8 + verify 1.8
- The edit-diff snippet did cut post-edit verification turns (3.0 -> 1.8), but exploration went up (6.4 -> 10.4) because TstW8iY spent 18 turns in bash re-deriving fuel/weight feasibility before its first edit (single outlier; the other four trials are 9/13/13/13 with explore 6-10). Excluding it: turns 12.0, verify 1.5.
- Same model behaviour as the v3 outlier: the model re-runs its own python analysis scripts questioning the reserve/empty-weight semantics rather than editing. Not a harness turn overhead.
- All five still fail the same 8 tests (reward 0).

## n=5 (sweetest v6: read returns plain text like Sweet 0.0.94)

Job: `jobs-sweetest/sweetest-cargo-v6`, task `terminal-bench/cargo-flight-dispatch`, same model / timeout / -k 5 -n 5. Linux binary 3.59MB (commit 502eb90).

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| 5SXPwQH | 0 | 8 | 13 | 395095 | 410783 | 48454 |
| BojUqtF | 0 | 8 | 12 | 362583 | 412357 | 43374 |
| GzETaET | 0 | 8 | 12 | 399030 | 371604 | 44452 |
| iVSFBNL | 0 | 8 | 14 | 368881 | 437991 | 37466 |
| vth3soo | 0 | 8 | 8 | 319182 | 185230 | 39524 |

- pass 0/5; failed mean 8.0; turns mean 11.8 (sd 2.28); elapsed mean 369s; prompt mean 363,593; completion mean 42,654.
- Phase breakdown: explore 6.6 + edit 2.8 + verify 2.4 (v4: 6.4/2.8/3.0; v5: 10.4/1.8/1.8; baseline: 6.2/2.4/1.4).
- read now returns the file text as a string (with `[N more lines in file. Use offset=X to continue.]` when truncated); 0 nested tool errors across all 5 trials, model adapted (`text(t)` / split on string).
- No turn reduction vs v4; remaining gap to baseline is ~1.8 turns, within noise at n=5 (Welch t=1.29).

## FHT top-10 (sweetest 0.0.1 baseline) — 2026-12-30

Job: `jobs-sweetest/sweetest-top10` (30 min total, 4 concurrent, -k 1). Binary: 0.0.1 (build/sweetest-linux-amd64, 2026-12-30 16:36). Model `magpie/openkodo/deepseek-v4.1-flash-1214`, `timeout_sec=1200`, `-e docker --override-storage-mb 32768`. Tasks = the fixed FHT-10 set used in Sweet's `fht-*-top10` jobs.

| task | reward | passed | failed | turns | sec |
|---|---|---|---|---|---|
| adaptive-rejection-sampler | 1.0 | 9 | 0 | 8 | 574 |
| batched-eval-parity | 1.0 | 5 | 0 | 40 | 784 |
| bun-sourcemap-leak | 0.0 | 34 | 2 | 17 | 304 |
| caffe-cifar-10 | 1.0 | 6 | 0 | 38 | 764 |
| cancel-async-tasks | 1.0 | 6 | 0 | 6 | 190 |
| cargo-flight-dispatch | 0.0 | 20 | 7 | 19 | 608 |
| chess-best-move | 0.0 | 0 | 1 | 26 | 589 |
| circuit-fibsqrt | 1.0 | 3 | 0 | 5 | 325 |
| code-from-image | 1.0 | 2 | 0 | 40 | 777 |
| constraints-scheduling | 1.0 | 3 | 0 | 3 | 153 |

- **passed 7/10**; passed tasks mean turns 20.0 / 510s; all tasks mean turns 20.2 / 507s.
- Two tasks hit the 40-turn cap and still passed (batched-eval-parity, code-from-image).
- Failed: bun-sourcemap-leak (2 tests failed), cargo-flight-dispatch (7 failed), chess-best-move (1 failed).

## Speed normalization (model-independent)

Raw wall-clock is dominated by model/gateway speed, which is unstable between runs
(ttft spikes 35-129s, throughput varies).  To compare harness speed fairly we
normalize every trial to a reference model speed:

    norm_s = turns * TTFT_REF + completion_tokens / TPS_REF + tool_s

- TTFT_REF = 6.4s per request (median ttft of sweetest-top10, 202 requests)
- TPS_REF  = 177.5 tok/s (total completion tokens / total generation seconds of that run)
- tool_s   = measured tool execution time (model-independent)

Script: `eval/normalize_speed.py <job-dir>`.

### sweetest-top10 (0.0.1 baseline)

| task | turns | raw_s | ttft_s | gen_s | tool_s | ct | norm_s |
|---|---|---|---|---|---|---|---|
| adaptive-rejection-sampler | 8 | 574 | 84 | 479 | 11 | 79030 | 508 |
| batched-eval-parity | 40 | 783 | 438 | 328 | 18 | 64857 | 640 |
| bun-sourcemap-leak | 17 | 304 | 169 | 114 | 20 | 21488 | 250 |
| caffe-cifar-10 | 38 | 763 | 325 | 85 | 353 | 14932 | 680 |
| cancel-async-tasks | 6 | 190 | 96 | 92 | 3 | 19292 | 150 |
| cargo-flight-dispatch | 19 | 608 | 262 | 342 | 4 | 64516 | 489 |
| chess-best-move | 26 | 589 | 320 | 104 | 165 | 21214 | 451 |
| circuit-fibsqrt | 5 | 324 | 58 | 250 | 17 | 29719 | 217 |
| code-from-image | 40 | 777 | 387 | 277 | 112 | 51928 | 660 |
| constraints-scheduling | 3 | 153 | 142 | 11 | 0 | 2598 | 34 |

- raw total 5065s (mean 507s) -> **normalized total 4078s (mean 408s)**, about 20% of raw time was model-speed noise.
- model speed coefficient for that run: ttft x1.07 (median 6.8s vs 6.4s), gen x1.00 (177.5 tok/s).
- Request time split: ttft 2279s (52%), generation 2082s (48%); tools 703s (14% of total).
- 12 requests with >5000 completion tokens = 54% of all generated tokens (largest: adaptive-rejection-sampler T2, 75,597 tokens in 469s).
- 24 requests with ttft >= 25s = 1085s (gateway queueing/cold start, not harness).

### Sweet baseline (reference, summary logs have no ttft split so gen is derived)

| job | passed | turns | raw_s | tool_s | ct | norm_s (mean) |
|---|---|---|---|---|---|---|
| fht-sweet-blood-top10-20261228 | 8/10 | 134 | 2918 | 507 | 297297 | 3040 (304s) |
| fht-justgo-top10 | 4/8 | 135 | 5450 | 1364 | 461385 | 4827 (603s) |
| fht-pi-top10 | 4/7 | 143 | 4360 | 945 | 267549 | 3367 (481s) |

## 0.0.3 top-10 rerun (2026-12-30) — speed changes

Job \`jobs-sweetest/sweetest-top10-v003\`; same 10 tasks, same model/gateway (\`magpie/openkodo/deepseek-v4.1-flash-1214\`), \`timeout_sec=1200\`, \`-k 1 -n 4\`.
0.0.3 changes: compact threshold 60k->200k tokens, compact keep_last 8->16, compact tool chars 4k->8k; single blocking wait guidance instead of sleep-20 polls; progress reminder only after 2 silent turns and >=60s (switch \`SWEETEST_PROGRESS_REMINDER=0\`); adapter default max_turns 40->60.

| task | 0.0.1 reward | 0.0.3 reward | 0.0.1 turns | 0.0.3 turns | 0.0.1 norm | 0.0.3 norm | 0.0.1 compacts | 0.0.3 compacts |
|---|---|---|---|---|---|---|---|---|
| adaptive-rejection-sampler | 1.0 | 1.0 | 8 | 12 | 508 | 413 | 0 | 0 |
| batched-eval-parity | 1.0 | 0.0 | 40 | 15 | 640 | 698 | 8 | 0 |
| bun-sourcemap-leak | 0.0 | 0.0 | 17 | 19 | 250 | 265 | 0 | 0 |
| caffe-cifar-10 | 1.0 | 1.0 | 38 | 33 | 680 | 855 | 0 | 0 |
| cancel-async-tasks | 1.0 | 1.0 | 6 | 10 | 150 | 161 | 0 | 0 |
| cargo-flight-dispatch | 0.0 | 0.0 | 19 | 15 | 489 | 316 | 2 | 0 |
| chess-best-move | 0.0 | 1.0 | 26 | 32 | 451 | 566 | 0 | 0 |
| circuit-fibsqrt | 1.0 | 1.0 | 5 | 8 | 217 | 306 | 0 | 0 |
| code-from-image | 1.0 | 1.0 | 40 | 36 | 660 | 611 | 3 | 0 |
| constraints-scheduling | 1.0 | 1.0 | 3 | 3 | 34 | 32 | 0 | 0 |

Totals: 0.0.1 passed 7/10, turns 202, raw 5065s, ct 369574, tool 703s, norm 4078s (mean 408s), compacts 13, reminders 76.
Totals: 0.0.3 passed 7/10, turns 183, raw 4462s, ct 366466, tool 988s, norm 4223s (mean 422s), compacts 0, reminders 20.
Model speed: 0.0.1 ttft median 6.8s / gen 177.5 tok/s; 0.0.3 ttft median 8.7s / gen 185.9 tok/s (ttft x1.36 slower run).
Harness-only normalized (turns*6.4 + ct/177.5, excluding tool): 0.0.1 3375s vs 0.0.3 3236s (-4.1%). Total norm is slightly higher (+3.6%) because tool time rose 703s->988s (longer caffe build/training and model-chosen commands this run).
Quality: pass count unchanged 7/10; pass set swapped batched-eval-parity 1->0 (model stopped after 15 turns and failed 2 tests; 0.0.1 took 40 turns) and chess-best-move 0->1. Single run, so this is noise-level.

## 0.0.3 n=3 recheck on the two flipped tasks (2026-12-30)

Job \`jobs-sweetest/sweetest-flips-v003-n3\`; \`-k 3 -n 3\`, same model/gateway, \`timeout_sec=1200\`, binary 0.0.3.

| task | trial | reward | failed | turns | raw_s | norm_s |
|---|---|---|---|---|---|---|
| batched-eval-parity | X3XvqLR | 1.0 | 0 | 28 | 864 | 809 |
| batched-eval-parity | hnsKDvu | 1.0 | 0 | 24 | 699 | 652 |
| batched-eval-parity | q6qVgCG | 0.0 | 2 | 33 | 861 | 827 |
| chess-best-move | D7hzkJw | 1.0 | 0 | 20 | 304 | 310 |
| chess-best-move | XcYKrMr | 1.0 | 0 | 30 | 379 | 407 |
| chess-best-move | grr2enT | 1.0 | 0 | 16 | 204 | 204 |

- batched-eval-parity: **2/3 pass** (the single top-10 failure was noise; 0.0.1 had 1/1 pass, 0.0.3 top-10 0/1).
- chess-best-move: **3/3 pass** (0.0.1 top-10 0/1, 0.0.3 top-10 1/1 -> pass looks repeatable with 0.0.3).
- Model speed this job: ttft median 8.3s (x1.30 vs 6.4s ref), gen 202.3 tok/s (x0.88 faster than 177.5 ref).
- Raw total 3310s (mean 552s); normalized 3210s (mean 535s) = turns*6.4 + ct/177.5 + tool.

## 0.0.4 top-10 rerun (2026-12-30) — image input + max_tokens 32768

Job `jobs-sweetest/sweetest-top10-v004`; same 10 tasks, model/gateway (`magpie/openkodo/deepseek-v4.1-flash-1214`), `timeout_sec=1200`, `-k 1 -n 4`.
0.0.4 changes: `tools.read` on image files now attaches an `image_url` content block to the tool result (base64 data URL) so the model sees the image directly; default `max_tokens` 8192 -> 32768; `SWEETEST_REASONING_EFFORT` env knob added (unset by default).

| task | 0.0.3 reward | 0.0.4 reward | 0.0.3 turns | 0.0.4 turns | 0.0.3 norm | 0.0.4 norm | 0.0.3 tool | 0.0.4 tool |
|---|---|---|---|---|---|---|---|---|
| adaptive-rejection-sampler | 1.0 | 1.0 | 12 | 8 | 413 | 439 | 32 | 6 |
| batched-eval-parity | 0.0 | 0.0 | 15 | 26 | 698 | 639 | 20 | 18 |
| bun-sourcemap-leak | 0.0 | 0.0 | 19 | 15 | 265 | 302 | 20 | 16 |
| caffe-cifar-10 | 1.0 | 1.0 | 33 | 26 | 855 | 640 | 489 | 389 |
| cancel-async-tasks | 1.0 | 1.0 | 10 | 8 | 161 | 146 | 4 | 32 |
| cargo-flight-dispatch | 0.0 | 0.0 | 15 | 13 | 316 | 342 | 3 | 2 |
| chess-best-move | 1.0 | 1.0 | 32 | 10 | 566 | 121 | 176 | 1 |
| circuit-fibsqrt | 1.0 | 1.0 | 8 | 14 | 306 | 396 | 47 | 38 |
| code-from-image | 1.0 | 1.0 | 36 | 8 | 611 | 67 | 195 | 1 |
| constraints-scheduling | 1.0 | 1.0 | 3 | 3 | 32 | 33 | 0 | 0 |

Totals: 0.0.3 passed 7/10, turns 183, ct 366466, tool 988s, norm 4223s.
Totals: 0.0.4 passed 7/10, turns 131, ct 316565, tool 504s, norm 3126s (-26%).
Raw 0.0.4 = 4120s (mean 412s) vs 0.0.3 4462s; this run's model was slower (ttft median 9.4s x1.47, gen 134.5 tok/s x1.32), so raw understates the gain.
Image tasks: code-from-image 36 turns/597s -> 8 turns/81s; chess-best-move 32 turns/582s -> 10 turns/145s (no OCR/stockfish detour).
Gateway log for the run: 131 requests, 1 failed try `502 room` (32768 cap still hit by one 51k-reasoning request; adaptive, 261s wasted before the gateway retry) — raising max_tokens to 65536 would cover that case.
Quality unchanged 7/10; batched-eval-parity still 0/1 (n=3 recheck was 2/3), bun/cargo still 0/1 with the same failing tests.

## 0.0.4 P2 A/B: SWEETEST_REASONING_EFFORT=none (2026-12-30/31)

Job `jobs-sweetest/sweetest-top10-v004-effnone`; same 10 tasks, model/gateway, `timeout_sec=1200`, `-k 1 -n 4`, `--ak reasoning_effort=none` (gateway routing log confirms effort=none and reasoning tokens = 0 for all 341 requests).

| task | reward | failed | turns | norm_s |
|---|---|---|---|---|
| adaptive-rejection-sampler | 0.0 | 1 | 60 | 696 |
| batched-eval-parity | 0.0 | 4 | 60 | 780 |
| bun-sourcemap-leak | 0.0 | 5 | 56 | 507 |
| caffe-cifar-10 | 1.0 | 0 | 25 | 644 |
| cancel-async-tasks | 0.0 | 5 | 7 | 70 |
| cargo-flight-dispatch | 0.0 | 8 | 19 | 194 |
| chess-best-move | 0.0 | 1 | 35 | 319 |
| circuit-fibsqrt | 0.0 | 1 | 60 | 610 |
| code-from-image | 1.0 | 0 | 6 | 45 |
| constraints-scheduling | 1.0 | 0 | 12 | 112 |

Totals: passed **3/10** (default 7/10); turns 340 (default 131); ct 166775 (default 316565); tool 864s; norm 3979s (default 3126s); raw 4026s.
Model speed this run: ttft median 6.7s (x1.05), gen 220.3 tok/s (x0.81 faster).
Conclusion: reasoning is load-bearing. Turning it off cuts generation time 3x but the model flails (turns 131->340, 4 tasks hit the 60-turn cap), loses 4 passing tasks, and normalized time gets worse. Keep effort unset (default) for sweetest.

## 0.0.4 P2 A/B: SWEETEST_REASONING_EFFORT=low (2026-12-31)

Job `jobs-sweetest/sweetest-top10-v004-efflow`; same 10 tasks, model/gateway, `timeout_sec=1200`, `-k 1 -n 4`, `--ak reasoning_effort=low` (gateway routing log confirms effort=low for all 111 requests; reasoning share 0.70 vs 0.79 default).

| task | reward | failed | turns | norm_s |
|---|---|---|---|---|
| adaptive-rejection-sampler | 1.0 | 0 | 10 | 257 |
| batched-eval-parity | 1.0 | 0 | 29 | 722 |
| bun-sourcemap-leak | 0.0 | 9 | 10 | 161 |
| caffe-cifar-10 | 1.0 | 0 | 16 | 581 |
| cancel-async-tasks | 0.0 | 1 | 5 | 84 |
| cargo-flight-dispatch | 0.0 | 8 | 12 | 256 |
| chess-best-move | 1.0 | 0 | 10 | 161 |
| circuit-fibsqrt | 1.0 | 0 | 10 | 219 |
| code-from-image | 1.0 | 0 | 6 | 48 |
| constraints-scheduling | 1.0 | 0 | 3 | 31 |

Totals: passed **7/10** (same as default); turns 111 (default 131); ct 228500 (default 316565); tool 522s; norm **2520s** (default 3126s, -19%); raw 3016s.
Model speed this run: ttft median 8.2s (x1.29), gen 182.1 tok/s (x0.97).

Three-arm summary (same 10 tasks, single run each, 0.0.4 binary with image input):

| arm | pass | turns | ct | tool_s | norm_s | raw_s |
|---|---|---|---|---|---|---|
| default (unset) | 7/10 | 131 | 316565 | 504 | 3126 | 4120 |
| low | 7/10 | 111 | 228500 | 522 | 2520 | 3016 |
| none | 3/10 | 340 | 166775 | 864 | 3979 | 4026 |

Pass-set differences vs default: low swaps cancel-async-tasks (0.0, 1 failed) for batched-eval-parity (1.0); default swaps batched (0.0) for cancel (1.0). Both are single-run, and batched was 2/3 in an earlier n=3 recheck, so the swap is within noise.
Conclusion: none is clearly harmful (3/10, turns explode). low keeps 7/10 while cutting norm 19% and completion tokens 28% — promising, but single run; keep default unset until a larger sample confirms low.

## 0.0.4 单改动独立 FHT（2026-12-31，default high 基线 ff35a8b）

Each arm = base `ff35a8b` (reasoning_effort default high) + exactly one change; 10 tasks, same model/gateway, `timeout_sec=1200`, `-k 1 -n 4`, binary built per branch. Jobs: `sweetest-top10-v004-{base,maxtok,batch,sleep,finish}`.

| arm | change | pass | turns | ct | tool_s | norm_s | raw_s |
|---|---|---|---|---|---|---|---|
| base | — | 8/10 | 145 | 331510 | 422 | 3218 | 2955 |
| maxtok | max_tokens 65536 | 6/10* | 124 | 222686 | 563 | 2611 | 4384 |
| batch | batching guidance | 7/10 | 158 | 324197 | 720 | 3558 | 3501 |
| sleep | sleep-poll tip | 8/10 | 137 | 303926 | 661 | 3250 | 3322 |
| finish | finish-check guidance | 7/10 | 140 | 260012 | 499 | 2860 | 2969 |

* maxtok: adaptive-rejection-sampler hit harbor's 900s AgentTimeoutError because a single gateway request stalled 1008s (status 499, canceled); batched-eval-parity failed 2/5 (known flaky). Model speed in this window was gen 80.8 tok/s (x2.20 slower), so raw 4384s is inflated; norm already adjusts.

Per-task reward (turns):
| task | base | maxtok | batch | sleep | finish |
|---|---|---|---|---|---|
| adaptive-rejection-sampler | 1.0/14 | 0.0/timeout | 1.0/15 | 1.0/8 | 1.0/22 |
| batched-eval-parity | 1.0/33 | 0.0/22 | 1.0/36 | 1.0/35 | 1.0/24 |
| bun-sourcemap-leak | 0.0/15 | 0.0/19 | 0.0/14 | 0.0/13 | 0.0/12 |
| caffe-cifar-10 | 1.0/27 | 1.0/33 | 1.0/29 | 1.0/23 | 1.0/27 |
| cancel-async-tasks | 1.0/20 | 1.0/11 | 1.0/15 | 1.0/13 | 1.0/13 |
| cargo-flight-dispatch | 0.0/12 | 0.0/9 | 0.0/13 | 0.0/13 | 0.0/15 |
| chess-best-move | 1.0/7 | 1.0/8 | 0.0/14 | 1.0/14 | 0.0/7 |
| circuit-fibsqrt | 1.0/10 | 1.0/6 | 1.0/8 | 1.0/8 | 1.0/8 |
| code-from-image | 1.0/4 | 1.0/12 | 1.0/11 | 1.0/6 | 1.0/9 |
| constraints-scheduling | 1.0/3 | 1.0/3 | 1.0/3 | 1.0/4 | 1.0/3 |

Stable-8 subset (excluding flaky batched + chess): base 6/8, turns 105, norm 2398; maxtok 5/8 (adaptive timeout), 94, 1949; batch 6/8, 108, 2511; sleep 6/8, 88, 2279; finish 6/8, 109, 2171.

Findings:
- max_tokens 65536: base had one request truncated at exactly 32768 with finish_reason=length (adaptive turn 3, 105s spent); with 65536 the maxtok window hit max out 24555 and no truncation. Kept as a guard; no quality downside observed.
- batching guidance: turns 145 -> 158, norm 3218 -> 3558 (worse). Reverted.
- sleep-poll tip: 8/10 same, turns 137 vs 145 but tool 422 -> 661s, norm flat. No gain. Reverted.
- finish-check guidance: target failures unchanged (bun 2/36 failed, cargo 8/27 failed in every arm); chess flip is a vision-reading flake (model wrote only e2e4 instead of e2e4+g2g4). norm -11% on one run is within noise. Reverted.

Decision: keep only `max_tokens 65536` on top of `reasoning_effort=high` default; revert batch/sleep/finish prompt changes.

## 0.0.5 Noodle-style review stage A/B (2026-12-31)

Same 10 tasks, model `magpie/openkodo/deepseek-v4.1-flash-1214`, `timeout_sec=1200`, `-k 1 -n 4`, binary `8dc3b3a` + review feature `3ed7648`; jobs `sweetest-top10-v005-{base,review}` (review arm: `--ak review=true` -> `SWEETEST_REVIEW=1`). Base confirmed no `review_start` in traces; review arm confirmed reviewer subagent traces.

| arm | pass | turns | ct | tool_s | norm_s | raw_s |
|---|---|---|---|---|---|---|
| base (review off) | 6/10 | 213 | 374060 | 646 | 4116 | 4260 |
| review (SWEETEST_REVIEW=1) | 6/10 | 174 | 510508 | 1057 | 5047 | 6365 |

Per-task reward/turns:
| task | base | review |
|---|---|---|
| adaptive-rejection-sampler | 0.0/56 | 1.0/13 (AgentTimeoutError at 900s during review) |
| batched-eval-parity | 0.0/31 (1200s timeout) | 0.0/19 (1200s timeout) |
| bun-sourcemap-leak | 0.0/20 | 0.0/27 (review FAIL x2) |
| caffe-cifar-10 | 1.0/33 | 0.0/36 (1200s timeout) |
| cancel-async-tasks | 1.0/8 | 1.0/13 (review PASS) |
| cargo-flight-dispatch | 0.0/27 | 0.0/16 (review PASS, answer still wrong) |
| chess-best-move | 1.0/18 | 1.0/11 (review PASS) |
| circuit-fibsqrt | 1.0/8 | 1.0/31 (review FAIL, then fixed, RuntimeError 1200s timeout) |
| code-from-image | 1.0/9 | 1.0/5 (review PASS) |
| constraints-scheduling | 1.0/3 | 1.0/3 (review PASS) |

Reviewer cost is NOT in norm_s (normalize_speed reads only the main `*-agent.jsonl` trace): review arm additionally spent 98 subagent requests / 1334s request time across 8 trials that reached review; `review_end` durations sum 1477s. Review verdicts: PASS 5 (cancel, cargo, chess, code-from-image, constraints; cargo PASS was wrong), FAIL 3 (bun x2, circuit; bun never fixed).

Findings:
- No quality gain: both arms 6/10 (swap adaptive <-> caffe; caffe loss is a 1200s timeout in a slower gateway window). The review PASS on cargo (wrong deliverable) and two FAILs on bun (not fixed) show the fresh-context reviewer at 16 max turns is not a reliable correctness gate.
- Speed clearly worse: norm 4116 -> 5047 (+23%) even excluding reviewer, plus ~1334s reviewer request time; adaptive hit its 900s task timeout during review and circuit/caffe hit 1200s command timeouts.
- Model speed in the review window was also slower (ttft median 11.7s x1.83 vs 8.5s x1.32), so the wall-clock gap is partly gateway variance, but the normalized metric already adjusts for that.

Decision: revert the review stage (keep `SWEETEST_REVIEW` code out); 0.0.5 remains `reasoning_effort` pass-through + `max_tokens` 65536.
