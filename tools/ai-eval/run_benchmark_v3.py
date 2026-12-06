#!/usr/bin/env python3
"""Eval Suite v3 Runner (10 Sheet Metal + Press-Brake DFM Self-Repair Tasks + Track B1 Replay + MCP DXF/ShopPack)."""

from __future__ import annotations

import argparse
import base64
from datetime import datetime, timezone
import io
import json
import os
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
from tasks_v3_sheet_metal import _GOLDEN_V3_PATH, get_v3_sheet_metal_tasks
from tubecad_sidecar import McpWorkerPool, MockDeterministicProvider, SidecarOrchestrator, create_provider


def _verify_sheet_mcp_tools(pool: McpWorkerPool, spec: Dict[str, Any]) -> tuple[bool, str]:
    dfm = pool.primary.rpc_call("cad.sheet_dfm", {})
    bends = pool.primary.rpc_call("cad.sheet_bend_table", {"includeCsv": True})
    if not dfm.get("ok") or not bends.get("ok"):
        return False, "cad.sheet_dfm or cad.sheet_bend_table returned ok=False"
    if spec.get("check_dfm_clear") and not dfm.get("allClear", False):
        return False, f"cad.sheet_dfm reported violations: {dfm.get('violationCodes')}"
    if int(bends.get("totalBendCount", 0)) < int(spec.get("min_bends", 1)):
        return False, f"Expected >= {spec.get('min_bends')} bends, got {bends.get('totalBendCount')}"

    if spec.get("verify_dxf_and_shop_pack"):
        dxf = pool.primary.rpc_call("cad.export_sheet_dxf", {"includeDxfBase64": True})
        if not dxf.get("ok") or int(dxf.get("byteLength", 0)) < 200:
            return False, "cad.export_sheet_dxf failed or empty"
        dxf_txt = base64.b64decode(dxf.get("dxfBase64", "")).decode("utf-8", errors="replace")
        for layer in ("CUT_OUTER", "CUT_INNER", "BEND_UP", "ETCH"):
            if layer not in dxf_txt:
                return False, f"Missing expected DXF layer '{layer}'"

        pack = pool.primary.rpc_call(
            "cad.export_shop_pack", {"inMemoryZip": True, "packName": "EvalV3SheetPack", "includeZipBase64": True}
        )
        if not pack.get("ok") or int(pack.get("sheetMetalDxfCount", 0)) < 1:
            return False, f"cad.export_shop_pack missing sheetMetalDxfCount: {pack}"
        if pack.get("zipBase64"):
            zbytes = base64.b64decode(pack["zipBase64"])
            with zipfile.ZipFile(io.BytesIO(zbytes), "r") as zf:
                names = zf.namelist()
                if not any(n.endswith(".dxf") for n in names) or not any("Bend_Tables.csv" in n for n in names):
                    return False, f"Shop Pack ZIP missing sheet DXF or Bend_Tables.csv: {names}"
    return True, ""


def main() -> int:
    parser = argparse.ArgumentParser(description="TubeCAD AI Co-Pilot v3 Sheet Metal 10-Task Eval Runner")
    parser.add_argument("--model", default="mock-deterministic", help="Model/provider identifier")
    parser.add_argument("--worker", default=_default_worker_exe(), help="Path to tubecad_worker.exe")
    parser.add_argument("--output", default=os.path.join(REPO_ROOT, "debug_output", "ai_eval", "latest_eval_v3_sheet_metal_report.json"))
    parser.add_argument("--verify-replay", action="store_true", help="Verify C++ Track B1 --mode=replay-trace on every task")
    parser.add_argument("--write-golden", action="store_true", help="Write golden_references_v3_sheet_metal.json")
    args = parser.parse_args()

    if not os.path.exists(args.worker):
        print(f"ERROR: tubecad_worker.exe not found at '{args.worker}'", file=sys.stderr)
        return 2

    tasks = get_v3_sheet_metal_tasks()
    provider = create_provider(args.model)
    is_mock = isinstance(provider, MockDeterministicProvider)
    traces_dir = os.path.join(REPO_ROOT, "debug_output", "ai_eval", "golden_traces_v3_sheet_metal")
    pool = McpWorkerPool(args.worker, pool_size=2)
    orch = SidecarOrchestrator(provider=provider, worker_pool=pool, max_repair_rounds=3)

    records: List[Dict[str, Any]] = []
    golden_out: Dict[str, Any] = {}
    pass_cnt = 0
    repair_cnt = 0
    replay_cnt = 0
    mcp_tools_ok = True

    try:
        with tempfile.TemporaryDirectory(prefix="tubecad_eval_v3_sm_") as tmp_dir:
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
                repaired = bool(passed and not res.get("firstRoundPha1Passed", True) and iters >= 2)
                if task.get("expect_self_repair") and is_mock:
                    if not repaired:
                        passed = False
                        res["error"] = f"Expected Press-Brake DFM self-repair (>=2 rounds), got iters={iters}, firstRound={res.get('firstRoundPha1Passed')}"
                    else:
                        repair_cnt += 1

                if passed and isinstance(task.get("verify_sheet_mcp"), dict):
                    ok_mcp, mcp_err = _verify_sheet_mcp_tools(pool, task["verify_sheet_mcp"])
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
                    "tier": task["tier"],
                    "passed": passed,
                    "iterationsUsed": iters,
                    "selfRepaired": repaired,
                    "rewardTotal": float(vrep.get("rewardTotal", 0.0)),
                    "volumeMm3": round(actual_vol, 3),
                    "volIoU": v_iou,
                    "bboxMaxDevMm": b_dev,
                    "replayOk": replay_ok,
                    "error": res.get("error", ""),
                })
                status = "PASS" if passed else "FAIL"
                print(f"[{idx + 1:02d}/{len(tasks)}] {tid:<46} {status}  iters={iters}  reward={vrep.get('rewardTotal', 0.0):.1f}  vol={actual_vol:.1f}  replay={replay_ok}")
    finally:
        pool.close()

    if args.write_golden and len(golden_out) == len(tasks):
        with open(_GOLDEN_V3_PATH, "w", encoding="utf-8") as gfp:
            json.dump(golden_out, gfp, indent=2)
        print(f"Wrote {len(golden_out)} golden references -> {_GOLDEN_V3_PATH}")

    report = {
        "schemaVersion": "3.0-sheet-metal",
        "timestampUtc": datetime.now(timezone.utc).isoformat(),
        "model": args.model,
        "taskCount": len(tasks),
        "passedCount": pass_cnt,
        "passRatePct": round(100.0 * pass_cnt / max(1, len(tasks)), 2),
        "selfRepairPassedCount": repair_cnt,
        "trackB1ReplayPassedCount": replay_cnt,
        "sheetMcpToolsVerified": mcp_tools_ok,
        "records": records,
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
    with open(args.output, "w", encoding="utf-8") as fp:
        json.dump(report, fp, indent=2, ensure_ascii=False)

    print(f"SUMMARY: {pass_cnt}/{len(tasks)} PASS ({report['passRatePct']}%), SelfRepair={repair_cnt}/2, Replay={replay_cnt}/{len(tasks)}, MCP={mcp_tools_ok}")
    ok_all = (pass_cnt == len(tasks)) and mcp_tools_ok and (not args.verify_replay or replay_cnt == len(tasks))
    return 0 if ok_all else 1


if __name__ == "__main__":
    raise SystemExit(main())
