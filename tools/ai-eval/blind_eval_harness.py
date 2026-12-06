#!/usr/bin/env python3
"""Checkpointed Zero-Leakage Track B2 Evaluation Harness for Antigravity Subagents / Live Models."""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import json
import os
import re
import statistics
import sys
import time
from typing import Any, Dict, List, Optional
import uuid

THIS_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(THIS_DIR, "..", ".."))
SIDECAR_ROOT = os.path.join(REPO_ROOT, "tools", "tubecad-ai-sidecar")
sys.path.insert(0, THIS_DIR)
sys.path.insert(0, SIDECAR_ROOT)

from run_benchmark import _compute_bbox_and_vol_iou, _default_worker_exe, _verify_trace_replay, _write_trace_jsonl
from scan_fixture_gen import ensure_eval_scan_fixture
from tasks_l1_l2 import get_l1_tasks, get_l2_tasks
from tasks_l3_l4 import get_l3_tasks, get_l4_tasks
from tubecad_sidecar import (
    McpWorkerPool,
    TubeScriptCompileError,
    compile_tubescript,
    evaluate_sensor_vqa_checklist,
    make_worker_crash_verify_report,
    prompt_builder,
)


def _atomic_save(path: str, data: Dict[str, Any]) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = f"{path}.{os.getpid()}.{uuid.uuid4().hex[:6]}.tmp"
    with open(tmp, "w", encoding="utf-8") as fp:
        json.dump(data, fp, indent=2, ensure_ascii=False)
    os.replace(tmp, path)


def _extract_code(text: str) -> str:
    m = re.search(r"```[a-zA-Z0-9_-]*[ \t]*\r?\n(.*?)```", text, re.DOTALL)
    return m.group(1).strip() if m else text.strip()


def _load_catalog(scan_fixture: str, tier: str = "ALL", task_ids_csv: str = "") -> Dict[str, Dict[str, Any]]:
    tasks: List[Dict[str, Any]] = []
    if tier in ("ALL", "L1"):
        tasks.extend(get_l1_tasks())
    if tier in ("ALL", "L2"):
        tasks.extend(get_l2_tasks(scan_fixture))
    if tier in ("ALL", "L3"):
        tasks.extend(get_l3_tasks())
    if tier in ("ALL", "L4"):
        tasks.extend(get_l4_tasks(scan_fixture))
    wanted = {x.strip() for x in task_ids_csv.split(",") if x.strip()}
    if wanted:
        tasks = [t for t in tasks if t["id"] in wanted]
    return {t["id"]: t for t in tasks}


def _num_agent_steps(task: Dict[str, Any]) -> int:
    synths = task.get("mock_step_synthesizers")
    return max(1, int(task.get("num_agent_steps", len(synths) if isinstance(synths, list) and synths else 1)))


def _safe_verify_candidate(worker: Any, params: Dict[str, Any]) -> Dict[str, Any]:
    try:
        return worker.rpc_call("sandbox.verify_candidate", params)
    except (EOFError, BrokenPipeError, OSError, ValueError, TimeoutError) as exc:
        rc = worker.respawn() if hasattr(worker, "respawn") else None
        return make_worker_crash_verify_report(f"{type(exc).__name__}: {exc}", exit_code=rc)


def _setup_worker_for_task_state(worker: Any, task: Dict[str, Any], tstate: Dict[str, Any]) -> None:
    load_args: Dict[str, Any] = {}
    if task.get("stl_file_path"):
        load_args["stlFilePath"] = task["stl_file_path"]
    worker.rpc_call("workspace.load", load_args)

    vopts = dict(task.get("verify_options", {}))
    if task.get("setup_tubescript") and not tstate.get("setupCommitted"):
        setup_tx = compile_tubescript(str(task["setup_tubescript"]), f"{task['title']} [Setup]")
        resp = worker.rpc_call("workspace.stage_or_commit", {"transaction": setup_tx, "stageMode": "CommitUndoable", "verifyOptions": vopts})
        res_tx = resp.get("resolvedTransaction", setup_tx)
        tstate["setupTx"] = res_tx
        tstate["setupTxRecord"] = {
            "transaction": res_tx,
            "stateHashBefore": resp.get("stateHashBefore", ""),
            "stateHashAfter": resp.get("stateHashAfter", ""),
        }
        tstate["setupCommitted"] = True
    elif tstate.get("setupTx"):
        resp = worker.rpc_call("workspace.stage_or_commit", {"transaction": tstate["setupTx"], "stageMode": "CommitUndoable", "verifyOptions": vopts})
        if not tstate.get("setupTxRecord"):
            tstate["setupTxRecord"] = {
                "transaction": tstate["setupTx"],
                "stateHashBefore": resp.get("stateHashBefore", ""),
                "stateHashAfter": resp.get("stateHashAfter", ""),
            }

    for step_rec in tstate.get("agentCommittedSteps", []):
        worker.rpc_call("workspace.stage_or_commit", {"transaction": step_rec["transaction"], "stageMode": "CommitUndoable", "verifyOptions": vopts})


def _load_or_init_state(state_path: str, catalog: Dict[str, Dict[str, Any]], explicit_filter: bool = False) -> Dict[str, Any]:
    if os.path.exists(state_path):
        with open(state_path, "r", encoding="utf-8") as fp:
            state = json.load(fp)
        if not explicit_filter and isinstance(state.get("selectedTaskIds"), list) and state["selectedTaskIds"]:
            keep = set(state["selectedTaskIds"])
            for k in list(catalog.keys()):
                if k not in keep:
                    catalog.pop(k, None)
    else:
        state = {
            "schemaVersion": "tubecad.blind_eval_state.v1",
            "createdAtUtc": datetime.now(timezone.utc).isoformat(),
            "selectedTaskIds": list(catalog.keys()),
            "tasks": {},
        }
    for tid, task in catalog.items():
        if tid not in state["tasks"]:
            state["tasks"][tid] = {
                "id": tid,
                "tier": task["tier"],
                "status": "pending_gen",
                "numSteps": _num_agent_steps(task),
                "currentStep": 0,
                "currentRound": 1,
                "maxRoundsUsed": 1,
                "syntaxPassAt1": None,
                "firstRoundPha1Passed": True,
                "setupCommitted": False,
                "setupTx": None,
                "agentCommittedSteps": [],
                "coeditTx": None,
                "repairFeedback": None,
                "lastSnapshot": None,
                "verifyReport": {},
                "vqaPassed": False,
                "vqaQuestions": [],
                "tokensUsed": 0,
                "latencyMs": 0.0,
                "history": [],
            }
    return state


def _cmd_prepare(args: argparse.Namespace) -> int:
    eval_base = os.path.join(REPO_ROOT, "debug_output", "ai_eval")
    scan_fixture = ensure_eval_scan_fixture(os.path.join(eval_base, "fixtures", "eval_scan_fixture.stl"))
    catalog = _load_catalog(scan_fixture, args.tier, args.task_ids)
    if args.reset_pending and os.path.exists(args.state):
        _atomic_save(args.state, {
            "schemaVersion": "tubecad.blind_eval_state.v1",
            "createdAtUtc": datetime.now(timezone.utc).isoformat(),
            "selectedTaskIds": list(catalog.keys()),
            "tasks": {},
        })
    state = _load_or_init_state(args.state, catalog, explicit_filter=bool(args.task_ids or args.tier != "ALL"))
    os.makedirs(args.out_dir, exist_ok=True)

    pool = McpWorkerPool(args.worker, pool_size=1)
    pending_items: List[Dict[str, Any]] = []
    try:
        w = pool.primary
        for tid, task in catalog.items():
            tstate = state["tasks"][tid]
            if tstate["status"] != "pending_gen":
                continue

            _setup_worker_for_task_state(w, task, tstate)
            analytic_obs: Dict[str, Any] = {}
            for qk, qp in task.get("analytic_queries", {}).items():
                analytic_obs[qk] = w.rpc_call("scan.query_analytic", qp)

            detail = "Full" if (task.get("setup_tubescript") or tstate["numSteps"] > 1) else task.get("detail_level", "Standard")
            snap_params: Dict[str, Any] = {"detailLevel": detail}
            if task.get("roi_box_mm"):
                snap_params["roiBoxMm"] = task["roi_box_mm"]
            if task.get("focus_handles"):
                snap_params["focusHandles"] = task["focus_handles"]
            snap = w.rpc_call("workspace.capture_snapshot", snap_params)
            grid_hits = prompt_builder.probe_scan_height_grid(w.rpc_call, snap, roi_box_mm=task.get("roi_box_mm"))
            if grid_hits:
                analytic_obs["autoScanElevationGrid"] = grid_hits
            snap["analyticObservations"] = analytic_obs
            tstate["lastSnapshot"] = snap

            step_spec = dict(task)
            step_idx = int(tstate["currentStep"])
            if tstate["numSteps"] > 1 or task.get("setup_tubescript"):
                step_spec["current_step_index"] = step_idx
            step_prompts = task.get("step_prompts", [])
            if isinstance(step_prompts, list) and step_idx < len(step_prompts):
                step_spec["prompt"] = step_prompts[step_idx]

            clean_spec = prompt_builder.sanitize_task_spec_for_llm(step_spec)
            prompt_builder.assert_zero_ground_truth_leakage(clean_spec)
            u_prompt = prompt_builder.build_user_prompt(
                clean_spec, snap, repair_feedback=tstate.get("repairFeedback"), include_exemplars=True, include_footer=False
            )
            tstate["lastPromptChars"] = len(u_prompt)
            tstate["preparedCursor"] = [step_idx, int(tstate["currentRound"])]
            _atomic_save(args.state, state)

            pending_items.append({
                "id": tid,
                "tier": task["tier"],
                "step": step_idx,
                "round": tstate["currentRound"],
                "userPrompt": u_prompt,
            })
    finally:
        pool.close()

    batch_size = max(1, int(args.batch_size))
    batch_files: List[str] = []
    sys_prompt = prompt_builder.build_system_prompt(batch_json_mode=True)
    for b_idx in range(0, len(pending_items), batch_size):
        chunk = pending_items[b_idx:b_idx + batch_size]
        b_path = os.path.join(args.out_dir, f"blind_gen_batch_{b_idx // batch_size + 1:02d}.md")
        lines = [
            "# Blind TubeCAD Evaluation Batch (Zero Ground-Truth Access)",
            "Read the TubeScript System Specification below, then solve EACH task independently.",
            "Return ONLY a single JSON object mapping each exact `task_id` to its raw `TubeScript` Python code string:",
            '```json\n{"TASK_ID_1": "with ws.sketch(...) as sk:\\n    ...", "TASK_ID_2": "..."}\n```',
            "## System Specification",
            sys_prompt,
            "---",
        ]
        for item in chunk:
            lines.append(f"## TASK `{item['id']}` (Round {item['round']}, Step {item['step'] + 1})")
            lines.append(item["userPrompt"])
            lines.append("\n---\n")
        with open(b_path, "w", encoding="utf-8") as fp:
            fp.write("\n\n".join(lines))
        batch_files.append(b_path)

    print(json.dumps({
        "pendingPromptCount": len(pending_items),
        "taskIds": [it["id"] for it in pending_items],
        "batchFiles": batch_files,
        "statePath": os.path.abspath(args.state),
    }, indent=2, ensure_ascii=False))
    return 0


def _parse_first_json_dict(raw_txt: str) -> Optional[Dict[str, Any]]:
    try:
        direct = json.loads(raw_txt)
        if isinstance(direct, dict):
            return direct
    except json.JSONDecodeError:
        pass
    decoder = json.JSONDecoder()
    pos = 0
    while True:
        brace = raw_txt.find("{", pos)
        if brace < 0:
            return None
        try:
            obj, _ = decoder.raw_decode(raw_txt, brace)
            if isinstance(obj, dict):
                return obj
        except json.JSONDecodeError:
            pass
        pos = brace + 1


def _load_responses_map(resp_arg: str) -> Dict[str, Any]:
    merged: Dict[str, Any] = {}
    paths = [resp_arg]
    if os.path.isdir(resp_arg):
        paths = sorted(
            os.path.join(resp_arg, f)
            for f in os.listdir(resp_arg)
            if f.endswith((".json", ".txt", ".md")) and not f.endswith(".tmp")
        )
    for p in paths:
        with open(p, "r", encoding="utf-8") as fp:
            raw_txt = fp.read().strip()
        data = _parse_first_json_dict(raw_txt)
        if data is None:
            raise ValueError(f"Failed to parse JSON object from response file '{p}'.")
        merged.update(data)
    return merged


def _cmd_ingest_candidates(args: argparse.Namespace) -> int:
    eval_base = os.path.join(REPO_ROOT, "debug_output", "ai_eval")
    scan_fixture = ensure_eval_scan_fixture(os.path.join(eval_base, "fixtures", "eval_scan_fixture.stl"))
    catalog = _load_catalog(scan_fixture, "ALL", "")
    state = _load_or_init_state(args.state, {})
    responses = _load_responses_map(args.responses)
    sensors_root = os.path.join(os.path.dirname(os.path.abspath(args.state)), "sensors")
    os.makedirs(sensors_root, exist_ok=True)

    pool = McpWorkerPool(args.worker, pool_size=1)
    counts = {"readyForVqa": 0, "nextStep": 0, "needsRepair": 0, "failedExhausted": 0}
    try:
        w = pool.primary
        for tid, raw_entry in responses.items():
            if tid not in state["tasks"] or tid not in catalog:
                continue
            tstate = state["tasks"][tid]
            if tstate["status"] != "pending_gen":
                continue

            task = catalog[tid]
            t0 = time.perf_counter()
            if isinstance(raw_entry, dict):
                raw_code = _extract_code(str(raw_entry.get("tubescript", raw_entry.get("code", ""))))
                ext_lat = float(raw_entry.get("latencyMs", 0.0))
            else:
                raw_code = _extract_code(str(raw_entry))
                ext_lat = 0.0

            cur_round = int(tstate["currentRound"])
            cur_step = int(tstate["currentStep"])
            prep_cur = tstate.get("preparedCursor")
            if isinstance(prep_cur, list) and len(prep_cur) == 2:
                if [cur_step, cur_round] != [int(prep_cur[0]), int(prep_cur[1])]:
                    continue
            elif tstate.get("history"):
                prev_failed = str((tstate.get("repairFeedback") or {}).get("failedTubeScript", "")).strip()
                prev_committed = (
                    str(tstate["agentCommittedSteps"][-1].get("rawTubeScript", "")).strip()
                    if tstate.get("agentCommittedSteps")
                    else ""
                )
                if raw_code == prev_failed or (prev_committed and raw_code == prev_committed):
                    continue
            tstate["maxRoundsUsed"] = max(int(tstate.get("maxRoundsUsed", 1)), cur_round)
            prompt_chars = int(tstate.get("lastPromptChars", 2400))
            tstate["tokensUsed"] = int(tstate.get("tokensUsed", 0)) + max(1, (prompt_chars + len(prompt_builder.TUBESCRIPT_SYSTEM_PROMPT)) // 4) + max(1, len(raw_code) // 4)

            vopts = dict(task.get("verify_options", {}))
            if task.get("roi_box_mm"):
                vopts["roiBoxMm"] = task["roi_box_mm"]
            if task.get("focus_handles"):
                vopts["focusHandles"] = task["focus_handles"]

            try:
                tx = compile_tubescript(raw_code, intent_summary=f"{task['title']} [Step {cur_step + 1}]")
                if cur_round == 1 and tstate["syntaxPassAt1"] is None:
                    tstate["syntaxPassAt1"] = True
            except TubeScriptCompileError as exc:
                if cur_round == 1:
                    tstate["syntaxPassAt1"] = False
                tstate["firstRoundPha1Passed"] = False
                tstate["history"].append({"step": cur_step, "round": cur_round, "compiled": False, "error": str(exc)})
                tstate["latencyMs"] = round(float(tstate["latencyMs"]) + ext_lat + (time.perf_counter() - t0) * 1000.0, 2)
                if cur_round < 3:
                    tstate["currentRound"] = cur_round + 1
                    tstate["repairFeedback"] = {
                        "pha1Passed": False,
                        "failedTubeScript": raw_code,
                        "diagnostics": [{"severity": "ERROR", "code": "ERR_TUBESCRIPT_COMPILE", "message": str(exc)}],
                    }
                    counts["needsRepair"] += 1
                else:
                    tstate["status"] = "failed"
                    counts["failedExhausted"] += 1
                _atomic_save(args.state, state)
                continue

            _setup_worker_for_task_state(w, task, tstate)
            is_last_step = (cur_step + 1 >= int(tstate["numSteps"]))
            cand_vopts = dict(vopts)
            vis_dir = os.path.join(sensors_root, tid, f"s{cur_step}_r{cur_round}")
            if is_last_step and not task.get("post_coedit_resize"):
                cand_vopts["visualOutputDir"] = vis_dir

            vrep = _safe_verify_candidate(w, {"transaction": tx, "verifyOptions": cand_vopts})
            tstate["history"].append({
                "step": cur_step,
                "round": cur_round,
                "compiled": True,
                "pha1Passed": bool(vrep.get("pha1Passed", False)),
                "rewardTotal": vrep.get("rewardTotal", -10.0),
            })

            if not vrep.get("pha1Passed", False):
                if cur_round == 1:
                    tstate["firstRoundPha1Passed"] = False
                tstate["verifyReport"] = vrep
                tstate["latencyMs"] = round(float(tstate["latencyMs"]) + ext_lat + (time.perf_counter() - t0) * 1000.0, 2)
                if cur_round < 3:
                    tstate["currentRound"] = cur_round + 1
                    fb = dict(vrep)
                    fb["failedTubeScript"] = raw_code
                    tstate["repairFeedback"] = fb
                    counts["needsRepair"] += 1
                else:
                    tstate["status"] = "failed"
                    counts["failedExhausted"] += 1
                _atomic_save(args.state, state)
                continue

            # Candidate passed Phase 1 on this step -> Commit step (already verified on line 380; skip redundant re-verify)
            c_resp = w.rpc_call("workspace.stage_or_commit", {"transaction": tx, "stageMode": "CommitUndoable", "verifyOptions": vopts, "skipVerify": True})
            tstate["agentCommittedSteps"].append({
                "transaction": c_resp.get("resolvedTransaction", tx),
                "rawTubeScript": raw_code,
                "stateHashBefore": c_resp.get("stateHashBefore", ""),
                "stateHashAfter": c_resp.get("stateHashAfter", ""),
            })

            if not is_last_step:
                tstate["currentStep"] = cur_step + 1
                tstate["currentRound"] = 1
                tstate["repairFeedback"] = None
                tstate["latencyMs"] = round(float(tstate["latencyMs"]) + ext_lat + (time.perf_counter() - t0) * 1000.0, 2)
                counts["nextStep"] += 1
                _atomic_save(args.state, state)
                continue

            # Final step reached: apply optional upstream human co-edit resize (TopoRef v2 survival gate!)
            if isinstance(task.get("post_coedit_resize"), dict):
                co_spec = task["post_coedit_resize"]
                cur_snap = w.rpc_call("workspace.capture_snapshot", {"detailLevel": "Standard"})
                base_fid = 1
                for node in cur_snap.get("parametricDag", {}).get("nodes", []):
                    if str(node.get("type", "")).startswith("solid."):
                        base_fid = int(node["id"])
                        break
                co_tx = {
                    "schemaVersion": 1,
                    "actor": "UserCard",
                    "intentSummary": str(co_spec.get("summary", "Human Upstream Co-Edit Resize")),
                    "ops": [{
                        "op": "UpdateFeatureParamsOp",
                        "featureId": base_fid,
                        "beforeParams": {},
                        "afterParams": dict(co_spec["after_params"]),
                    }],
                }
                co_resp = w.rpc_call("workspace.stage_or_commit", {"transaction": co_tx, "stageMode": "CommitUndoable", "verifyOptions": vopts, "skipVerify": True})
                res_co_tx = co_resp.get("resolvedTransaction", co_tx)
                tstate["coeditTx"] = res_co_tx
                tstate["coeditTxRecord"] = {
                    "transaction": res_co_tx,
                    "stateHashBefore": co_resp.get("stateHashBefore", ""),
                    "stateHashAfter": co_resp.get("stateHashAfter", ""),
                }
                final_vopts = dict(vopts)
                final_vopts["visualOutputDir"] = vis_dir
                vrep = _safe_verify_candidate(w, {"verifyOptions": final_vopts})
                if not vrep.get("pha1Passed", False):
                    if cur_round == 1:
                        tstate["firstRoundPha1Passed"] = False
                    tstate["agentCommittedSteps"].pop()
                    tstate["coeditTx"] = None
                    tstate["coeditTxRecord"] = None
                    tstate["verifyReport"] = vrep
                    tstate["latencyMs"] = round(float(tstate["latencyMs"]) + ext_lat + (time.perf_counter() - t0) * 1000.0, 2)
                    if cur_round < 3:
                        tstate["currentRound"] = cur_round + 1
                        fb = dict(vrep)
                        fb["failedTubeScript"] = raw_code
                        tstate["repairFeedback"] = fb
                        counts["needsRepair"] += 1
                    else:
                        tstate["status"] = "failed"
                        counts["failedExhausted"] += 1
                    _atomic_save(args.state, state)
                    continue
            elif not vrep.get("orthoPngPath"):
                final_vopts = dict(vopts)
                final_vopts["visualOutputDir"] = vis_dir
                vrep = _safe_verify_candidate(w, {"verifyOptions": final_vopts})
                if not vrep.get("pha1Passed", False):
                    if cur_round == 1:
                        tstate["firstRoundPha1Passed"] = False
                    tstate["agentCommittedSteps"].pop()
                    tstate["verifyReport"] = vrep
                    tstate["latencyMs"] = round(float(tstate["latencyMs"]) + ext_lat + (time.perf_counter() - t0) * 1000.0, 2)
                    if cur_round < 3:
                        tstate["currentRound"] = cur_round + 1
                        fb = dict(vrep)
                        fb["failedTubeScript"] = raw_code
                        tstate["repairFeedback"] = fb
                        counts["needsRepair"] += 1
                    else:
                        tstate["status"] = "failed"
                        counts["failedExhausted"] += 1
                    _atomic_save(args.state, state)
                    continue

            tstate["verifyReport"] = vrep
            tstate["finalSnapshot"] = w.rpc_call("workspace.capture_snapshot", {"detailLevel": "Compact"})
            tstate["repairFeedback"] = None
            tstate["status"] = "pending_vqa"
            tstate["latencyMs"] = round(float(tstate["latencyMs"]) + ext_lat + (time.perf_counter() - t0) * 1000.0, 2)
            counts["readyForVqa"] += 1
            _atomic_save(args.state, state)
    finally:
        pool.close()

    still_pending = [
        tid for tid, ts in state["tasks"].items()
        if ts.get("status") == "pending_gen" and int(ts.get("currentRound", 1)) == 1 and int(ts.get("currentStep", 0)) == 0
    ]
    counts["stillPendingGen"] = len(still_pending)
    if still_pending:
        counts["stillPendingTaskIds"] = still_pending
    print(json.dumps(counts, indent=2, ensure_ascii=False))
    return 0


def _cmd_prepare_vqa(args: argparse.Namespace) -> int:
    eval_base = os.path.join(REPO_ROOT, "debug_output", "ai_eval")
    scan_fixture = ensure_eval_scan_fixture(os.path.join(eval_base, "fixtures", "eval_scan_fixture.stl"))
    catalog = _load_catalog(scan_fixture, "ALL", "")
    state = _load_or_init_state(args.state, {})
    os.makedirs(args.out_dir, exist_ok=True)

    items: List[Dict[str, Any]] = []
    for tid, tstate in state["tasks"].items():
        if tstate["status"] != "pending_vqa" or tid not in catalog:
            continue
        task = catalog[tid]
        vrep = tstate.get("verifyReport", {})
        snap = tstate.get("finalSnapshot") or tstate.get("lastSnapshot") or {}
        vqa_prompt = prompt_builder.build_vqa_prompt(
            task,
            snap,
            str(vrep.get("hlrSvgPath", "")),
            vrep,
            ortho_png_path=str(vrep.get("orthoPngPath", "")),
            batch_json_mode=True,
        )
        items.append({
            "id": tid,
            "orthoPngPath": vrep.get("orthoPngPath", ""),
            "hlrSvgPath": vrep.get("hlrSvgPath", ""),
            "vqaPrompt": vqa_prompt,
        })

    b_size = max(1, int(args.batch_size))
    batch_files: List[str] = []
    prompt_batch_files: List[str] = []
    for i in range(0, len(items), b_size):
        chunk = items[i:i + b_size]
        idx1 = i // b_size + 1
        bp = os.path.join(args.out_dir, f"blind_vqa_batch_{idx1:02d}.json")
        _atomic_save(bp, {"items": chunk})
        batch_files.append(bp)

        mp = os.path.join(args.out_dir, f"blind_vqa_batch_{idx1:02d}.md")
        md_lines = [
            "# Blind CADCodeVerify Visual QA Batch",
            "Inspect each task's VQA report below and return ONLY a single JSON object mapping each `task_id` to its VQA verdict:",
            '```json\n{"TASK_ID": {"passed": true, "questions": [{"id": "VQA_01", "answer": "Yes"}, {"id": "VQA_02", "answer": "Yes"}, {"id": "VQA_03", "answer": "Yes"}], "feedback": ""}}\n```',
            "---",
        ]
        for it in chunk:
            md_lines.append(f"## VQA TASK `{it['id']}`")
            md_lines.append(f"- Ortho 2x2 PNG: `{it['orthoPngPath']}`")
            md_lines.append(it["vqaPrompt"])
            md_lines.append("\n---\n")
        with open(mp, "w", encoding="utf-8") as mfp:
            mfp.write("\n\n".join(md_lines))
        prompt_batch_files.append(mp)

    print(json.dumps({
        "pendingVqaCount": len(items),
        "items": items,
        "batchFiles": batch_files,
        "promptBatchFiles": prompt_batch_files,
    }, indent=2, ensure_ascii=False))
    return 0


def _cmd_ingest_vqa(args: argparse.Namespace) -> int:
    eval_base = os.path.join(REPO_ROOT, "debug_output", "ai_eval")
    scan_fixture = ensure_eval_scan_fixture(os.path.join(eval_base, "fixtures", "eval_scan_fixture.stl"))
    catalog = _load_catalog(scan_fixture, "ALL", "")
    state = _load_or_init_state(args.state, {})
    responses = _load_responses_map(args.responses)

    summary = {"passed": 0, "returnedForRepair": 0, "failed": 0}
    for tid, verdict in responses.items():
        if tid not in state["tasks"] or tid not in catalog:
            continue
        tstate = state["tasks"][tid]
        if tstate["status"] != "pending_vqa":
            continue
        task = catalog[tid]
        vrep = tstate.get("verifyReport", {})
        sensor_vqa = evaluate_sensor_vqa_checklist(task, str(vrep.get("orthoPngPath", "")), str(vrep.get("hlrSvgPath", "")), vrep)
        if isinstance(verdict, dict):
            llm_ok = bool(verdict["passed"]) if "passed" in verdict else False
            vqa_toks = int(verdict.get("tokensUsed", 150))
        elif isinstance(verdict, str):
            u = verdict.strip().upper()
            llm_ok = ("YES" in u or "TRUE" in u) and not ("NO" in u or "FALSE" in u or "FAIL" in u)
            vqa_toks = 150
        else:
            llm_ok = bool(verdict)
            vqa_toks = 150
        both_ok = bool(sensor_vqa.passed and llm_ok)
        tstate["vqaPassed"] = both_ok
        tstate["vqaQuestions"] = (verdict.get("questions") if isinstance(verdict, dict) and verdict.get("questions") else sensor_vqa.questions)
        tstate["tokensUsed"] = int(tstate.get("tokensUsed", 0)) + vqa_toks

        if both_ok:
            tstate["status"] = "passed"
            summary["passed"] += 1
        elif int(tstate["currentRound"]) < 3:
            last_step = tstate["agentCommittedSteps"].pop() if tstate["agentCommittedSteps"] else {}
            tstate["coeditTx"] = None
            tstate["coeditTxRecord"] = None
            tstate["currentRound"] = int(tstate["currentRound"]) + 1
            tstate["maxRoundsUsed"] = max(int(tstate.get("maxRoundsUsed", 1)), int(tstate["currentRound"]))
            fb_msg = str(verdict.get("feedback", "")) if isinstance(verdict, dict) else sensor_vqa.feedback
            tstate["repairFeedback"] = {
                "pha1Passed": True,
                "failedTubeScript": last_step.get("rawTubeScript", ""),
                "diagnostics": [{"severity": "ERROR", "code": "ERR_VISUAL_QA_MISMATCH", "message": fb_msg or sensor_vqa.feedback}],
            }
            tstate["preparedCursor"] = None
            tstate["status"] = "pending_gen"
            summary["returnedForRepair"] += 1
        else:
            tstate["status"] = "failed"
            summary["failed"] += 1
        _atomic_save(args.state, state)

    print(json.dumps(summary, indent=2, ensure_ascii=False))
    return 0


def _cmd_finalize(args: argparse.Namespace) -> int:
    eval_base = os.path.join(REPO_ROOT, "debug_output", "ai_eval")
    scan_fixture = ensure_eval_scan_fixture(os.path.join(eval_base, "fixtures", "eval_scan_fixture.stl"))
    catalog = _load_catalog(scan_fixture, "ALL", "")
    state = _load_or_init_state(args.state, {})
    traces_dir = os.path.join(os.path.dirname(os.path.abspath(args.output)), "traces_track_b2")
    os.makedirs(traces_dir, exist_ok=True)

    tier_stats: Dict[str, Dict[str, int]] = {t: {"total": 0, "passed": 0} for t in ("L1", "L2", "L3", "L4")}
    task_records: List[Dict[str, Any]] = []
    syntax_1 = 0
    pass_1 = 0
    pass_3 = 0
    dang_0 = 0
    sir_0 = 0
    toporef_0 = 0
    dfm_ok_cnt = 0
    replay_ok_cnt = 0
    ious: List[float] = []
    b_devs: List[float] = []
    lats_s: List[float] = []
    toks: List[int] = []

    ordered_ids = [tid for tid in catalog.keys() if tid in state["tasks"]]
    for idx, tid in enumerate(ordered_ids):
        task = catalog[tid]
        tstate = state["tasks"][tid]
        tier = task["tier"]
        tier_stats[tier]["total"] += 1

        vrep = tstate.get("verifyReport") or {}
        fsnap = tstate.get("finalSnapshot") or tstate.get("lastSnapshot") or {}
        passed = bool(tstate.get("status") == "passed" and vrep.get("pha1Passed") and tstate.get("vqaPassed"))
        passed_at_1 = bool(
            passed
            and int(tstate.get("maxRoundsUsed", 1)) == 1
            and bool(tstate.get("firstRoundPha1Passed", True))
        )
        if passed:
            tier_stats[tier]["passed"] += 1
            pass_3 += 1
        if passed_at_1:
            pass_1 += 1
        if tstate.get("syntaxPassAt1"):
            syntax_1 += 1
        if vrep.get("geometryValid") and float(vrep.get("danglingEdgeLengthMm", 1.0)) <= 1e-4:
            dang_0 += 1
        if vrep.get("geometryValid") and float(vrep.get("selfIntersectionRatioPct", 1.0)) <= 1e-6:
            sir_0 += 1
        if vrep.get("geometryValid") and int(vrep.get("danglingTopoRefCount", 1)) == 0:
            toporef_0 += 1
        if vrep.get("dfmAllClear"):
            dfm_ok_cnt += 1

        v_iou, b_dev = _compute_bbox_and_vol_iou(
            fsnap, vrep, float(task["expected_volume_mm3"]), dict(task["expected_bbox_mm"])
        )
        ious.append(v_iou if passed else 0.0)
        b_devs.append(b_dev)
        lats_s.append(float(tstate.get("latencyMs", 0.0)) / 1000.0)
        toks.append(int(tstate.get("tokensUsed", 0)))

        committed_steps: List[Dict[str, Any]] = []
        if tstate.get("setupTxRecord"):
            committed_steps.append(dict(tstate["setupTxRecord"]))
        elif tstate.get("setupTx"):
            committed_steps.append({"transaction": tstate["setupTx"]})
        for srec in tstate.get("agentCommittedSteps", []):
            committed_steps.append({
                "transaction": srec["transaction"],
                "stateHashBefore": srec.get("stateHashBefore", ""),
                "stateHashAfter": srec.get("stateHashAfter", ""),
            })
        if tstate.get("coeditTxRecord"):
            committed_steps.append(dict(tstate["coeditTxRecord"]))
        elif tstate.get("coeditTx"):
            committed_steps.append({"transaction": tstate["coeditTx"]})

        has_agent_steps = bool(tstate.get("agentCommittedSteps"))
        replay_ok = False
        if committed_steps and has_agent_steps:
            tpath = os.path.join(traces_dir, f"{tid}.tctrace.jsonl")
            _write_trace_jsonl(tpath, str(task.get("stl_file_path", "")), committed_steps)
            if args.verify_replay:
                replay_ok = _verify_trace_replay(args.worker, tpath, os.path.join(traces_dir, f"replay_{idx}_{tid}"))
                if replay_ok and passed:
                    replay_ok_cnt += 1

        task_records.append({
            "id": tid,
            "tier": tier,
            "passed": passed,
            "passAt1": passed_at_1,
            "roundsUsed": tstate.get("maxRoundsUsed", 1),
            "syntaxPassAt1": bool(tstate.get("syntaxPassAt1")),
            "rewardTotal": vrep.get("rewardTotal", -10.0),
            "volumeMm3": round(float(vrep.get("totalVolumeMm3", 0.0)), 2),
            "expectedVolumeMm3": round(float(task["expected_volume_mm3"]), 2),
            "volumetricIoU": v_iou,
            "maxBBoxDevMm": b_dev,
            "latencyMs": tstate.get("latencyMs", 0.0),
            "tokensUsed": tstate.get("tokensUsed", 0),
            "trackB1ReplayOk": replay_ok if args.verify_replay else None,
        })

    n_total = max(1, len(ordered_ids))
    pct = lambda c: round(100.0 * c / n_total, 2)
    report = {
        "schemaVersion": "tubecad.ai_eval_report.v1",
        "timestampUtc": datetime.now(timezone.utc).isoformat(),
        "model": args.model,
        "blindZeroLeakageVerified": True,
        "totalTasks": len(ordered_ids),
        "passedTasks": pass_3,
        "trackB1ReplayPassed": replay_ok_cnt if args.verify_replay else None,
        "tiers": tier_stats,
        "metrics": {
            "syntax_and_schema_pass_at_1_pct": pct(syntax_1),
            "closed_loop_pass_at_1_pct": pct(pass_1),
            "closed_loop_pass_at_3_pct": pct(pass_3),
            "brep_topological_health": {
                "dang_el_zero_pct": pct(dang_0),
                "sir_zero_pct": pct(sir_0),
                "toporef_intact_pct": pct(toporef_0),
            },
            "shop_floor_dfm_pass_rate_pct": pct(dfm_ok_cnt),
            "geometric_fidelity": {
                "mean_volumetric_iou": round(statistics.mean(ious) if ious else 0.0, 4),
                "max_surface_bbox_deviation_mm": round(max(b_devs) if b_devs else 0.0, 4),
            },
            "interactive_efficiency": {
                "median_latency_s": round(statistics.median(lats_s) if lats_s else 0.0, 4),
                "mean_tokens_per_task": round(statistics.mean(toks) if toks else 0.0, 1),
            },
        },
        "tasks": task_records,
    }
    _atomic_save(args.output, report)

    if args.ledger:
        os.makedirs(os.path.dirname(os.path.abspath(args.ledger)), exist_ok=True)
        state_created = str(state.get("createdAtUtc", ""))
        ledger_entry: Dict[str, Any] = {
            "timestampUtc": report["timestampUtc"],
            "model": args.model,
            "blindZeroLeakageVerified": True,
            "stateCreatedAtUtc": state_created,
            "totalTasks": report["totalTasks"],
            "passedTasks": report["passedTasks"],
            "trackB1ReplayPassed": report["trackB1ReplayPassed"],
            "tiers": report["tiers"],
            "metrics": report["metrics"],
        }
        existing_lines: List[str] = []
        replaced = False
        if os.path.exists(args.ledger):
            with open(args.ledger, "r", encoding="utf-8") as lfp:
                for raw_ln in lfp:
                    s_ln = raw_ln.strip()
                    if not s_ln:
                        continue
                    try:
                        prev = json.loads(s_ln)
                    except json.JSONDecodeError:
                        existing_lines.append(s_ln)
                        continue
                    same_state = bool(state_created and prev.get("stateCreatedAtUtc") == state_created and prev.get("model") == args.model)
                    same_legacy_blind = (
                        not prev.get("stateCreatedAtUtc")
                        and prev.get("model") == args.model
                        and prev.get("blindZeroLeakageVerified") is True
                        and prev.get("totalTasks") == report["totalTasks"]
                        and prev.get("metrics") == report["metrics"]
                    )
                    if (same_state or same_legacy_blind) and not replaced:
                        existing_lines.append(json.dumps(ledger_entry, ensure_ascii=False))
                        replaced = True
                    else:
                        existing_lines.append(s_ln)
        if not replaced:
            existing_lines.append(json.dumps(ledger_entry, ensure_ascii=False))
        tmp_l = f"{args.ledger}.{os.getpid()}.{uuid.uuid4().hex[:6]}.tmp"
        with open(tmp_l, "w", encoding="utf-8") as lfp:
            lfp.write("\n".join(existing_lines) + "\n")
        os.replace(tmp_l, args.ledger)

    print(json.dumps({
        "model": args.model,
        "passedTasks": pass_3,
        "totalTasks": len(ordered_ids),
        "metrics": report["metrics"],
    }, indent=2, ensure_ascii=False))
    return 0


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description="TubeCAD Blind Checkpointed Track B2 Eval Harness")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_prep = sub.add_parser("prepare", help="Prepare zero-leakage blind prompt batches from real tubecad_worker snapshots")
    p_prep.add_argument("--worker", default=_default_worker_exe())
    p_prep.add_argument("--state", required=True)
    p_prep.add_argument("--out-dir", required=True)
    p_prep.add_argument("--tier", default="ALL", choices=["ALL", "L1", "L2", "L3", "L4"])
    p_prep.add_argument("--task-ids", default="")
    p_prep.add_argument("--batch-size", type=int, default=5)
    p_prep.add_argument("--reset-pending", action="store_true")

    p_ing = sub.add_parser("ingest-candidates", help="Compile, verify in C++ VerifierLoop, and checkpoint candidate TubeScripts")
    p_ing.add_argument("--worker", default=_default_worker_exe())
    p_ing.add_argument("--state", required=True)
    p_ing.add_argument("--responses", required=True)

    p_vp = sub.add_parser("prepare-vqa", help="Export CADCodeVerify VQA inspection batches (2x2 Ortho PNG + TKHLR)")
    p_vp.add_argument("--state", required=True)
    p_vp.add_argument("--out-dir", required=True)
    p_vp.add_argument("--batch-size", type=int, default=5)

    p_vi = sub.add_parser("ingest-vqa", help="Record CADCodeVerify VQA verdicts into checkpoint")
    p_vi.add_argument("--state", required=True)
    p_vi.add_argument("--responses", required=True)

    p_fin = sub.add_parser("finalize", help="Compute 6 quantitative metrics against golden_references.json & append ledger")
    p_fin.add_argument("--worker", default=_default_worker_exe())
    p_fin.add_argument("--state", required=True)
    p_fin.add_argument("--model", default="antigravity:flash")
    p_fin.add_argument("--output", required=True)
    p_fin.add_argument("--ledger", default="")
    p_fin.add_argument("--verify-replay", action="store_true")

    args = parser.parse_args()
    dispatch = {
        "prepare": _cmd_prepare,
        "ingest-candidates": _cmd_ingest_candidates,
        "prepare-vqa": _cmd_prepare_vqa,
        "ingest-vqa": _cmd_ingest_vqa,
        "finalize": _cmd_finalize,
    }
    return dispatch[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
