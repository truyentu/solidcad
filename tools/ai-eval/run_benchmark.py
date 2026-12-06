#!/usr/bin/env python3
"""Track B1 & Track B2 40-Case AI-CAD Eval Suite Runner (6 Quantitative Metrics + Ledger JSONL)."""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import json
import os
import re
import statistics
import subprocess
import sys
import tempfile
from typing import Any, Dict, List
import uuid

THIS_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(THIS_DIR, "..", ".."))
SIDECAR_ROOT = os.path.join(REPO_ROOT, "tools", "tubecad-ai-sidecar")
sys.path.insert(0, THIS_DIR)
sys.path.insert(0, SIDECAR_ROOT)

from scan_fixture_gen import ensure_eval_scan_fixture
from tasks_l1_l2 import get_l1_tasks, get_l2_tasks
from tasks_l3_l4 import get_l3_tasks, get_l4_tasks
from tubecad_sidecar import McpWorkerPool, MockDeterministicProvider, SidecarOrchestrator, create_provider, prompt_builder


def _default_worker_exe() -> str:
    cand = os.path.join(REPO_ROOT, "out", "vscode-build", "bin", "Release", "tubecad_worker.exe")
    return cand


def _box_volume(mn: List[float], mx: List[float]) -> float:
    return max(0.0, mx[0] - mn[0]) * max(0.0, mx[1] - mn[1]) * max(0.0, mx[2] - mn[2])


def _compute_bbox_and_vol_iou(snap: Dict[str, Any], verify_rep: Dict[str, Any], ref_vol: float, ref_bbox: Dict[str, Any]) -> tuple[float, float]:
    actual_vol = float(verify_rep.get("totalVolumeMm3", 0.0))
    if ref_vol <= 1e-6 or actual_vol <= 1e-6:
        vol_ratio = 0.0
    else:
        vol_ratio = min(actual_vol, ref_vol) / max(actual_vol, ref_vol)

    # Measure CAD-only 3D BBox (excluding background STL scan bounds)
    cur_bbox = verify_rep.get("cadBBoxMm") or snap.get("globalAndScan", {}).get("worldBBoxMm", {})
    if "min" not in cur_bbox or "max" not in cur_bbox or "min" not in ref_bbox or "max" not in ref_bbox:
        return 0.0, 999.0

    c_min = [float(cur_bbox["min"][k]) for k in range(3)]
    c_max = [float(cur_bbox["max"][k]) for k in range(3)]
    r_min = [float(ref_bbox["min"][k]) for k in range(3)]
    r_max = [float(ref_bbox["max"][k]) for k in range(3)]

    max_dev = 0.0
    for k in range(3):
        max_dev = max(max_dev, abs(c_min[k] - r_min[k]), abs(c_max[k] - r_max[k]))

    i_min = [max(c_min[k], r_min[k]) for k in range(3)]
    i_max = [min(c_max[k], r_max[k]) for k in range(3)]
    inter_v = _box_volume(i_min, i_max)
    union_v = _box_volume(c_min, c_max) + _box_volume(r_min, r_max) - inter_v
    aabb_iou = (inter_v / union_v) if union_v > 1e-9 else 0.0
    vol_iou = aabb_iou * vol_ratio
    return round(vol_iou, 6), round(max_dev, 4)


def _write_trace_jsonl(trace_path: str, stl_path: str, committed_steps: List[Dict[str, Any]]) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(trace_path)), exist_ok=True)
    empty_proj = {
        "schemaVersion": 3,
        "format": "TubeCAD.Project.v3",
        "document": {"name": "EvalTask", "referencePlanes": [], "sketches": [], "features": []},
    }
    with open(trace_path, "w", encoding="utf-8") as fp:
        init_rec: Dict[str, Any] = {
            "kind": "workspace_init",
            "workspaceProject": empty_proj,
            "stateHash": "",
        }
        if stl_path:
            init_rec["stlFilePath"] = stl_path
            init_rec["autoLoadScan"] = True
        fp.write(json.dumps(init_rec, separators=(",", ":")) + "\n")
        for step in committed_steps:
            rec = {
                "kind": "tx_commit",
                "transaction": step["transaction"],
                "stateHashBefore": step.get("stateHashBefore", ""),
                "stateHashAfter": step.get("stateHashAfter", ""),
            }
            fp.write(json.dumps(rec, separators=(",", ":")) + "\n")


def _verify_trace_replay(worker_exe: str, trace_path: str, replay_out_dir: str) -> bool:
    env = os.environ.copy()
    wdir = os.path.dirname(os.path.abspath(worker_exe))
    env["PATH"] = wdir + os.pathsep + env.get("PATH", "")
    env["QT_PLUGIN_PATH"] = wdir
    proc = subprocess.run(
        [worker_exe, "--mode=replay-trace", "--input", trace_path, "--output", replay_out_dir],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=env,
        timeout=180,
    )
    if proc.returncode != 0:
        return False
    rep_file = os.path.join(replay_out_dir, "replay_report.json")
    if not os.path.exists(rep_file):
        return False
    with open(rep_file, "r", encoding="utf-8") as fp:
        rep = json.load(fp)
    has_expected_hashes = False
    with open(trace_path, "r", encoding="utf-8") as tfp:
        for ln in tfp:
            raw = ln.strip()
            if not raw:
                continue
            try:
                rec = json.loads(raw)
                if isinstance(rec, dict) and any(
                    bool(str(rec.get(k, "")).strip())
                    for k in ("stateHash", "stateHashBefore", "stateHashAfter", "stateHashRestored")
                ):
                    has_expected_hashes = True
                    break
            except json.JSONDecodeError:
                pass
    hash_ok = (int(rep.get("hashMatches", 0)) >= 1) if has_expected_hashes else True
    return bool(rep.get("success", False)) and int(rep.get("hashMismatches", 1)) == 0 and hash_ok


def main() -> int:
    parser = argparse.ArgumentParser(description="TubeCAD 40-Case AI-CAD Eval Suite Runner (Track B1 + B2)")
    parser.add_argument("--model", default="mock-deterministic", help="Model/provider identifier")
    parser.add_argument("--worker", default=_default_worker_exe(), help="Path to tubecad_worker.exe")
    parser.add_argument("--tier", default="ALL", choices=["ALL", "L1", "L2", "L3", "L4"])
    parser.add_argument("--ledger", default=os.path.join(REPO_ROOT, "debug_output", "ai_eval", "eval_ledger.jsonl"))
    parser.add_argument("--output", default=os.path.join(REPO_ROOT, "debug_output", "ai_eval", "latest_eval_report.json"))
    parser.add_argument("--checkpoint", default="", help="Optional JSON checkpoint file saved atomically after every task")
    parser.add_argument("--verify-replay", action="store_true", help="Also run Track B1 C++ --mode=replay-trace on every task")
    args = parser.parse_args()

    if not os.path.exists(args.worker):
        print(f"ERROR: tubecad_worker.exe not found at '{args.worker}'", file=sys.stderr)
        return 2

    eval_base = os.path.join(REPO_ROOT, "debug_output", "ai_eval")
    scan_fixture = ensure_eval_scan_fixture(os.path.join(eval_base, "fixtures", "eval_scan_fixture.stl"))

    all_tasks: List[Dict[str, Any]] = []
    if args.tier in ("ALL", "L1"):
        all_tasks.extend(get_l1_tasks())
    if args.tier in ("ALL", "L2"):
        all_tasks.extend(get_l2_tasks(scan_fixture))
    if args.tier in ("ALL", "L3"):
        all_tasks.extend(get_l3_tasks())
    if args.tier in ("ALL", "L4"):
        all_tasks.extend(get_l4_tasks(scan_fixture))

    provider = create_provider(args.model)
    is_mock_provider = isinstance(provider, MockDeterministicProvider)
    if is_mock_provider:
        traces_dir = os.path.join(eval_base, "golden_traces")
    else:
        safe_model = re.sub(r"[^A-Za-z0-9_.-]+", "_", args.model).strip("_") or "track_b2"
        traces_dir = os.path.join(eval_base, "traces_track_b2", safe_model)
    pool = McpWorkerPool(args.worker, pool_size=2)
    orch = SidecarOrchestrator(provider=provider, worker_pool=pool, max_repair_rounds=3)

    ckpt_map: Dict[str, Dict[str, Any]] = {}
    if args.checkpoint and os.path.exists(args.checkpoint):
        with open(args.checkpoint, "r", encoding="utf-8") as cfp:
            saved_ckpt = json.load(cfp)
        if isinstance(saved_ckpt, dict) and saved_ckpt.get("model") == args.model:
            ckpt_map = saved_ckpt.get("completedTasks", {})

    task_records: List[Dict[str, Any]] = []
    tier_stats: Dict[str, Dict[str, int]] = {t: {"total": 0, "passed": 0} for t in ("L1", "L2", "L3", "L4")}
    syntax_pass_1_cnt = 0
    closed_loop_pass_1_cnt = 0
    closed_loop_pass_3_cnt = 0
    dang_el_zero_cnt = 0
    sir_zero_cnt = 0
    toporef_intact_cnt = 0
    dfm_pass_cnt = 0
    replay_pass_cnt = 0
    vol_ious: List[float] = []
    bbox_devs: List[float] = []
    latencies_s: List[float] = []
    tokens_list: List[int] = []

    try:
        with tempfile.TemporaryDirectory(prefix="tubecad_eval_sensors_") as tmp_sensors:
            for idx, task in enumerate(all_tasks):
                tid = task["id"]
                tier = task["tier"]
                tier_stats[tier]["total"] += 1

                if tid in ckpt_map:
                    cached = ckpt_map[tid]
                    res = cached["res"]
                    vrep = res.get("verifyReport", {})
                    final_snap = cached.get("finalSnap", {})
                else:
                    # Reset worker workspace cleanly before each task
                    load_args: Dict[str, Any] = {}
                    if task.get("stl_file_path"):
                        load_args["stlFilePath"] = task["stl_file_path"]
                    for w in pool.workers:
                        w.rpc_call("workspace.load", load_args)

                    run_spec = dict(task)
                    if not is_mock_provider:
                        # Strip canonical answers while preserving setup_tubescript / post_coedit_resize for orchestrator setup!
                        for leak_key in (
                            "canonical_tubescript", "suboptimal_tubescript", "canonical_transaction",
                            "suboptimal_transaction", "mock_step_synthesizers", "expected_volume_mm3",
                            "expected_bbox_mm", "faulty_initial_tubescript",
                        ):
                            run_spec.pop(leak_key, None)
                    is_multi_step = (
                        bool(run_spec.get("setup_tubescript"))
                        or int(run_spec.get("num_agent_steps", 1)) > 1
                        or bool(run_spec.get("post_coedit_resize"))
                    )
                    if not is_multi_step:
                        run_spec["commit_to_worker"] = True

                    n_cands = 1 if args.model.lower().startswith(("mock", "antigravity")) else 2
                    res = orch.run_closed_loop(
                        task_spec=run_spec,
                        n_candidates=n_cands,
                        sensor_dir=os.path.join(tmp_sensors, tid),
                    )
                    vrep = res.get("verifyReport", {})
                    final_snap = pool.primary.rpc_call("workspace.capture_snapshot", {"detailLevel": "Compact"})
                    if args.checkpoint:
                        ckpt_map[tid] = {"res": res, "finalSnap": final_snap}
                        os.makedirs(os.path.dirname(os.path.abspath(args.checkpoint)), exist_ok=True)
                        tmp_ckpt = f"{args.checkpoint}.{os.getpid()}.{uuid.uuid4().hex[:6]}.tmp"
                        with open(tmp_ckpt, "w", encoding="utf-8") as cfp:
                            json.dump({"model": args.model, "completedTasks": ckpt_map}, cfp, ensure_ascii=False)
                        os.replace(tmp_ckpt, args.checkpoint)

                passed = bool(res.get("passed", False))
                passed_at_1 = bool(passed and res.get("passAt1", int(res.get("iterationsUsed", 1)) == 1))
                if passed:
                    tier_stats[tier]["passed"] += 1
                    closed_loop_pass_3_cnt += 1
                if passed_at_1:
                    closed_loop_pass_1_cnt += 1
                if res.get("syntaxPassAt1"):
                    syntax_pass_1_cnt += 1
                if vrep.get("geometryValid") and float(vrep.get("danglingEdgeLengthMm", 1.0)) <= 1e-4:
                    dang_el_zero_cnt += 1
                if vrep.get("geometryValid") and float(vrep.get("selfIntersectionRatioPct", 1.0)) <= 1e-6:
                    sir_zero_cnt += 1
                if vrep.get("geometryValid") and int(vrep.get("danglingTopoRefCount", 1)) == 0:
                    toporef_intact_cnt += 1
                if vrep.get("dfmAllClear"):
                    dfm_pass_cnt += 1

                # Strict Golden Reference fidelity (0 self-comparison fallback!)
                if "expected_volume_mm3" not in task or "expected_bbox_mm" not in task:
                    raise RuntimeError(f"Task '{tid}' is missing mandatory Golden Reference expected_volume_mm3 / expected_bbox_mm.")
                ref_vol = float(task["expected_volume_mm3"])
                ref_bbox = dict(task["expected_bbox_mm"])
                v_iou, b_dev = _compute_bbox_and_vol_iou(final_snap, vrep, ref_vol, ref_bbox)
                vol_ious.append(v_iou if passed else 0.0)
                bbox_devs.append(b_dev)
                latencies_s.append(float(res.get("latencyMs", 0.0)) / 1000.0)
                tokens_list.append(int(res.get("tokensUsed", 0)))

                # Emit .tctrace.jsonl & optionally run Track B1 C++ TraceReplayRunner
                committed_steps: List[Dict[str, Any]] = []
                if isinstance(res.get("committedStepRecords"), list) and res["committedStepRecords"]:
                    committed_steps.extend(res["committedStepRecords"])
                elif "committedStepTransactions" in res:
                    for stx in res["committedStepTransactions"]:
                        committed_steps.append({"transaction": stx})
                elif res.get("stagedResponse", {}).get("resolvedTransaction"):
                    sr = res["stagedResponse"]
                    committed_steps.append({
                        "transaction": sr["resolvedTransaction"],
                        "stateHashBefore": sr.get("stateHashBefore", ""),
                        "stateHashAfter": sr.get("stateHashAfter", ""),
                    })

                trace_file = os.path.join(traces_dir, f"{tid}.tctrace.jsonl")
                if committed_steps:
                    _write_trace_jsonl(trace_file, str(task.get("stl_file_path", "")), committed_steps)

                replay_ok = False
                if args.verify_replay and committed_steps and passed:
                    replay_ok = _verify_trace_replay(
                        args.worker, trace_file, os.path.join(tmp_sensors, f"replay_{idx}_{tid}")
                    )
                    if replay_ok:
                        replay_pass_cnt += 1

                task_records.append({
                    "id": tid,
                    "tier": tier,
                    "passed": passed,
                    "rewardTotal": res.get("bestRewardTotal", -10.0),
                    "volumeMm3": round(float(vrep.get("totalVolumeMm3", 0.0)), 2),
                    "volumetricIoU": v_iou,
                    "latencyMs": res.get("latencyMs", 0.0),
                    "trackB1ReplayOk": replay_ok if args.verify_replay else None,
                })
                if not passed:
                    print(f"[FAIL] {tid}: reward={res.get('bestRewardTotal')} diags={vrep.get('diagnostics')}", file=sys.stderr)
    finally:
        pool.close()

    n_total = max(1, len(all_tasks))
    pct = lambda c: round(100.0 * c / n_total, 2)
    summary: Dict[str, Any] = {
        "schemaVersion": "tubecad.ai_eval_report.v1",
        "timestampUtc": datetime.now(timezone.utc).isoformat(),
        "model": args.model,
        "totalTasks": len(all_tasks),
        "passedTasks": closed_loop_pass_3_cnt,
        "trackB1ReplayPassed": replay_pass_cnt if args.verify_replay else None,
        "tiers": tier_stats,
        "metrics": {
            "syntax_and_schema_pass_at_1_pct": pct(syntax_pass_1_cnt),
            "closed_loop_pass_at_1_pct": pct(closed_loop_pass_1_cnt),
            "closed_loop_pass_at_3_pct": pct(closed_loop_pass_3_cnt),
            "brep_topological_health": {
                "dang_el_zero_pct": pct(dang_el_zero_cnt),
                "sir_zero_pct": pct(sir_zero_cnt),
                "toporef_intact_pct": pct(toporef_intact_cnt),
            },
            "shop_floor_dfm_pass_rate_pct": pct(dfm_pass_cnt),
            "geometric_fidelity": {
                "mean_volumetric_iou": round(statistics.mean(vol_ious) if vol_ious else 0.0, 4),
                "max_surface_bbox_deviation_mm": round(max(bbox_devs) if bbox_devs else 0.0, 4),
            },
            "interactive_efficiency": {
                "median_latency_s": round(statistics.median(latencies_s) if latencies_s else 0.0, 4),
                "mean_tokens_per_task": round(statistics.mean(tokens_list) if tokens_list else 0.0, 1),
            },
        },
        "tasks": task_records,
    }

    if args.output:
        os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
        with open(args.output, "w", encoding="utf-8") as fp:
            json.dump(summary, fp, indent=2, ensure_ascii=False)

    if args.ledger:
        os.makedirs(os.path.dirname(os.path.abspath(args.ledger)), exist_ok=True)
        ledger_entry = {
            "timestampUtc": summary["timestampUtc"],
            "model": args.model,
            "totalTasks": summary["totalTasks"],
            "passedTasks": summary["passedTasks"],
            "trackB1ReplayPassed": summary["trackB1ReplayPassed"],
            "tiers": summary["tiers"],
            "metrics": summary["metrics"],
        }
        with open(args.ledger, "a", encoding="utf-8") as fp:
            fp.write(json.dumps(ledger_entry, ensure_ascii=False) + "\n")

    print(
        f"[AI-CAD Eval] model={args.model} passed={closed_loop_pass_3_cnt}/{len(all_tasks)} "
        f"DFM={summary['metrics']['shop_floor_dfm_pass_rate_pct']}% "
        f"IoU={summary['metrics']['geometric_fidelity']['mean_volumetric_iou']}"
    )
    return 0 if closed_loop_pass_3_cnt == len(all_tasks) and (not args.verify_replay or replay_pass_cnt == len(all_tasks)) else 1


if __name__ == "__main__":
    sys.exit(main())
