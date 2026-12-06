#!/usr/bin/env python3
"""Bidirectional Live Spatial Co-Pilot Bridge CLI between Antigravity & running TubeCAD.exe."""

from __future__ import annotations

import argparse
import ctypes
from datetime import datetime, timezone
import json
import os
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional
import uuid

THIS_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(THIS_DIR, "..", ".."))
sys.path.insert(0, THIS_DIR)

from tubecad_sidecar import (
    LocalNamedPipeRpcClient,
    McpWorkerPool,
    TubeScriptCompileError,
    compile_tubescript,
    evaluate_sensor_vqa_checklist,
    prompt_builder,
)


def _default_queue_dir() -> str:
    env_q = os.environ.get("TUBECAD_COPILOT_QUEUE_DIR", "").strip()
    if env_q:
        return os.path.abspath(env_q)
    return os.path.join(REPO_ROOT, "debug_output", "copilot_queue")


def _default_worker_exe() -> str:
    return os.path.join(REPO_ROOT, "out", "vscode-build", "bin", "Release", "tubecad_worker.exe")


def _atomic_write_json(path: str, payload: Dict[str, Any]) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = f"{path}.{os.getpid()}.{uuid.uuid4().hex[:6]}.tmp"
    with open(tmp, "w", encoding="utf-8") as fp:
        json.dump(payload, fp, indent=2, ensure_ascii=False)
    os.replace(tmp, path)


def discover_live_tubecad(queue_dir: str, explicit_pipe: str = "") -> Dict[str, Any]:
    candidates: List[Dict[str, Any]] = []
    if explicit_pipe:
        candidates.append({"pipeName": explicit_pipe, "source": "cli_arg"})
    else:
        manifest_path = os.path.join(queue_dir, "live_session.json")
        if os.path.exists(manifest_path):
            try:
                with open(manifest_path, "r", encoding="utf-8") as fp:
                    m = json.load(fp)
                if m.get("active") and m.get("pipeName"):
                    candidates.append({
                        "pipeName": str(m["pipeName"]),
                        "sharedMemoryName": str(m.get("sharedMemoryName", "")),
                        "pid": m.get("pid"),
                        "level": m.get("level", ""),
                        "source": "live_session.json",
                    })
            except (OSError, json.JSONDecodeError):
                pass

        if os.name == "nt":
            try:
                for entry in sorted(os.listdir(r"\\.\pipe"), reverse=True):
                    if entry.lower().startswith("tubecad-copilot-"):
                        candidates.append({"pipeName": entry, "source": "win32_pipe_scan"})
            except OSError:
                pass

    seen = set()
    for cand in candidates:
        pname = cand["pipeName"]
        if pname in seen:
            continue
        seen.add(pname)
        try:
            cli = LocalNamedPipeRpcClient(pname, timeout_s=1.5)
            try:
                pong = cli.rpc_call("ping", {})
            finally:
                cli.close()
            if pong.get("ok"):
                return {
                    "found": True,
                    "pipeName": pname,
                    "sharedMemoryName": pong.get("sharedMemoryName") or cand.get("sharedMemoryName", ""),
                    "pid": cand.get("pid"),
                    "level": cand.get("level", "L2/L3"),
                    "source": cand.get("source", ""),
                }
        except Exception:
            continue

    return {
        "found": False,
        "message": "No active TubeCAD.exe NamedPipe found. Switch TubeCAD.exe to L2 Ghost or L3 Agent (or press Ctrl+K).",
    }


def _cmd_discover(args: argparse.Namespace) -> int:
    info = discover_live_tubecad(args.queue_dir, args.pipe)
    print(json.dumps(info, indent=2, ensure_ascii=False))
    return 0 if info.get("found") else 1


def _cmd_inspect(args: argparse.Namespace) -> int:
    info = discover_live_tubecad(args.queue_dir, args.pipe)
    if not info.get("found"):
        print(json.dumps(info, ensure_ascii=False), file=sys.stderr)
        return 2

    ipc = LocalNamedPipeRpcClient(info["pipeName"])
    try:
        snap = ipc.rpc_call("workspace.capture_snapshot", {"detailLevel": args.detail})
        if args.analytic_query:
            q_obj = json.loads(args.analytic_query)
            snap["analyticObservations"] = {"live_query": ipc.rpc_call("scan.query_analytic", q_obj)}
        if args.formatted:
            print(prompt_builder.format_spatial_context({}, snap))
        else:
            print(json.dumps(snap, indent=2, ensure_ascii=False))
        return 0
    finally:
        ipc.close()


def _cmd_push(args: argparse.Namespace) -> int:
    code = args.tubescript
    if args.tubescript_file:
        with open(args.tubescript_file, "r", encoding="utf-8") as fp:
            code = fp.read()
    if not code or not code.strip():
        print("ERROR: Provide --tubescript or --tubescript-file.", file=sys.stderr)
        return 2

    info = discover_live_tubecad(args.queue_dir, args.pipe)
    if not info.get("found"):
        print(json.dumps(info, ensure_ascii=False), file=sys.stderr)
        return 2

    intent = args.intent or "Antigravity Live Proposal"
    try:
        tx = compile_tubescript(code, intent_summary=intent)
    except TubeScriptCompileError as exc:
        print(json.dumps({"passed": False, "stage": "compile", "error": str(exc)}, ensure_ascii=False), file=sys.stderr)
        return 3

    ipc = LocalNamedPipeRpcClient(info["pipeName"])
    pool: Optional[McpWorkerPool] = None
    try:
        vis_dir = args.sensor_dir or os.path.join(args.queue_dir, "latest_push_sensors")
        os.makedirs(vis_dir, exist_ok=True)
        vopts: Dict[str, Any] = {"visualOutputDir": vis_dir}

        if args.worker and os.path.exists(args.worker):
            live_snap = ipc.rpc_call("workspace.capture_snapshot", {"detailLevel": "Compact", "includeProjectJson": True})
            live_gs = live_snap.get("globalAndScan", {})
            shm_name = live_gs.get("sharedMemoryName", info.get("sharedMemoryName", ""))
            if isinstance(live_gs.get("activeCropBoxMm"), dict) and live_gs["activeCropBoxMm"]:
                vopts.setdefault("roiBoxMm", dict(live_gs["activeCropBoxMm"]))
            if isinstance(live_gs.get("activeUserSelection"), list) and live_gs["activeUserSelection"]:
                sel_handles = [
                    str(s.get("handle", "")).strip()
                    for s in live_gs["activeUserSelection"]
                    if isinstance(s, dict) and str(s.get("handle", "")).strip().upper().startswith(("B", "T"))
                ]
                if sel_handles:
                    vopts.setdefault("focusHandles", sel_handles)
            pool = McpWorkerPool(args.worker, pool_size=1, shm_scan_name=shm_name)
            if isinstance(live_snap.get("projectJson"), dict):
                pool.sync_workspace_json(live_snap["projectJson"], shm_name=shm_name)
            vrep = pool.primary.rpc_call("sandbox.verify_candidate", {"transaction": tx, "verifyOptions": vopts})
        else:
            vrep = ipc.rpc_call("sandbox.verify_candidate", {"transaction": tx, "verifyOptions": vopts})

        pha1_ok = bool(vrep.get("pha1Passed", False))
        dfm_ok = bool(vrep.get("dfmAllClear", False)) or bool(args.allow_dfm_warning)
        vqa_ok = True
        if vrep.get("orthoPngPath"):
            vqa = evaluate_sensor_vqa_checklist({"prompt": intent}, vrep.get("orthoPngPath", ""), vrep.get("hlrSvgPath", ""), vrep)
            vqa_ok = vqa.passed

        if not (pha1_ok and dfm_ok and vqa_ok):
            out = {
                "passed": False,
                "staged": False,
                "pha1Passed": pha1_ok,
                "dfmAllClear": vrep.get("dfmAllClear", False),
                "vqaPassed": vqa_ok,
                "rewardTotal": vrep.get("rewardTotal", -10.0),
                "diagnostics": vrep.get("diagnostics", []),
                "orthoPngPath": vrep.get("orthoPngPath", ""),
            }
            print(json.dumps(out, indent=2, ensure_ascii=False), file=sys.stderr)
            return 4

        stage_vopts = {k: v for k, v in vopts.items() if k != "visualOutputDir"} if pool is not None else vopts
        staged = ipc.rpc_call(
            "workspace.stage_or_commit",
            {"transaction": tx, "stageMode": "GhostPreview", "verifyOptions": stage_vopts},
        )
        result = {
            "passed": True,
            "staged": bool(staged.get("staged", False)),
            "pipeName": info["pipeName"],
            "intent": intent,
            "rewardTotal": vrep.get("rewardTotal", 0.0),
            "dfmAllClear": vrep.get("dfmAllClear", False),
            "orthoPngPath": vrep.get("orthoPngPath", ""),
            "hlrSvgPath": vrep.get("hlrSvgPath", ""),
            "stagedResponse": staged,
        }
        print(json.dumps(result, indent=2, ensure_ascii=False))
        return 0 if result["staged"] else 1
    finally:
        if pool is not None:
            pool.close()
        ipc.close()


def _is_pid_alive(pid: Any) -> bool:
    try:
        p_int = int(pid)
    except (TypeError, ValueError):
        return True
    if p_int <= 0:
        return True
    if os.name == "nt":
        PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
        STILL_ACTIVE = 259
        handle = ctypes.windll.kernel32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, p_int)
        if not handle:
            return False
        try:
            exit_code = ctypes.c_ulong(0)
            ok = ctypes.windll.kernel32.GetExitCodeProcess(handle, ctypes.byref(exit_code))
            return bool(ok and exit_code.value == STILL_ACTIVE)
        finally:
            ctypes.windll.kernel32.CloseHandle(handle)
    try:
        os.kill(p_int, 0)
        return True
    except OSError:
        return False


def _list_pending_files(queue_dir: str) -> List[str]:
    pdir = os.path.join(queue_dir, "pending")
    if not os.path.isdir(pdir):
        return []
    completed_dir = os.path.join(queue_dir, "completed")
    now_epoch = time.time()
    live_files: List[str] = []
    for fname in sorted(os.listdir(pdir)):
        if not fname.endswith(".json") or fname.endswith(".tmp"):
            continue
        full_p = os.path.join(pdir, fname)
        try:
            with open(full_p, "r", encoding="utf-8") as fp:
                d = json.load(fp)
            exp = d.get("expiresAtEpoch")
            spid = d.get("sidecarPid")
            expired = (exp is not None and float(exp) < now_epoch)
            dead_proc = (spid is not None and not _is_pid_alive(spid))
            if expired or dead_proc:
                os.makedirs(completed_dir, exist_ok=True)
                rid = str(d.get("requestId") or os.path.splitext(fname)[0])
                try:
                    os.replace(full_p, os.path.join(completed_dir, f"{rid}_stale.json"))
                except OSError:
                    pass
                continue
        except (OSError, json.JSONDecodeError):
            pass
        live_files.append(full_p)
    return live_files


def _cmd_list_pending(args: argparse.Namespace) -> int:
    items = []
    for p in _list_pending_files(args.queue_dir):
        try:
            with open(p, "r", encoding="utf-8") as fp:
                d = json.load(fp)
            items.append({
                "requestId": d.get("requestId", os.path.splitext(os.path.basename(p))[0]),
                "createdAtUtc": d.get("createdAtUtc", ""),
                "sidecarPid": d.get("sidecarPid"),
                "prompt": d.get("taskSpec", {}).get("prompt", ""),
                "hasRepairFeedback": bool(d.get("repairFeedback")),
            })
        except (OSError, json.JSONDecodeError):
            continue
    print(json.dumps({"pendingCount": len(items), "requests": items}, indent=2, ensure_ascii=False))
    return 0


def _resolve_pending_request(queue_dir: str, req_id: str, latest: bool) -> Optional[str]:
    files = _list_pending_files(queue_dir)
    if req_id:
        cand = os.path.join(queue_dir, "pending", f"{req_id}.json")
        return cand if cand in files or os.path.exists(cand) else None
    if not files:
        return None
    # Always prefer the newest active user request unless --oldest is ever needed
    _ = latest
    return files[-1]


def _cmd_show_pending(args: argparse.Namespace) -> int:
    path = _resolve_pending_request(args.queue_dir, args.request_id, args.latest)
    if not path:
        print("ERROR: No matching pending request in queue.", file=sys.stderr)
        return 1
    with open(path, "r", encoding="utf-8") as fp:
        data = json.load(fp)
    if args.prompt_only:
        print(data.get("systemPrompt", ""))
        print("\n" + "=" * 72 + "\n")
        print(data.get("userPrompt", ""))
    else:
        print(json.dumps(data, indent=2, ensure_ascii=False))
    return 0


def _cmd_respond(args: argparse.Namespace) -> int:
    code = args.tubescript
    if args.tubescript_file:
        with open(args.tubescript_file, "r", encoding="utf-8") as fp:
            code = fp.read()
    if not code or not code.strip():
        print("ERROR: Provide --tubescript or --tubescript-file.", file=sys.stderr)
        return 2

    req_id = args.request_id.strip()
    if not req_id:
        p = _resolve_pending_request(args.queue_dir, "", args.latest)
        if not p:
            print("ERROR: No pending request found to respond to.", file=sys.stderr)
            return 1
        with open(p, "r", encoding="utf-8") as fp:
            req_id = str(json.load(fp).get("requestId") or os.path.splitext(os.path.basename(p))[0])

    resp_path = os.path.join(args.queue_dir, "responses", f"{req_id}.json")
    _atomic_write_json(resp_path, {
        "requestId": req_id,
        "respondedAtUtc": datetime.now(timezone.utc).isoformat(),
        "tubescript": code,
        "rationale": args.rationale or "Synthesized by Antigravity Live Spatial Co-Pilot",
    })
    print(json.dumps({"responded": True, "requestId": req_id, "responsePath": resp_path}, ensure_ascii=False))
    return 0


def _resolve_live_pipe(args: argparse.Namespace) -> str:
    info = discover_live_tubecad(args.queue_dir, args.pipe)
    if not info.get("found"):
        print(json.dumps(info, ensure_ascii=False), file=sys.stderr)
        sys.exit(2)
    return str(info["pipeName"])


def _parse_measure_arg(raw: str) -> Any:
    s = (raw or "").strip()
    if s.startswith("[") and s.endswith("]"):
        try:
            return json.loads(s)
        except json.JSONDecodeError:
            return s
    return s


def _cmd_measure(args: argparse.Namespace) -> int:
    pipe = _resolve_live_pipe(args)
    ipc = LocalNamedPipeRpcClient(pipe)
    try:
        params: Dict[str, Any] = {"entityA": _parse_measure_arg(args.entity_a), "distanceMode": args.distance_mode}
        if args.entity_b:
            params["entityB"] = _parse_measure_arg(args.entity_b)
        res = ipc.rpc_call("cad.measure", params)
        print(json.dumps(res, indent=2, ensure_ascii=False))
        return 0 if res.get("valid") else 1
    finally:
        ipc.close()


def _cmd_cut_list(args: argparse.Namespace) -> int:
    pipe = _resolve_live_pipe(args)
    ipc = LocalNamedPipeRpcClient(pipe)
    try:
        res = ipc.rpc_call("cad.cut_list_bom", {"densityGCm3": float(args.density), "includeCsv": bool(args.include_csv)})
        print(json.dumps(res, indent=2, ensure_ascii=False))
        return 0
    finally:
        ipc.close()


def _cmd_shop_pack(args: argparse.Namespace) -> int:
    pipe = _resolve_live_pipe(args)
    ipc = LocalNamedPipeRpcClient(pipe)
    try:
        params: Dict[str, Any] = {
            "packName": args.pack_name,
            "densityGCm3": float(args.density),
            "inMemoryZip": bool(args.in_memory),
            "includeZipBase64": bool(args.include_base64),
        }
        if args.output_dir:
            params["outputDir"] = args.output_dir
            params["inMemoryZip"] = False
        if args.zip_path:
            params["zipOutputPath"] = args.zip_path
            params["inMemoryZip"] = False
        res = ipc.rpc_call("cad.export_shop_pack", params)
        print(json.dumps(res, indent=2, ensure_ascii=False))
        return 0 if res.get("ok") else 1
    finally:
        ipc.close()


def main() -> int:
    parser = argparse.ArgumentParser(description="Antigravity <-> TubeCAD.exe Live Spatial Co-Pilot Bridge CLI")
    sub = parser.add_subparsers(dest="cmd", required=True)

    def add_common(p: argparse.ArgumentParser) -> None:
        p.add_argument("--queue-dir", default=_default_queue_dir(), help="Queue folder (default: debug_output/copilot_queue)")
        p.add_argument("--pipe", default="", help="Explicit NamedPipe name (auto-discovered if omitted)")

    p_disc = sub.add_parser("discover", help="Discover active TubeCAD.exe NamedPipe & SharedMemory")
    add_common(p_disc)

    p_insp = sub.add_parser("inspect", help="Capture live CadContextSnapshot from running TubeCAD.exe")
    add_common(p_insp)
    p_insp.add_argument("--detail", default="Standard", choices=["Compact", "Standard", "Full"])
    p_insp.add_argument("--analytic-query", default="", help="Optional JSON scan.query_analytic payload")
    p_insp.add_argument("--formatted", action="store_true", help="Print LLM-formatted spatial context")

    p_push = sub.add_parser("push", help="Verify TubeScript in C++ VerifierLoop and stage Ghost Preview in TubeCAD.exe")
    add_common(p_push)
    p_push.add_argument("--worker", default=_default_worker_exe(), help="Path to tubecad_worker.exe")
    p_push.add_argument("--tubescript", default="", help="Inline TubeScript code")
    p_push.add_argument("--tubescript-file", default="", help="Path to .tubescript.py file")
    p_push.add_argument("--intent", default="", help="Short summary shown on Ghost Preview banner")
    p_push.add_argument("--sensor-dir", default="", help="Directory for 2x2 Ortho PNG & TKHLR SVG")
    p_push.add_argument("--allow-dfm-warning", action="store_true", help="Allow staging when pha1Passed=True with minor DFM warnings")

    p_list = sub.add_parser("list-pending", help="List Ctrl+K requests queued for Antigravity")
    add_common(p_list)

    p_show = sub.add_parser("show-pending", help="Display pending Ctrl+K request and spatial context")
    add_common(p_show)
    p_show.add_argument("--request-id", default="", help="Specific requestId")
    p_show.add_argument("--latest", action="store_true", help="Select newest pending request")
    p_show.add_argument("--prompt-only", action="store_true", help="Print formatted system+user prompt")

    p_resp = sub.add_parser("respond", help="Fulfill a pending Ctrl+K request with TubeScript")
    add_common(p_resp)
    p_resp.add_argument("--request-id", default="", help="Specific requestId")
    p_resp.add_argument("--latest", action="store_true", help="Fulfill newest pending request")
    p_resp.add_argument("--tubescript", default="", help="Inline TubeScript code")
    p_resp.add_argument("--tubescript-file", default="", help="Path to .tubescript.py file")
    p_resp.add_argument("--rationale", default="", help="Short design rationale")

    p_meas = sub.add_parser("measure", help="Call cad.measure on live TubeCAD.exe")
    add_common(p_meas)
    p_meas.add_argument("--entity-a", required=True, help="Handle (B1, B1.F2, T1, STL) or JSON point [x,y,z]")
    p_meas.add_argument("--entity-b", default="", help="Optional second handle or JSON point")
    p_meas.add_argument("--distance-mode", default="MinClearance", choices=["MinClearance", "CenterToCenter", "MaxExtent"])

    p_bom = sub.add_parser("cut-list", help="Call cad.cut_list_bom on live TubeCAD.exe")
    add_common(p_bom)
    p_bom.add_argument("--density", type=float, default=7.85, help="Material density g/cm^3")
    p_bom.add_argument("--include-csv", action="store_true", help="Include CutList_BOM.csv & YBC_Tables.csv")

    p_sp = sub.add_parser("shop-pack", help="Call cad.export_shop_pack on live TubeCAD.exe")
    add_common(p_sp)
    p_sp.add_argument("--pack-name", default="TubeCAD_ShopPack", help="Shop pack archive name")
    p_sp.add_argument("--output-dir", default="", help="Target output folder on disk")
    p_sp.add_argument("--zip-path", default="", help="Target standalone .zip file path on disk")
    p_sp.add_argument("--density", type=float, default=7.85, help="Material density g/cm^3")
    p_sp.add_argument("--in-memory", action="store_true", help="Export purely in RAM")
    p_sp.add_argument("--include-base64", action="store_true", help="Include zipBase64 in JSON output")

    args = parser.parse_args()
    dispatch = {
        "discover": _cmd_discover,
        "inspect": _cmd_inspect,
        "push": _cmd_push,
        "list-pending": _cmd_list_pending,
        "show-pending": _cmd_show_pending,
        "respond": _cmd_respond,
        "measure": _cmd_measure,
        "cut-list": _cmd_cut_list,
        "shop-pack": _cmd_shop_pack,
    }
    return dispatch[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
