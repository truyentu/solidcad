#!/usr/bin/env python3
"""Eval Suite v2 Runner (20 Stage B-2/B-3/B-4 Tasks + Track B1 Trace Replay + MCP Measure/BOM/ShopPack Check)."""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import json
import os
import subprocess
import sys
import tempfile
from typing import Any, Dict, List
import zipfile

THIS_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(THIS_DIR, "..", ".."))
SIDECAR_ROOT = os.path.join(REPO_ROOT, "tools", "tubecad-ai-sidecar")
sys.path.insert(0, THIS_DIR)
sys.path.insert(0, SIDECAR_ROOT)

from run_benchmark import _compute_bbox_and_vol_iou, _default_worker_exe, _verify_trace_replay, _write_trace_jsonl
from tasks_v2_stage_b import _GOLDEN_V2_PATH, get_v2_stage_b_tasks
from tubecad_sidecar import McpWorkerPool, MockDeterministicProvider, SidecarOrchestrator, create_provider


def main() -> int:
    parser = argparse.ArgumentParser(description="TubeCAD AI Co-Pilot v2 20-Case Eval Suite Runner")
    parser.add_argument("--model", default="mock-deterministic", help="Model/provider identifier")
    parser.add_argument("--worker", default=_default_worker_exe(), help="Path to tubecad_worker.exe")
    parser.add_argument("--output", default=os.path.join(REPO_ROOT, "debug_output", "ai_eval", "latest_eval_v2_report.json"))
    parser.add_argument("--verify-replay", action="store_true", help="Verify C++ Track B1 --mode=replay-trace on every task")
    parser.add_argument("--write-golden", action="store_true", help="Generate/refresh golden_references_v2.json from verified MockDeterministic runs")
    args = parser.parse_args()

    if not os.path.exists(args.worker):
        print(f"ERROR: tubecad_worker.exe not found at '{args.worker}'", file=sys.stderr)
        return 2

    tasks = get_v2_stage_b_tasks()
    provider = create_provider(args.model)
    is_mock = isinstance(provider, MockDeterministicProvider)
    traces_dir = os.path.join(REPO_ROOT, "debug_output", "ai_eval", "golden_traces_v2")
    pool = McpWorkerPool(args.worker, pool_size=2)
    orch = SidecarOrchestrator(provider=provider, worker_pool=pool, max_repair_rounds=3)

    records: List[Dict[str, Any]] = []
    golden_out: Dict[str, Any] = {}
    pass_cnt = 0
    pass1_cnt = 0
    replay_cnt = 0
    mcp_tools_ok = True

    try:
        with tempfile.TemporaryDirectory(prefix="tubecad_eval_v2_") as tmp_dir:
            for idx, task in enumerate(tasks):
                tid = task["id"]
                for w in pool.workers:
                    w.rpc_call("workspace.load", {})

                run_spec = dict(task)
                if not is_mock:
                    for lk in ("canonical_tubescript", "mock_step_synthesizers", "expected_volume_mm3", "expected_bbox_mm"):
                        run_spec.pop(lk, None)
                is_multi = bool(run_spec.get("setup_tubescript")) or int(run_spec.get("num_agent_steps", 1)) > 1
                if not is_multi:
                    run_spec["commit_to_worker"] = True

                res = orch.run_closed_loop(task_spec=run_spec, n_candidates=1, sensor_dir=os.path.join(tmp_dir, tid))
                vrep = res.get("verifyReport", {})
                snap = pool.primary.rpc_call("workspace.capture_snapshot", {"detailLevel": "Compact"})
                passed = bool(res.get("passed", False))
                passed_at_1 = bool(passed and res.get("passAt1", int(res.get("iterationsUsed", 1)) == 1))

                if task.get("verify_mcp_tools") and passed:
                    meas = pool.primary.rpc_call("cad.measure", {"entityA": "B1", "entityB": "T1"})
                    bom = pool.primary.rpc_call("cad.cut_list_bom", {"includeCsv": True})
                    pack = pool.primary.rpc_call("cad.export_shop_pack", {"inMemoryZip": True, "packName": "EvalV2Pack"})
                    if not (meas.get("valid") and bom.get("totalTubeCount", 0) >= 1 and pack.get("ok") and int(pack.get("zipByteLength", 0)) > 100):
                        mcp_tools_ok = False
                        passed = False
                        res["error"] = "MCP tools verification failed on V2_20"

                if passed:
                    pass_cnt += 1
                if passed_at_1 and passed:
                    pass1_cnt += 1

                cur_bbox = vrep.get("cadBBoxMm") or snap.get("globalAndScan", {}).get("worldBBoxMm", {})
                actual_vol = float(vrep.get("totalVolumeMm3", 0.0))
                if args.write_golden and passed:
                    golden_out[tid] = {"expected_volume_mm3": round(actual_vol, 4), "expected_bbox_mm": cur_bbox}

                v_iou, b_dev = (1.0, 0.0)
                if "expected_volume_mm3" in task and "expected_bbox_mm" in task:
                    v_iou, b_dev = _compute_bbox_and_vol_iou(snap, vrep, float(task["expected_volume_mm3"]), dict(task["expected_bbox_mm"]))

                committed_steps: List[Dict[str, Any]] = []
                if isinstance(res.get("committedStepRecords"), list) and res["committedStepRecords"]:
                    committed_steps.extend(res["committedStepRecords"])
                elif res.get("stagedResponse", {}).get("resolvedTransaction"):
                    sr = res["stagedResponse"]
                    committed_steps.append({
                        "transaction": sr["resolvedTransaction"],
                        "stateHashBefore": sr.get("stateHashBefore", ""),
                        "stateHashAfter": sr.get("stateHashAfter", ""),
                    })
                trace_file = os.path.join(traces_dir, f"{tid}.tctrace.jsonl")
                if committed_steps:
                    _write_trace_jsonl(trace_file, "", committed_steps)

                replay_ok = False
                if args.verify_replay and committed_steps and passed:
                    replay_ok = _verify_trace_replay(args.worker, trace_file, os.path.join(tmp_dir, f"replay_{idx}_{tid}"))
                    if replay_ok:
                        replay_cnt += 1

                records.append({
                    "id": tid,
                    "tier": task["tier"],
                    "passed": passed,
                    "passAt1": passed_at_1,
                    "rewardTotal": float(vrep.get("rewardTotal", 0.0)),
                    "volumeMm3": round(actual_vol, 3),
                    "volIoU": v_iou,
                    "bboxMaxDevMm": b_dev,
                    "replayOk": replay_ok,
                    "error": res.get("error", ""),
                })
                status = "PASS" if passed else "FAIL"
                print(f"[{idx + 1:02d}/{len(tasks)}] {tid:<40} {status}  reward={vrep.get('rewardTotal', 0.0):.1f}  vol={actual_vol:.1f}  replay={replay_ok}")
    finally:
        pool.close()

    if args.write_golden and len(golden_out) == len(tasks):
        with open(_GOLDEN_V2_PATH, "w", encoding="utf-8") as gfp:
            json.dump(golden_out, gfp, indent=2)
        print(f"Wrote {len(golden_out)} golden references -> {_GOLDEN_V2_PATH}")

    report = {
        "suite": "TubeCAD.EvalSuite.v2",
        "timestampUtc": datetime.now(timezone.utc).isoformat(),
        "model": args.model,
        "totalTasks": len(tasks),
        "passedTasks": pass_cnt,
        "passAt1Tasks": pass1_cnt,
        "passAt1Pct": round(100.0 * pass1_cnt / max(1, len(tasks)), 2),
        "replayVerifiedTasks": replay_cnt,
        "mcpToolsOk": mcp_tools_ok,
        "tasks": records,
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
    with open(args.output, "w", encoding="utf-8") as fp:
        json.dump(report, fp, indent=2)

    all_ok = (pass_cnt == len(tasks)) and mcp_tools_ok and ((not args.verify_replay) or (replay_cnt == len(tasks)))
    print(f"Eval Suite v2 Summary: {pass_cnt}/{len(tasks)} PASS (Pass@1={report['passAt1Pct']}%), Replay={replay_cnt}/{len(tasks)}, MCP={mcp_tools_ok}")
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
