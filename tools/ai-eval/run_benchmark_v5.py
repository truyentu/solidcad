#!/usr/bin/env python3
"""Eval Suite v5 Runner (6 Surface / Sub-D Wave 2 Tasks + Track B1 Replay + Wave 2 MCP Tools)."""

from __future__ import annotations

import argparse
import base64
from datetime import datetime, timezone
import json
import os
import sys
import tempfile
from typing import Any, Dict, List

THIS_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(THIS_DIR, "..", ".."))
SIDECAR_ROOT = os.path.join(REPO_ROOT, "tools", "tubecad-ai-sidecar")
sys.path.insert(0, THIS_DIR)
sys.path.insert(0, SIDECAR_ROOT)

from run_benchmark import _compute_bbox_and_vol_iou, _default_worker_exe, _verify_trace_replay, _write_trace_jsonl
from tasks_v5_surface_wave2 import _GOLDEN_V5_PATH, get_v5_surface_wave2_tasks
from tubecad_sidecar import McpWorkerPool, MockDeterministicProvider, SidecarOrchestrator, create_provider


def _verify_wave2_mcp_tools(pool: McpWorkerPool, spec: Dict[str, Any]) -> tuple[bool, str]:
    if spec.get("check_thicken"):
        tc = pool.primary.rpc_call("cad.surface_thicken_check", {})
        if not tc.get("ok") or float(tc.get("meanMeasuredThicknessMm", 0.0)) <= 0.1:
            return False, f"cad.surface_thicken_check invalid: {tc}"
    if isinstance(spec.get("check_lod"), dict):
        req = spec["check_lod"]
        lod = pool.primary.rpc_call("cad.surface_lod_info", {})
        if not lod.get("ok") or int(lod.get("maxActiveEditLevel", 0)) < int(req.get("minActiveLevel", 1)):
            return False, f"cad.surface_lod_info level mismatch: {lod}"
        if int(lod.get("totalStoredDeltaCount", 0)) < int(req.get("minDeltas", 0)):
            return False, f"cad.surface_lod_info delta count mismatch: {lod}"
    if isinstance(spec.get("check_dimension"), dict):
        req = spec["check_dimension"]
        dm = pool.primary.rpc_call("cad.surface_dimension_check", {})
        if not dm.get("ok") or int(dm.get("totalConstraintCount", 0)) <= 0:
            return False, f"cad.surface_dimension_check failed: {dm}"
        if float(dm.get("maxDistResidualMm", 99.0)) > float(req.get("maxDistResidualMm", 0.01)) + 1e-4:
            return False, f"cad.surface_dimension_check residual too high: {dm}"
    if isinstance(spec.get("check_curve3d"), dict):
        req = spec["check_curve3d"]
        cv = pool.primary.rpc_call("cad.surface_curve3d_info", {})
        if not cv.get("ok") or int(cv.get("curveCount", 0)) < int(req.get("minCurves", 1)):
            return False, f"cad.surface_curve3d_info invalid: {cv}"
        if float(cv.get("maxDeviationMm", 99.0)) > float(req.get("maxDeviationMm", 0.01)) + 1e-4:
            return False, f"cad.surface_curve3d_info deviation > limit: {cv}"
    if isinstance(spec.get("check_power_shell"), dict):
        req = spec["check_power_shell"]
        ps = pool.primary.rpc_call("cad.surface_power_shell_check", {})
        if not ps.get("ok") or int(ps.get("piercedFaceCount", 0)) < int(req.get("minPierced", 0)):
            return False, f"cad.surface_power_shell_check failed: {ps}"
        if float(ps.get("maxOuterSkinDriftMm", 99.0)) > float(req.get("maxOuterSkinDriftMm", 0.02)) + 1e-4:
            return False, f"cad.surface_power_shell_check outer skin drift too high: {ps}"
    if spec.get("verify_step"):
        st = pool.primary.rpc_call("cad.surface_export_step", {"includeStepBase64": True, "allowSurfaceShells": False})
        if not st.get("ok") or int(st.get("byteLength", 0)) < 500:
            return False, f"cad.surface_export_step failed or empty: {st}"
        if int(st.get("quasiUniformSixPoleCount", -1)) != 0:
            return False, f"STEP contains forbidden 6-pole .QUASI_UNIFORM_KNOTS. edges: {st.get('quasiUniformSixPoleCount')}"
        step_txt = base64.b64decode(st.get("stepBase64", "")).decode("utf-8", errors="replace")
        if "ISO-10303-21" not in step_txt or "B_SPLINE_SURFACE_WITH_KNOTS" not in step_txt:
            return False, "Exported STEP missing ISO-10303-21 or B_SPLINE_SURFACE_WITH_KNOTS header"
    return True, ""


def main() -> int:
    parser = argparse.ArgumentParser(description="TubeCAD AI Co-Pilot v5 Surface / Sub-D Wave 2 6-Task Eval Runner")
    parser.add_argument("--model", default="mock-deterministic", help="Model/provider identifier")
    parser.add_argument("--worker", default=_default_worker_exe(), help="Path to tubecad_worker.exe")
    parser.add_argument("--output", default=os.path.join(REPO_ROOT, "debug_output", "surface-w2-s5", "latest_eval_v5_surface_wave2_report.json"))
    parser.add_argument("--verify-replay", action="store_true", help="Verify C++ Track B1 --mode=replay-trace on every task")
    parser.add_argument("--write-golden", action="store_true", help="Write golden_references_v5_surface_wave2.json")
    args = parser.parse_args()

    if not os.path.exists(args.worker):
        print(f"ERROR: tubecad_worker.exe not found at '{args.worker}'", file=sys.stderr)
        return 2

    tasks = get_v5_surface_wave2_tasks()
    provider = create_provider(args.model)
    is_mock = isinstance(provider, MockDeterministicProvider)
    traces_dir = os.path.join(REPO_ROOT, "debug_output", "surface-w2-s5", "golden_traces_v5_surface_wave2")
    pool = McpWorkerPool(args.worker, pool_size=2)
    orch = SidecarOrchestrator(provider=provider, worker_pool=pool, max_repair_rounds=3)

    records: List[Dict[str, Any]] = []
    golden_out: Dict[str, Any] = {}
    pass_cnt = 0
    replay_cnt = 0
    mcp_tools_ok = True

    try:
        with tempfile.TemporaryDirectory(prefix="tubecad_eval_v5_w2_") as tmp_dir:
            for idx, task in enumerate(tasks):
                tid = task["id"]
                for w in pool.workers:
                    w.rpc_call("workspace.load", {})

                run_spec = dict(task)
                if not is_mock:
                    for lk in ("canonical_tubescript", "faulty_initial_tubescript", "expected_volume_mm3", "expected_bbox_mm"):
                        run_spec.pop(lk, None)
                run_spec["commit_to_worker"] = True

                res = orch.run_closed_loop(task_spec=run_spec, n_candidates=1, sensor_dir=os.path.join(tmp_dir, tid))
                vrep = res.get("verifyReport", {})
                snap = pool.primary.rpc_call("workspace.capture_snapshot", {"detailLevel": "Compact"})
                passed = bool(res.get("passed", False))
                iters = int(res.get("iterationsUsed", 1))

                if passed and isinstance(task.get("verify_wave2_mcp"), dict):
                    ok_mcp, mcp_err = _verify_wave2_mcp_tools(pool, task["verify_wave2_mcp"])
                    if not ok_mcp:
                        mcp_tools_ok = False
                        passed = False
                        res["error"] = mcp_err

                if passed:
                    pass_cnt += 1

                cur_bbox = vrep.get("cadBBoxMm") or snap.get("globalAndScan", {}).get("worldBBoxMm", {})
                actual_vol = float(vrep.get("totalVolumeMm3", 0.0))
                if args.write_golden and passed:
                    golden_out[tid] = {"expected_volume_mm3": round(actual_vol, 4), "expected_bbox_mm": cur_bbox}

                v_iou, b_dev = (1.0, 0.0)
                if "expected_volume_mm3" in task and "expected_bbox_mm" in task:
                    v_iou, b_dev = _compute_bbox_and_vol_iou(snap, vrep, float(task["expected_volume_mm3"]), dict(task["expected_bbox_mm"]))

                committed_steps: List[Dict[str, Any]] = []
                if res.get("stagedResponse", {}).get("resolvedTransaction"):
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
                    "group": task.get("group", ""),
                    "passed": passed,
                    "iterationsUsed": iters,
                    "rewardTotal": float(vrep.get("rewardTotal", 0.0)),
                    "volumeMm3": round(actual_vol, 3),
                    "volIoU": v_iou,
                    "bboxMaxDevMm": b_dev,
                    "replayOk": replay_ok,
                    "error": res.get("error", ""),
                })
                status = "PASS" if passed else "FAIL"
                err_tail = f"  err={res.get('error')}" if res.get("error") else ""
                print(f"[{idx + 1:02d}/{len(tasks)}] {tid:<54} {status}  iters={iters}  vol={actual_vol:.1f}  replay={replay_ok}{err_tail}")
    finally:
        pool.close()

    if args.write_golden and len(golden_out) == len(tasks):
        with open(_GOLDEN_V5_PATH, "w", encoding="utf-8") as gfp:
            json.dump(golden_out, gfp, indent=2)
        print(f"Wrote {len(golden_out)} golden references -> {_GOLDEN_V5_PATH}")

    report = {
        "schemaVersion": "5.0-surface-wave2",
        "timestampUtc": datetime.now(timezone.utc).isoformat(),
        "model": args.model,
        "taskCount": len(tasks),
        "passedCount": pass_cnt,
        "passRatePct": round(100.0 * pass_cnt / max(1, len(tasks)), 2),
        "trackB1ReplayPassedCount": replay_cnt,
        "wave2McpToolsVerified": mcp_tools_ok,
        "records": records,
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
    with open(args.output, "w", encoding="utf-8") as fp:
        json.dump(report, fp, indent=2, ensure_ascii=False)

    print(f"SUMMARY: {pass_cnt}/{len(tasks)} PASS ({report['passRatePct']}%), Replay={replay_cnt}/{len(tasks)}, MCP={mcp_tools_ok}")
    ok_all = (pass_cnt == len(tasks)) and mcp_tools_ok and (not args.verify_replay or replay_cnt == len(tasks))
    return 0 if ok_all else 1


if __name__ == "__main__":
    raise SystemExit(main())
