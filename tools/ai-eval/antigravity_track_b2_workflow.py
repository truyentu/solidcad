"""Official Antigravity run_workflow driver for TubeCAD Track B2 40-Case Blind AI-CAD Eval."""

import json
import os
import re
import subprocess
import sys
import time

repo_root = WORKSPACES[0]
harness = os.path.join(repo_root, "tools", "ai-eval", "blind_eval_harness.py")
worker_exe = os.path.join(repo_root, "out", "vscode-build", "bin", "Release", "tubecad_worker.exe")
model_tier = str(args.get("model_tier", "flash")) if isinstance(args, dict) else "flash"
model_label = str(args.get("model_label", f"antigravity:{model_tier}")) if isinstance(args, dict) else f"antigravity:{model_tier}"
reset_flag = bool(args.get("reset", False)) if isinstance(args, dict) else False

base_dir = os.path.join(repo_root, "debug_output", "ai_eval", f"track_b2_{model_tier}")
state_path = os.path.join(base_dir, "track_b2_state.json")
final_report_path = os.path.join(base_dir, "track_b2_final_report.json")
ledger_path = os.path.join(repo_root, "debug_output", "ai_eval", "eval_ledger.jsonl")


def run_harness(sub_args):
    cmd = [sys.executable, harness] + list(sub_args)
    proc = subprocess.run(
        cmd,
        cwd=repo_root,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        encoding="utf-8",
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"blind_eval_harness {' '.join(sub_args[:2])} failed (rc={proc.returncode}):\n"
            f"STDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )
    return json.loads(proc.stdout.strip())


async def run_gen_batch(item):
    wave_tag, bpath, resp_dir = item
    with open(bpath, "r", encoding="utf-8") as fp:
        batch_md = fp.read()
    tids = re.findall(r"## TASK `([A-Za-z0-9_]+)`", batch_md)
    if not tids:
        return {}
    schema = {
        "type": "object",
        "properties": {
            tid: {
                "type": "string",
                "description": f"Complete valid TubeScript Python DSL code for {tid} (no markdown fences).",
            }
            for tid in tids
        },
        "required": tids,
    }
    prompt = (
        "STRICT ZERO-LEAKAGE BLIND BENCHMARK RULE:\n"
        "- Do NOT call ANY tools (`read_file`, `grep_search`, `find_by_name`, `list_dir`, `run_command`, etc.).\n"
        "- Solve each CAD engineering task below strictly from the specification, workspace snapshot, and analytic observations given in this prompt.\n"
        "- Immediately call `finish` with the JSON object mapping each exact task ID to its raw TubeScript code.\n\n"
        + batch_md
    )
    bname = os.path.splitext(os.path.basename(bpath))[0]
    t0 = time.perf_counter()
    res = await agent(
        prompt=prompt,
        schema=schema,
        role=f"Blind Gen {wave_tag} ({tids[0]}..{tids[-1]})",
        model=model_tier,
    )
    elapsed_ms = (time.perf_counter() - t0) * 1000.0
    per_task_ms = round(elapsed_ms / max(1, len(tids)), 2)
    wrapped = {
        tid: {"tubescript": str(res.get(tid, "")), "latencyMs": per_task_ms}
        for tid in tids
    }
    os.makedirs(resp_dir, exist_ok=True)
    out_file = os.path.join(resp_dir, f"{bname}_resp.json")
    with open(out_file, "w", encoding="utf-8") as fp:
        json.dump(wrapped, fp, indent=2, ensure_ascii=False)
    return wrapped


async def run_vqa_batch(item):
    vqa_tag, md_path, resp_dir = item
    with open(md_path, "r", encoding="utf-8") as fp:
        vqa_md = fp.read()
    tids = re.findall(r"## VQA TASK `([A-Za-z0-9_]+)`", vqa_md)
    if not tids:
        return {}
    item_schema = {
        "type": "object",
        "properties": {
            "passed": {"type": "boolean"},
            "feedback": {"type": "string"},
        },
        "required": ["passed", "feedback"],
    }
    schema = {
        "type": "object",
        "properties": {tid: item_schema for tid in tids},
        "required": tids,
    }
    prompt = (
        "STRICT BLIND CADCodeVerify VISUAL QA RULE:\n"
        "- You may ONLY call `read_file` on the rendered `Ortho 2x2 PNG` sensor image paths explicitly listed in this prompt to visually verify the 4 orthographic views.\n"
        "- NEVER read any repository source, test, or reference files.\n"
        "- After checking each task's 2x2 orthographic render and TKHLR silhouette summary against its design goal, call `finish` with `{task_id: {\"passed\": bool, \"feedback\": str}}`.\n\n"
        + vqa_md
    )
    bname = os.path.splitext(os.path.basename(md_path))[0]
    res = await agent(
        prompt=prompt,
        schema=schema,
        role=f"Blind VQA {vqa_tag} ({tids[0]}..{tids[-1]})",
        model=model_tier,
    )
    os.makedirs(resp_dir, exist_ok=True)
    out_file = os.path.join(resp_dir, f"{bname}_resp.json")
    with open(out_file, "w", encoding="utf-8") as fp:
        json.dump(res, fp, indent=2, ensure_ascii=False)
    return res


async def drain_pending_generations(cycle_prefix):
    for wave in range(1, 7):
        wave_tag = f"{cycle_prefix}W{wave}"
        batches_dir = os.path.join(base_dir, f"gen_batches_{wave_tag}")
        resp_dir = os.path.join(base_dir, f"gen_responses_{wave_tag}")
        is_fresh_reset = (cycle_prefix == "" and wave == 1 and reset_flag)
        if not is_fresh_reset and os.path.isdir(resp_dir) and any(
            f.endswith(".json") and not f.endswith(".tmp") for f in os.listdir(resp_dir)
        ):
            ing_existing = run_harness([
                "ingest-candidates",
                "--worker", worker_exe,
                "--state", state_path,
                "--responses", resp_dir,
            ])
            log(f"[{wave_tag}] resumed existing responses -> {json.dumps(ing_existing)}")
            if (
                int(ing_existing.get("nextStep", 0)) == 0
                and int(ing_existing.get("needsRepair", 0)) == 0
                and int(ing_existing.get("stillPendingGen", 0)) == 0
                and not any(
                    ts.get("status") == "pending_gen"
                    for ts in (json.load(open(state_path, "r", encoding="utf-8")).get("tasks", {}) if os.path.exists(state_path) else {}).values()
                )
            ):
                break
            continue
        prep_args = [
            "prepare",
            "--worker", worker_exe,
            "--state", state_path,
            "--out-dir", batches_dir,
            "--batch-size", "5",
        ]
        if is_fresh_reset:
            prep_args.append("--reset-pending")
        prep_info = run_harness(prep_args)
        pending_cnt = int(prep_info.get("pendingPromptCount", 0))
        log(f"[{wave_tag}] pendingPromptCount={pending_cnt}")
        if pending_cnt == 0:
            break
        batch_files = prep_info.get("batchFiles", [])
        items = [(wave_tag, bf, resp_dir) for bf in batch_files]
        for start in range(0, len(items), 4):
            chunk = items[start:start + 4]
            await parallel(chunk, run_gen_batch)
        ing_info = run_harness([
            "ingest-candidates",
            "--worker", worker_exe,
            "--state", state_path,
            "--responses", resp_dir,
        ])
        log(f"[{wave_tag}] ingest-candidates -> {json.dumps(ing_info)}")
        if int(ing_info.get("nextStep", 0)) == 0 and int(ing_info.get("needsRepair", 0)) == 0 and int(ing_info.get("stillPendingGen", 0)) == 0:
            break


phase("Phase 1: Blind TubeScript Synthesis & C++ VerifierLoop Self-Repair")
await drain_pending_generations("")

phase("Phase 2: Multimodal CADCodeVerify Visual QA & Repair")
for vqa_round in range(1, 4):
    vtag = f"V{vqa_round}"
    vqa_batches_dir = os.path.join(base_dir, f"vqa_batches_{vtag}")
    vqa_resp_dir = os.path.join(base_dir, f"vqa_responses_{vtag}")
    vqa_prep = run_harness([
        "prepare-vqa",
        "--state", state_path,
        "--out-dir", vqa_batches_dir,
        "--batch-size", "5",
    ])
    vqa_cnt = int(vqa_prep.get("pendingVqaCount", 0))
    log(f"[{vtag}] pendingVqaCount={vqa_cnt}")
    if vqa_cnt == 0:
        break
    md_files = vqa_prep.get("promptBatchFiles", [])
    vitems = [(vtag, mf, vqa_resp_dir) for mf in md_files]
    for start in range(0, len(vitems), 4):
        chunk = vitems[start:start + 4]
        await parallel(chunk, run_vqa_batch)
    vqa_ing = run_harness([
        "ingest-vqa",
        "--state", state_path,
        "--responses", vqa_resp_dir,
    ])
    log(f"[{vtag}] ingest-vqa -> {json.dumps(vqa_ing)}")
    if int(vqa_ing.get("returnedForRepair", 0)) > 0:
        await drain_pending_generations(f"vqa{vqa_round}_rep_")
    else:
        break

phase("Phase 3: Golden Reference Volumetric IoU, Replay Verification & Ledger Commit")
final_summary = run_harness([
    "finalize",
    "--worker", worker_exe,
    "--state", state_path,
    "--model", model_label,
    "--verify-replay",
    "--output", final_report_path,
    "--ledger", ledger_path,
])
log("FINAL SUMMARY:", json.dumps(final_summary, indent=2))
print(json.dumps(final_summary, indent=2))
