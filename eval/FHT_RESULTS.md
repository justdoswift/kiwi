# Sweetest FHT measurements

All runs: \`frontier-harness-eval/frontier-harness-eval@v1.1.0\`, agent \`sweetest_agent:SweetestAgent\`,
model \`magpie/openkodo/deepseek-v4.1-flash-1214\` (gateway \`openkodo/deepseek-v4.1-flash-1214\`),
\`--ak timeout_sec=1200\`, \`-k 5 -n 5\`, Linux amd64 binary built on Debian 12 (bookworm, clang-16).

## n=5 (sweetest)

### bun-sourcemap-leak — job \`jobs-sweetest/sweetest-bun-n5b\` (after tool_calls comma fix)

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| 7hk777q | 0 | 9 | 12 | 234223 | 260502 | 20539 |
| Jif6s6f | 0 | 2 | 32 | 571874 | 1521614 | 43104 |
| LFF3Ep5 | 0 | 2 | 15 | 281675 | 324172 | 25061 |
| NSDoUKT | 0 | 4 | 19 | 388194 | 510436 | 23689 |
| rcyUexT | 0 | 2 | 9 | 184133 | 132040 | 24181 |

- pass 0/5; failed mean **3.8** ([9,2,2,4,2]); turns mean 17.4; elapsed mean 332s; prompt mean 549,753; completion mean 27,315.

### cargo-flight-dispatch — job \`jobs-sweetest/sweetest-cargo-n5b\` (after stream-retry fix)

| trial | reward | failed | turns | elapsed_ms | prompt_tokens | completion_tokens |
|---|---|---|---|---|---|---|
| KbaQ3YB | 0 | 8 | 17 | 268828 | 529691 | 22194 |
| LVq44Cy | 0 | 18 | 7 | 237000 | 102465 | 23113 |
| RhebhVt | 0 | 8 | 20 | 340073 | 626934 | 32425 |
| WebqmHn | 0 | 8 | 10 | 162725 | 220023 | 22643 |
| mbWR5zC | 0 | 8 | 14 | 212601 | 308430 | 29207 |

- pass 0/5; failed mean **10.0** ([8,18,8,8,8]); turns mean 13.6; elapsed mean 244s; prompt mean 357,509; completion mean 25,916.
- LVq44Cy hit \`stream interrupted (no finish_reason)\` three times in a row and stopped early (7 turns, 18 failed).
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

1. Multiple tool_calls in one turn were joined without commas -> HTTP 400 \`invalid character '{' after array element\`. Fixed in agent.blood; first bun n=5 run (\`sweetest-bun-n5\`) was invalidated.
2. Stream ending without finish_reason was treated as a final (empty) answer -> agent stopped with no output. Fixed: retry up to 3 times, then error. cargo run \`sweetest-cargo-n5\` (before fix) had 2 such early stops; rerun as \`sweetest-cargo-n5b\`.

## Build notes

- Linux binary: \`build/sweetest-linux-amd64\` (3.45MB), built in Debian 12 bookworm container with clang-16 and Blood 0.0.26 (glibc 2.36 matches the task images). A persistent builder container \`sweetest-builder\` holds clang-16 + \`/opt/blood\`.
- Harbor adapter: \`eval/harbor/sweetest_agent.py\`.
