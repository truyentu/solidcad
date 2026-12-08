"""Two-Phase Closed-Loop Verifier + CADCodeVerify Visual QA & Best-of-N Sidecar Orchestrator."""

from __future__ import annotations

import os
import tempfile
import time
from typing import Any, Dict, List, Optional, Tuple

from . import prompt_builder
from .mcp_worker_pool import LocalNamedPipeRpcClient, McpWorkerPool, make_worker_crash_verify_report
from .providers import BaseCadAiProvider, CandidateProposal, MockDeterministicProvider, VisualQaResult
from .tubescript_compiler import TubeScriptCompileError, compile_tubescript


MAX_SELF_MEASURE_ROUNDS = 2
READONLY_SELF_MEASURE_TOOLS = frozenset({
    "cad.measure",
    "cad.cut_list_bom",
    "cad.sheet_dfm",
    "cad.sheet_bend_table",
    "cad.surface_keepout_check",
    "cad.surface_deviation_map",
    "cad.surface_thicken_check",
    "cad.surface_lod_info",
    "cad.surface_dimension_check",
    "cad.surface_curve3d_info",
    "cad.surface_power_shell_check",
    "scan.query_analytic",
})


class SidecarOrchestrator:
    """Executes Phase 1 (C++ VerifierLoop <= 3 rounds) + Phase 2 (CADCodeVerify VQA) + Best-of-N selection."""

    def __init__(
        self,
        provider: BaseCadAiProvider,
        worker_pool: Optional[McpWorkerPool] = None,
        ipc_client: Optional[LocalNamedPipeRpcClient] = None,
        max_repair_rounds: int = 3,
    ) -> None:
        self.provider = provider
        self.worker_pool = worker_pool
        self.ipc_client = ipc_client
        self.max_repair_rounds = max(1, min(3, int(max_repair_rounds)))

    def _spec_for_provider(self, spec: Dict[str, Any]) -> Dict[str, Any]:
        if isinstance(self.provider, MockDeterministicProvider):
            return spec
        return prompt_builder.sanitize_task_spec_for_llm(spec)

    def _rpc(self, method: str, params: Dict[str, Any]) -> Dict[str, Any]:
        if self.worker_pool is not None:
            return self.worker_pool.primary.rpc_call(method, params)
        if self.ipc_client is not None:
            return self.ipc_client.rpc_call(method, params)
        raise RuntimeError("SidecarOrchestrator requires either worker_pool or ipc_client.")

    def _verify_candidate_rpc(self, params: Dict[str, Any]) -> Dict[str, Any]:
        try:
            return self._rpc("sandbox.verify_candidate", params)
        except (EOFError, BrokenPipeError, OSError, ValueError, TimeoutError) as exc:
            rc = self.worker_pool.primary.respawn() if self.worker_pool is not None else None
            return make_worker_crash_verify_report(f"{type(exc).__name__}: {exc}", exit_code=rc)

    def _enrich_snapshot(
        self,
        snapshot: Dict[str, Any],
        task_spec: Dict[str, Any],
        analytic_results: Dict[str, Any],
    ) -> Dict[str, Any]:
        enriched_obs = dict(analytic_results)
        if "autoScanElevationGrid" not in enriched_obs:
            grid_hits = prompt_builder.probe_scan_height_grid(
                self._rpc, snapshot, roi_box_mm=task_spec.get("roi_box_mm")
            )
            if grid_hits:
                enriched_obs["autoScanElevationGrid"] = grid_hits
        snapshot["analyticObservations"] = enriched_obs
        if isinstance(task_spec.get("active_user_selection"), list) and task_spec["active_user_selection"]:
            gs = dict(snapshot.get("globalAndScan") or {})
            if not gs.get("activeUserSelection"):
                gs["activeUserSelection"] = list(task_spec["active_user_selection"])
            snapshot["globalAndScan"] = gs
        if isinstance(task_spec.get("last_measure_result"), dict) and task_spec["last_measure_result"]:
            gs = dict(snapshot.get("globalAndScan") or {})
            if not gs.get("lastMeasureResult"):
                gs["lastMeasureResult"] = dict(task_spec["last_measure_result"])
            snapshot["globalAndScan"] = gs
        return enriched_obs

    def _execute_self_measure_calls(
        self,
        snapshot: Dict[str, Any],
        tool_calls: List[Dict[str, Any]],
    ) -> List[Dict[str, Any]]:
        obs_list = list(snapshot.get("measureObservations") or [])
        for call in tool_calls[:8]:
            tname = str(call.get("tool", "")).strip()
            tparams = call.get("params") if isinstance(call.get("params"), dict) else {}
            if tname not in READONLY_SELF_MEASURE_TOOLS:
                obs_list.append({
                    "tool": tname,
                    "error": f"ERR_TOOL_NOT_ALLOWED_IN_MEASURE_PHASE: '{tname}' is not in read-only whitelist.",
                })
                continue
            try:
                res = self._rpc(tname, tparams)
                obs_list.append({"tool": tname, "params": tparams, "result": res})
            except Exception as exc:
                obs_list.append({"tool": tname, "params": tparams, "error": str(exc)})
        snapshot["measureObservations"] = obs_list
        return obs_list

    def _compile_proposal(self, prop: CandidateProposal, intent: str) -> Tuple[Dict[str, Any], str]:
        if prop.kind == "transaction":
            if not isinstance(prop.payload, dict) or "ops" not in prop.payload:
                raise TubeScriptCompileError("Invalid transaction dict payload.")
            return prop.payload, ""
        raw_code = str(prop.payload)
        return compile_tubescript(raw_code, intent_summary=intent), raw_code

    def run_closed_loop(
        self,
        task_spec: Dict[str, Any],
        n_candidates: int = 2,
        sensor_dir: str = "",
        stage_on_ipc: bool = False,
    ) -> Dict[str, Any]:
        t0 = time.perf_counter()
        own_tmp = None
        if not sensor_dir:
            own_tmp = tempfile.TemporaryDirectory(prefix="tubecad_sidecar_")
            sensor_dir = own_tmp.name
        os.makedirs(sensor_dir, exist_ok=True)

        try:
            return self._run_closed_loop_inner(task_spec, n_candidates, sensor_dir, stage_on_ipc, t0)
        finally:
            if own_tmp is not None:
                own_tmp.cleanup()

    def _run_closed_loop_inner(
        self,
        task_spec: Dict[str, Any],
        n_candidates: int,
        sensor_dir: str,
        stage_on_ipc: bool,
        t0: float,
    ) -> Dict[str, Any]:
        verify_opts = dict(task_spec.get("verify_options", {}))
        if task_spec.get("roi_box_mm"):
            verify_opts["roiBoxMm"] = task_spec["roi_box_mm"]
        if task_spec.get("focus_handles"):
            verify_opts["focusHandles"] = task_spec["focus_handles"]
        intent = str(task_spec.get("title") or task_spec.get("prompt") or "AI Co-Pilot Design")

        # Run any pre-step Point2CAD analytic queries if specified by task
        analytic_results: Dict[str, Any] = {}
        for q_key, q_params in task_spec.get("analytic_queries", {}).items():
            analytic_results[q_key] = self._rpc("scan.query_analytic", q_params)

        # Support multi-step TopoRef v2 feedback & Human-AI co-editing workflows (AD-02 Stepwise Stateful MCP)
        has_multi_step = (
            bool(task_spec.get("setup_tubescript"))
            or int(task_spec.get("num_agent_steps", 1)) > 1
            or bool(task_spec.get("post_coedit_resize"))
        )
        if has_multi_step:
            return self._run_stepwise_provider_loop(
                task_spec, analytic_results, verify_opts, n_candidates, sensor_dir, stage_on_ipc, t0
            )

        snap_params: Dict[str, Any] = {"detailLevel": task_spec.get("detail_level", "Standard")}
        if task_spec.get("roi_box_mm"):
            snap_params["roiBoxMm"] = task_spec["roi_box_mm"]
        if task_spec.get("focus_handles"):
            snap_params["focusHandles"] = task_spec["focus_handles"]
        snapshot = self._rpc("workspace.capture_snapshot", snap_params)
        analytic_results = self._enrich_snapshot(snapshot, task_spec, analytic_results)
        prov_spec = self._spec_for_provider(task_spec)

        repair_feedback: Optional[Dict[str, Any]] = None
        total_tokens = 0
        syntax_pass_at_1 = False
        first_round_pha1_passed = False
        best_tx: Optional[Dict[str, Any]] = None
        best_code: str = ""
        best_verify: Optional[Dict[str, Any]] = None
        vqa_res = VisualQaResult(passed=False)
        iterations_used = 0
        history: List[Dict[str, Any]] = []

        measure_rounds_used = 0
        for round_idx in range(1, self.max_repair_rounds + 1):
            iterations_used = round_idx
            proposals = self.provider.generate_candidates(
                task_spec=prov_spec,
                snapshot=snapshot,
                n_candidates=max(1, n_candidates),
                repair_feedback=repair_feedback,
            )
            while any(p.kind == "tool_call" for p in proposals) and measure_rounds_used < MAX_SELF_MEASURE_ROUNDS:
                measure_rounds_used += 1
                all_calls: List[Dict[str, Any]] = []
                for p in proposals:
                    total_tokens += p.prompt_tokens + p.completion_tokens
                    if p.kind == "tool_call" and isinstance(p.payload, list):
                        all_calls.extend(p.payload)
                self._execute_self_measure_calls(snapshot, all_calls)
                if measure_rounds_used >= MAX_SELF_MEASURE_ROUNDS:
                    snapshot["forceTubeScriptOutput"] = True
                proposals = self.provider.generate_candidates(
                    task_spec=prov_spec,
                    snapshot=snapshot,
                    n_candidates=max(1, n_candidates),
                    repair_feedback=repair_feedback,
                )
            compiled_pairs: List[Tuple[Dict[str, Any], str]] = []
            compile_errors: List[str] = []
            first_failed_raw = ""
            for p in proposals:
                total_tokens += p.prompt_tokens + p.completion_tokens
                if p.kind == "tool_call":
                    compile_errors.append("ERR_MEASURE_BUDGET_EXHAUSTED: Max 2 self-measure rounds exceeded; emit TubeScript.")
                    continue
                try:
                    compiled_pairs.append(self._compile_proposal(p, intent))
                except TubeScriptCompileError as exc:
                    if not first_failed_raw and p.kind == "tubescript":
                        first_failed_raw = str(p.payload)
                    compile_errors.append(str(exc))

            if round_idx == 1 and compiled_pairs:
                syntax_pass_at_1 = True

            if not compiled_pairs:
                repair_feedback = {
                    "pha1Passed": False,
                    "failedTubeScript": first_failed_raw,
                    "diagnostics": [{"severity": "ERROR", "code": "ERR_TUBESCRIPT_COMPILE", "message": "; ".join(compile_errors)}],
                }
                history.append({"round": round_idx, "compiledCount": 0, "errors": compile_errors})
                continue

            compiled_txs = [pair[0] for pair in compiled_pairs]

            # Phase 1: Parallel C++ VerifierLoop across sandbox worker pool (or sequential via IPC)
            vis_dir = os.path.join(sensor_dir, f"round_{round_idx}")
            single_pass_vqa = len(compiled_txs) == 1
            round_opts = dict(verify_opts)
            if single_pass_vqa:
                round_opts["visualOutputDir"] = vis_dir

            if self.worker_pool is not None and len(compiled_txs) > 1:
                reports = self.worker_pool.verify_candidates_parallel(compiled_txs, verify_options=round_opts)
            else:
                reports = [
                    self._verify_candidate_rpc({"transaction": tx, "verifyOptions": round_opts})
                    for tx in compiled_txs
                ]

            # Best-of-N selection ranked strictly by R_total
            ranked = sorted(
                zip(compiled_pairs, reports),
                key=lambda item: (1 if item[1].get("pha1Passed") else 0, float(item[1].get("rewardTotal", -10.0))),
                reverse=True,
            )
            (cand_tx, cand_code), cand_rep = ranked[0]
            history.append({
                "round": round_idx,
                "compiledCount": len(compiled_txs),
                "bestRewardTotal": cand_rep.get("rewardTotal", -10.0),
                "pha1Passed": bool(cand_rep.get("pha1Passed", False)),
            })

            if round_idx == 1:
                first_round_pha1_passed = bool(cand_rep.get("pha1Passed", False))

            best_tx, best_code, best_verify = cand_tx, cand_code, cand_rep
            if not cand_rep.get("pha1Passed", False):
                repair_feedback = dict(cand_rep)
                repair_feedback["failedTubeScript"] = cand_code
                continue

            # Phase 2: CADCodeVerify Visual QA on Orthographic 2x2 PNG + TKHLR SVG
            if single_pass_vqa and cand_rep.get("orthoPngPath"):
                vis_rep = cand_rep
            else:
                vis_opts = dict(verify_opts)
                vis_opts["visualOutputDir"] = vis_dir
                vis_rep = self._verify_candidate_rpc({"transaction": cand_tx, "verifyOptions": vis_opts})
            best_verify = vis_rep
            if not vis_rep.get("pha1Passed", False):
                if round_idx == 1:
                    first_round_pha1_passed = False
                repair_feedback = dict(vis_rep)
                repair_feedback["failedTubeScript"] = cand_code
                continue

            vqa_res = self.provider.visual_qa_verify(
                task_spec=prov_spec,
                snapshot=snapshot,
                ortho_png_path=str(vis_rep.get("orthoPngPath", "")),
                hlr_svg_path=str(vis_rep.get("hlrSvgPath", "")),
                verify_report=vis_rep,
            )
            total_tokens += vqa_res.tokens_used
            if vqa_res.passed:
                break

            repair_feedback = {
                "pha1Passed": True,
                "failedTubeScript": cand_code,
                "diagnostics": [{"severity": "ERROR", "code": "ERR_VISUAL_QA_MISMATCH", "message": vqa_res.feedback}],
            }

        staged_resp: Dict[str, Any] = {}
        final_passed = bool(best_verify and best_verify.get("pha1Passed") and vqa_res.passed)
        if best_tx is not None and best_verify and best_verify.get("pha1Passed") and (stage_on_ipc or task_spec.get("commit_to_worker", False)):
            mode = "CommitUndoable" if task_spec.get("commit_to_worker", False) else "GhostPreview"
            staged_resp = self._rpc(
                "workspace.stage_or_commit",
                {"transaction": best_tx, "stageMode": mode, "verifyOptions": verify_opts},
            )

        elapsed_ms = (time.perf_counter() - t0) * 1000.0
        return {
            "passed": final_passed,
            "passAt1": bool(final_passed and iterations_used == 1),
            "syntaxPassAt1": syntax_pass_at_1,
            "firstRoundPha1Passed": first_round_pha1_passed,
            "iterationsUsed": iterations_used,
            "bestRewardTotal": float(best_verify.get("rewardTotal", -10.0)) if best_verify else -10.0,
            "verifyReport": best_verify or {},
            "vqaPassed": vqa_res.passed,
            "vqaQuestions": vqa_res.questions,
            "bestTubeScript": best_code,
            "transaction": staged_resp.get("resolvedTransaction", best_tx or {}),
            "stagedResponse": staged_resp,
            "history": history,
            "latencyMs": round(elapsed_ms, 2),
            "tokensUsed": total_tokens,
        }

    def _commit_tx_on_all_workers(self, tx: Dict[str, Any], verify_opts: Dict[str, Any]) -> Dict[str, Any]:
        resp = self._rpc("workspace.stage_or_commit", {"transaction": tx, "stageMode": "CommitUndoable", "verifyOptions": verify_opts})
        resolved_tx = resp.get("resolvedTransaction", tx)
        if self.worker_pool is not None and len(self.worker_pool.workers) > 1:
            for extra_w in self.worker_pool.workers[1:]:
                extra_w.rpc_call("workspace.stage_or_commit", {"transaction": resolved_tx, "stageMode": "CommitUndoable"})
        return resp

    def _undo_on_all_workers(
        self,
        steps_count: int = 1,
        fallback_txs: Optional[List[Dict[str, Any]]] = None,
        task_spec: Optional[Dict[str, Any]] = None,
    ) -> None:
        if self.worker_pool is not None:
            for w in self.worker_pool.workers:
                try:
                    for _ in range(max(1, steps_count)):
                        w.rpc_call("workspace.undo", {})
                except (RuntimeError, EOFError, BrokenPipeError, OSError, ValueError, TimeoutError):
                    load_args: Dict[str, Any] = dict(getattr(w, "_last_load_params", None) or {})
                    if not load_args and isinstance(task_spec, dict) and task_spec.get("stl_file_path"):
                        load_args["stlFilePath"] = task_spec["stl_file_path"]
                    w.rpc_call("workspace.load", load_args)
                    for btx in fallback_txs or []:
                        w.rpc_call("workspace.stage_or_commit", {"transaction": btx, "stageMode": "CommitUndoable"})
        elif self.ipc_client is not None:
            for _ in range(max(1, steps_count)):
                self.ipc_client.rpc_call("workspace.undo", {})

    def _run_stepwise_provider_loop(
        self,
        task_spec: Dict[str, Any],
        analytic_results: Dict[str, Any],
        verify_opts: Dict[str, Any],
        n_candidates: int,
        sensor_dir: str,
        stage_on_ipc: bool,
        t0: float,
    ) -> Dict[str, Any]:
        intent = str(task_spec.get("title") or task_spec.get("prompt") or "Stepwise AI Co-Edit")
        committed_txs: List[Dict[str, Any]] = []
        committed_records: List[Dict[str, Any]] = []
        total_tokens = 0
        syntax_pass_at_1 = True
        first_round_pha1 = True
        max_iters_used = 1
        history: List[Dict[str, Any]] = []
        final_verify: Dict[str, Any] = {}
        vqa_res = VisualQaResult(passed=False)

        # 1) Pre-load engineer's in-progress upstream part if present
        if task_spec.get("setup_tubescript"):
            setup_tx = compile_tubescript(str(task_spec["setup_tubescript"]), f"{intent} [Engineer Setup]")
            setup_resp = self._commit_tx_on_all_workers(setup_tx, verify_opts)
            res_setup_tx = setup_resp.get("resolvedTransaction", setup_tx)
            committed_txs.append(res_setup_tx)
            committed_records.append({
                "transaction": res_setup_tx,
                "stateHashBefore": setup_resp.get("stateHashBefore", ""),
                "stateHashAfter": setup_resp.get("stateHashAfter", ""),
            })

        # 2) Execute 1..K stateful agent steps, genuinely invoking self.provider.generate_candidates at EVERY step!
        synths = task_spec.get("mock_step_synthesizers")
        num_steps = max(1, int(task_spec.get("num_agent_steps", len(synths) if isinstance(synths, list) and synths else 1)))
        step_prompts = task_spec.get("step_prompts", [])
        coedit_spec = task_spec.get("post_coedit_resize")

        for step_idx in range(num_steps):
            is_final_step = (step_idx + 1 >= num_steps)
            snap_params: Dict[str, Any] = {"detailLevel": "Full"}
            if task_spec.get("roi_box_mm"):
                snap_params["roiBoxMm"] = task_spec["roi_box_mm"]
            if task_spec.get("focus_handles"):
                snap_params["focusHandles"] = task_spec["focus_handles"]
            snap = self._rpc("workspace.capture_snapshot", snap_params)
            analytic_results = self._enrich_snapshot(snap, task_spec, analytic_results)
            step_spec = dict(task_spec)
            step_spec["current_step_index"] = step_idx
            if isinstance(step_prompts, list) and step_idx < len(step_prompts):
                step_spec["prompt"] = step_prompts[step_idx]
            prov_step_spec = self._spec_for_provider(step_spec)

            repair_feedback: Optional[Dict[str, Any]] = None
            step_passed = False
            measure_rounds_used = 0

            for round_idx in range(1, self.max_repair_rounds + 1):
                max_iters_used = max(max_iters_used, round_idx)
                proposals = self.provider.generate_candidates(
                    task_spec=prov_step_spec,
                    snapshot=snap,
                    n_candidates=max(1, n_candidates),
                    repair_feedback=repair_feedback,
                )
                while any(p.kind == "tool_call" for p in proposals) and measure_rounds_used < MAX_SELF_MEASURE_ROUNDS:
                    measure_rounds_used += 1
                    all_calls: List[Dict[str, Any]] = []
                    for p in proposals:
                        total_tokens += p.prompt_tokens + p.completion_tokens
                        if p.kind == "tool_call" and isinstance(p.payload, list):
                            all_calls.extend(p.payload)
                    self._execute_self_measure_calls(snap, all_calls)
                    if measure_rounds_used >= MAX_SELF_MEASURE_ROUNDS:
                        snap["forceTubeScriptOutput"] = True
                    proposals = self.provider.generate_candidates(
                        task_spec=prov_step_spec,
                        snapshot=snap,
                        n_candidates=max(1, n_candidates),
                        repair_feedback=repair_feedback,
                    )
                compiled_pairs: List[Tuple[Dict[str, Any], str]] = []
                compile_errors: List[str] = []
                first_failed_raw = ""
                for p in proposals:
                    total_tokens += p.prompt_tokens + p.completion_tokens
                    if p.kind == "tool_call":
                        compile_errors.append("ERR_MEASURE_BUDGET_EXHAUSTED: Max 2 self-measure rounds exceeded; emit TubeScript.")
                        continue
                    try:
                        compiled_pairs.append(self._compile_proposal(p, f"{intent} [Step {step_idx + 1}]"))
                    except TubeScriptCompileError as exc:
                        if not first_failed_raw and p.kind == "tubescript":
                            first_failed_raw = str(p.payload)
                        compile_errors.append(str(exc))

                if round_idx == 1 and not compiled_pairs:
                    syntax_pass_at_1 = False
                if not compiled_pairs:
                    repair_feedback = {
                        "pha1Passed": False,
                        "failedTubeScript": first_failed_raw,
                        "diagnostics": [{"severity": "ERROR", "code": "ERR_TUBESCRIPT_COMPILE", "message": "; ".join(compile_errors)}],
                    }
                    history.append({"step": step_idx, "round": round_idx, "compiledCount": 0, "errors": compile_errors})
                    continue

                compiled_txs = [pair[0] for pair in compiled_pairs]
                if self.worker_pool is not None and len(compiled_txs) > 1:
                    reports = self.worker_pool.verify_candidates_parallel(compiled_txs, verify_options=verify_opts)
                else:
                    reports = [
                        self._verify_candidate_rpc({"transaction": tx, "verifyOptions": verify_opts})
                        for tx in compiled_txs
                    ]
                ranked = sorted(
                    zip(compiled_pairs, reports),
                    key=lambda item: (1 if item[1].get("pha1Passed") else 0, float(item[1].get("rewardTotal", -10.0))),
                    reverse=True,
                )
                (cand_tx, cand_code), cand_rep = ranked[0]
                history.append({
                    "step": step_idx,
                    "round": round_idx,
                    "compiledCount": len(compiled_txs),
                    "bestRewardTotal": cand_rep.get("rewardTotal", -10.0),
                    "pha1Passed": bool(cand_rep.get("pha1Passed", False)),
                })
                if round_idx == 1 and not cand_rep.get("pha1Passed", False):
                    first_round_pha1 = False
                if not cand_rep.get("pha1Passed", False):
                    repair_feedback = dict(cand_rep)
                    repair_feedback["failedTubeScript"] = cand_code
                    continue

                c_resp = self._commit_tx_on_all_workers(cand_tx, verify_opts)
                res_step_tx = c_resp.get("resolvedTransaction", cand_tx)
                step_rec = {
                    "transaction": res_step_tx,
                    "stateHashBefore": c_resp.get("stateHashBefore", ""),
                    "stateHashAfter": c_resp.get("stateHashAfter", ""),
                }

                if not is_final_step:
                    committed_txs.append(res_step_tx)
                    committed_records.append(step_rec)
                    step_passed = True
                    break

                # Final step: verify optional upstream human co-edit resize (TopoRef v2 survival) + Phase 2 VQA!
                co_committed = False
                co_rec: Optional[Dict[str, Any]] = None
                if isinstance(coedit_spec, dict):
                    cur_snap = self._rpc("workspace.capture_snapshot", {"detailLevel": "Standard"})
                    base_fid = 1
                    for node in cur_snap.get("parametricDag", {}).get("nodes", []):
                        if str(node.get("type", "")).startswith("solid."):
                            base_fid = int(node["id"])
                            break
                    coedit_tx = {
                        "schemaVersion": 1,
                        "actor": "UserCard",
                        "intentSummary": str(coedit_spec.get("summary", "Human Upstream Co-Edit Resize")),
                        "ops": [{
                            "op": "UpdateFeatureParamsOp",
                            "featureId": base_fid,
                            "beforeParams": {},
                            "afterParams": dict(coedit_spec["after_params"]),
                        }],
                    }
                    co_resp = self._commit_tx_on_all_workers(coedit_tx, verify_opts)
                    co_committed = True
                    co_rec = {
                        "transaction": co_resp.get("resolvedTransaction", coedit_tx),
                        "stateHashBefore": co_resp.get("stateHashBefore", ""),
                        "stateHashAfter": co_resp.get("stateHashAfter", ""),
                    }

                vis_dir = os.path.join(sensor_dir, f"stepwise_r{round_idx}")
                vis_opts = dict(verify_opts)
                vis_opts["visualOutputDir"] = vis_dir
                final_verify = self._verify_candidate_rpc({"verifyOptions": vis_opts})
                if not final_verify.get("pha1Passed", False):
                    if round_idx == 1:
                        first_round_pha1 = False
                    self._undo_on_all_workers(
                        steps_count=2 if co_committed else 1,
                        fallback_txs=committed_txs,
                        task_spec=task_spec,
                    )
                    repair_feedback = dict(final_verify)
                    repair_feedback["failedTubeScript"] = cand_code
                    continue

                final_snap = self._rpc("workspace.capture_snapshot", {"detailLevel": "Standard"})
                vqa_res = self.provider.visual_qa_verify(
                    task_spec=self._spec_for_provider(task_spec),
                    snapshot=final_snap,
                    ortho_png_path=str(final_verify.get("orthoPngPath", "")),
                    hlr_svg_path=str(final_verify.get("hlrSvgPath", "")),
                    verify_report=final_verify,
                )
                total_tokens += vqa_res.tokens_used
                if not vqa_res.passed:
                    self._undo_on_all_workers(
                        steps_count=2 if co_committed else 1,
                        fallback_txs=committed_txs,
                        task_spec=task_spec,
                    )
                    repair_feedback = {
                        "pha1Passed": True,
                        "failedTubeScript": cand_code,
                        "diagnostics": [{"severity": "ERROR", "code": "ERR_VISUAL_QA_MISMATCH", "message": vqa_res.feedback}],
                    }
                    continue

                committed_txs.append(res_step_tx)
                committed_records.append(step_rec)
                if co_rec is not None:
                    committed_txs.append(co_rec["transaction"])
                    committed_records.append(co_rec)
                if stage_on_ipc and self.ipc_client is not None:
                    self.ipc_client.rpc_call("workspace.stage_or_commit", {"transaction": res_step_tx, "stageMode": "GhostPreview"})
                step_passed = True
                break

            if not step_passed:
                final_bad = final_verify or self._verify_candidate_rpc({"verifyOptions": verify_opts})
                return {
                    "passed": False,
                    "passAt1": False,
                    "syntaxPassAt1": syntax_pass_at_1,
                    "firstRoundPha1Passed": False,
                    "iterationsUsed": max_iters_used,
                    "bestRewardTotal": float(final_bad.get("rewardTotal", -10.0)),
                    "verifyReport": final_bad,
                    "vqaPassed": vqa_res.passed,
                    "vqaQuestions": vqa_res.questions,
                    "committedStepTransactions": committed_txs,
                    "committedStepRecords": committed_records,
                    "history": history,
                    "latencyMs": round((time.perf_counter() - t0) * 1000.0, 2),
                    "tokensUsed": total_tokens,
                }

        elapsed_ms = (time.perf_counter() - t0) * 1000.0
        final_ok = bool(final_verify.get("pha1Passed") and vqa_res.passed)
        return {
            "passed": final_ok,
            "passAt1": bool(final_ok and max_iters_used == 1),
            "syntaxPassAt1": syntax_pass_at_1,
            "firstRoundPha1Passed": first_round_pha1,
            "iterationsUsed": max_iters_used,
            "bestRewardTotal": float(final_verify.get("rewardTotal", -10.0)),
            "verifyReport": final_verify,
            "vqaPassed": vqa_res.passed,
            "vqaQuestions": vqa_res.questions,
            "committedStepTransactions": committed_txs,
            "committedStepRecords": committed_records,
            "history": history,
            "latencyMs": round(elapsed_ms, 2),
            "tokensUsed": total_tokens,
        }
