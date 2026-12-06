#!/usr/bin/env python3
"""CLI entrypoint for tubecad-ai-sidecar (compile-tubescript | self-repair-test | copilot-query)."""

from __future__ import annotations

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from tubecad_sidecar import (
    LocalNamedPipeRpcClient,
    McpWorkerPool,
    SidecarOrchestrator,
    TubeScriptCompileError,
    compile_tubescript,
    create_provider,
)


def _run_compile_mode(args: argparse.Namespace) -> int:
    if not args.input or not os.path.exists(args.input):
        print("ERROR: --input TubeScript file is required.", file=sys.stderr)
        return 2
    with open(args.input, "r", encoding="utf-8") as fp:
        src = fp.read()
    try:
        tx = compile_tubescript(src, intent_summary=args.intent or "TubeScript Macro")
    except TubeScriptCompileError as exc:
        print(str(exc), file=sys.stderr)
        return 3
    encoded = json.dumps(tx, indent=2, ensure_ascii=False)
    if args.output:
        os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
        with open(args.output, "w", encoding="utf-8") as fp:
            fp.write(encoded)
    else:
        print(encoded)
    return 0


def _run_self_repair_test(args: argparse.Namespace) -> int:
    if not args.worker or not os.path.exists(args.worker):
        print("ERROR: --worker path to tubecad_worker.exe is required.", file=sys.stderr)
        return 2

    pool = McpWorkerPool(args.worker, pool_size=2)
    try:
        provider = create_provider("mock-deterministic")
        orch = SidecarOrchestrator(provider=provider, worker_pool=pool, max_repair_rounds=3)

        # Round 1 deliberately has BOTH a Min-Clamp violation (-90 mm leg < 110 CLR + 75 clamp)
        # AND an OuterDiameter laser notch gouging the inner wall!
        faulty_script = (
            "t1 = ws.bent_tube(pi_points=[(-90.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 280.0, 0.0)],\n"
            "                  od=48.3, wall=3.0, clr=110.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
            "t2 = ws.cut_weld_tube(start=(-140.0, 0.0, 0.0), end=(-140.0, 200.0, 0.0),\n"
            "                      od=38.0, wall=2.5, role='CrossBar', name='Brace')\n"
            "ws.notch(branch=t2, header=t1, mode='OuterDiameter', weld_gap=0.0)\n"
        )
        res = orch.run_closed_loop(
            task_spec={
                "title": "Self-Repair Roll Cage Laser ID Notch",
                "prompt": "Build bent hoop + 90 deg brace with 4-axis Laser ID notch and valid min clamp.",
                "faulty_initial_tubescript": faulty_script,
            },
            n_candidates=2,
        )
        report = {
            "initialFailedAsExpected": not res["firstRoundPha1Passed"],
            "finalPassed": res["passed"],
            "iterationsUsed": res["iterationsUsed"],
            "vqaPassed": res["vqaPassed"],
            "bestRewardTotal": res["bestRewardTotal"],
            "history": res["history"],
        }
        out_txt = json.dumps(report, indent=2)
        if args.output:
            os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
            with open(args.output, "w", encoding="utf-8") as fp:
                fp.write(out_txt)
        else:
            print(out_txt)
        return 0 if (report["initialFailedAsExpected"] and report["finalPassed"]) else 1
    finally:
        pool.close()


def _run_copilot_query(args: argparse.Namespace) -> int:
    provider = create_provider(args.model)
    ipc = LocalNamedPipeRpcClient(args.pipe) if args.pipe else None
    pool = McpWorkerPool(args.worker, pool_size=2, shm_scan_name=args.shm_scan or "") if args.worker else None
    try:
        inherited_selection = []
        inherited_roi = None
        inherited_measure = None
        if ipc is not None and pool is not None:
            live_snap = ipc.rpc_call("workspace.capture_snapshot", {"detailLevel": "Compact", "includeProjectJson": True})
            proj_json = live_snap.get("projectJson")
            live_gs = live_snap.get("globalAndScan", {})
            live_shm = live_gs.get("sharedMemoryName", args.shm_scan or "")
            if isinstance(live_gs.get("activeUserSelection"), list) and live_gs["activeUserSelection"]:
                inherited_selection = list(live_gs["activeUserSelection"])
            if isinstance(live_gs.get("activeCropBoxMm"), dict) and live_gs["activeCropBoxMm"]:
                inherited_roi = dict(live_gs["activeCropBoxMm"])
            if isinstance(live_gs.get("lastMeasureResult"), dict) and live_gs["lastMeasureResult"]:
                inherited_measure = dict(live_gs["lastMeasureResult"])
            if isinstance(proj_json, dict):
                pool.sync_workspace_json(proj_json, shm_name=live_shm)

        orch = SidecarOrchestrator(provider=provider, worker_pool=pool, ipc_client=ipc, max_repair_rounds=3)
        task_spec: Dict[str, Any] = {
            "title": args.intent or args.prompt,
            "prompt": args.prompt,
            "detail_level": "Full",
        }
        if inherited_selection:
            task_spec["active_user_selection"] = inherited_selection
        if inherited_roi:
            task_spec["roi_box_mm"] = inherited_roi
        if inherited_measure:
            task_spec["last_measure_result"] = inherited_measure
        if args.focus_handles:
            task_spec["focus_handles"] = [h.strip() for h in args.focus_handles.split(",") if h.strip()]
        n_cand = 1 if args.model.lower().startswith(("mock", "antigravity")) else 2
        res = orch.run_closed_loop(task_spec=task_spec, n_candidates=n_cand, stage_on_ipc=False)
        if ipc is not None and res.get("passed") and res.get("transaction"):
            staged = ipc.rpc_call(
                "workspace.stage_or_commit",
                {"transaction": res["transaction"], "stageMode": "GhostPreview"},
            )
            res["stagedResponse"] = staged
        out_txt = json.dumps(res, indent=2, ensure_ascii=False)
        if args.output:
            os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
            with open(args.output, "w", encoding="utf-8") as fp:
                fp.write(out_txt)
        else:
            print(out_txt)
        return 0 if res.get("passed") else 1
    finally:
        if pool is not None:
            pool.close()
        if ipc is not None:
            ipc.close()


def main() -> int:
    parser = argparse.ArgumentParser(description="TubeCAD Dual-Native AI Sidecar CLI")
    parser.add_argument("--mode", required=True, choices=["compile-tubescript", "self-repair-test", "copilot-query"])
    parser.add_argument("--input", default="", help="Input .tubescript.py path")
    parser.add_argument("--output", default="", help="Output JSON path")
    parser.add_argument("--worker", default="", help="Path to tubecad_worker.exe")
    parser.add_argument("--pipe", default="", help="NamedPipe server name of live TubeCAD.exe")
    parser.add_argument("--shm-scan", default="", help="Optional Read-Only SharedMemory scan name")
    parser.add_argument("--model", default="mock-deterministic", help="Provider/model spec")
    parser.add_argument("--prompt", default="", help="Natural language goal for copilot-query")
    parser.add_argument("--intent", default="", help="Intent summary")
    parser.add_argument("--focus-handles", default="", help="Comma-separated focus handles (e.g. B1.F1,B1.E5)")
    args = parser.parse_args()

    if args.mode == "compile-tubescript":
        return _run_compile_mode(args)
    if args.mode == "self-repair-test":
        return _run_self_repair_test(args)
    if args.mode == "copilot-query":
        return _run_copilot_query(args)
    return 1


if __name__ == "__main__":
    sys.exit(main())
