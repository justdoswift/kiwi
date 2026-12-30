#!/usr/bin/env python3
"""Normalize agent wall-clock time to a reference model speed.

Model latency varies a lot between runs (gateway queueing / ttft spikes /
throughput), so raw elapsed is not a fair harness-speed metric.  We convert
each trial into the time it would take at a fixed reference speed:

    norm_s = turns * TTFT_REF + completion_tokens / TPS_REF + tool_s

* TTFT_REF  : reference seconds to first token per request (default 6.4s =
              median ttft of the sweetest-top10 run, 202 requests)
* TPS_REF   : reference generation speed in tokens/s (default 177.5 =
              total completion tokens / total generation seconds of that run)
* tool_s    : real tool execution time (model-independent)

Works for both sweetest jobs (jobs-sweetest/<job>/<trial>/result.json +
sweetest-*-agent.jsonl trace) and Sweet baseline jobs (jobs-rs/<job>/<trial>/
result.json + agent/sweet/logs/summary.jsonl).

Usage:
  python3 eval/normalize_speed.py jobs-sweetest/sweetest-top10
  python3 eval/normalize_speed.py ~/Documents/coolweb/Sweet/jobs-rs/fht-sweet-blood-top10-20261228
"""
import glob
import json
import os
import statistics as st
import sys

TTFT_REF = 6.4
TPS_REF = 177.5


def load_trial(d):
    """Return dict with reward, turns, elapsed_s, ttft_s, gen_s, ct, tool_s."""
    rj = os.path.join(d, 'result.json')
    if not os.path.exists(rj):
        return None
    t = json.load(open(rj))
    if not t.get('finished_at'):
        return None
    reward = ((t.get('verifier_result') or {}).get('rewards') or {}).get('reward')
    out = dict(name=os.path.basename(d.rstrip('/')).split('__')[0], reward=reward,
               turns=0, elapsed_s=0.0, ttft_s=0.0, gen_s=0.0, ct=0, tool_s=0.0, source='sweetest')

    tf = glob.glob(os.path.join(d, 'agent/sweetest/logs/sweetest-*-agent.jsonl'))
    if tf:
        ttfts = []
        for line in open(tf[0]):
            try:
                o = json.loads(line)
            except Exception:
                continue
            ty = o.get('type')
            if ty == 'request':
                dur = o.get('duration_ms', 0) / 1000.0
                ttft = o.get('ttft_ms', 0) / 1000.0
                out['turns'] += 1
                out['ttft_s'] += ttft
                out['gen_s'] += max(dur - ttft, 0.0)
                out['ct'] += o.get('completion_tokens', 0)
                if ttft > 0:
                    ttfts.append(ttft)
            elif ty == 'tool_call_end':
                out['tool_s'] += o.get('duration_ms', 0) / 1000.0
        out['elapsed_s'] = (out['ttft_s'] + out['gen_s'] + out['tool_s'])
        out['ttft_med'] = st.median(ttfts) if ttfts else 0.0
        return out

    sf = glob.glob(os.path.join(d, 'agent/sweet/logs/summary.jsonl'))
    if sf:
        lines = [json.loads(l) for l in open(sf[0]) if l.strip()]
        if lines:
            s = lines[-1]
            out['source'] = 'sweet'
            out['turns'] = s.get('requests') or 0
            out['elapsed_s'] = (s.get('elapsed_ms') or 0) / 1000.0
            out['ct'] = s.get('output_tokens') or 0
            tool_ms = 0.0
            for op in (s.get('operations') or {}).values():
                if isinstance(op, dict) and op.get('kind') == 'tool':
                    tool_ms += op.get('total_ms') or 0
            out['tool_s'] = tool_ms / 1000.0
            # sweet summary has no ttft/gen split; derive gen from tokens/s
            out['gen_s'] = out['ct'] / TPS_REF if out['ct'] else 0.0
            out['ttft_s'] = max(out['elapsed_s'] - out['gen_s'] - out['tool_s'], 0.0)
            return out
    return None


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    root = sys.argv[1]
    trials = []
    for d in sorted(glob.glob(os.path.join(root, '*__*/'))):
        t = load_trial(d)
        if t:
            trials.append(t)
    if not trials:
        print('no finished trials under', root)
        sys.exit(1)

    print('%-26s %6s %6s %6s %6s %6s %7s %8s %7s' % (
        'task', 'reward', 'turns', 'raw_s', 'ttft_s', 'gen_s', 'tool_s', 'ct', 'norm_s'))
    for t in trials:
        norm = t['turns'] * TTFT_REF + (t['ct'] / TPS_REF if TPS_REF else 0) + t['tool_s']
        t['norm_s'] = norm
        print('%-26s %6s %6d %6.0f %6.0f %6.0f %7.0f %8d %7.0f' % (
            t['name'], t['reward'], t['turns'], t['elapsed_s'], t['ttft_s'], t['gen_s'],
            t['tool_s'], t['ct'], norm))

    n = len(trials)
    raw = sum(t['elapsed_s'] for t in trials)
    norm = sum(t['norm_s'] for t in trials)
    ttft = sum(t['ttft_s'] for t in trials)
    gen = sum(t['gen_s'] for t in trials)
    tool = sum(t['tool_s'] for t in trials)
    turns = sum(t['turns'] for t in trials)
    ct = sum(t['ct'] for t in trials)
    passed = sum(1 for t in trials if t['reward'] == 1.0)
    print()
    print('trials=%d passed=%d/%d' % (n, passed, n))
    print('raw total=%.0fs (mean %.0fs) | ttft=%.0fs gen=%.0fs tool=%.0fs' % (
        raw, raw / n, ttft, gen, tool))
    print('measured speed: ttft median=%.1fs  gen=%.1f tok/s  (ref %.1fs / %.1f tok/s)' % (
        st.median([t.get('ttft_med', 0) for t in trials if t.get('ttft_med')]) if any(t.get('ttft_med') for t in trials) else 0,
        ct / gen if gen else 0, TTFT_REF, TPS_REF))
    print('NORMALIZED total=%.0fs (mean %.0fs)  = turns*%.1f + ct/%.1f + tool' % (
        norm, norm / n, TTFT_REF, TPS_REF))
    print('turns=%d  ct=%d  tool=%.0fs' % (turns, ct, tool))
    ttft_med = st.median([t['ttft_med'] for t in trials if t.get('ttft_med')]) if any(t.get('ttft_med') for t in trials) else 0.0
    tps = ct / gen if gen else 0.0
    if ttft_med > 0 and tps > 0:
        print('model speed coefficient: ttft x%.2f (%.1fs/%.1fs)  gen x%.2f (%.0f/%.0f tok/s)' % (
            ttft_med / TTFT_REF, ttft_med, TTFT_REF, TPS_REF / tps, tps, TPS_REF))


if __name__ == '__main__':
    main()
