"""Pluggable AI Providers for TubeCAD Sidecar (MockDeterministic, AntigravityBridge, OpenAI/Ollama/vLLM, Gemini — 0 hardcoded keys)."""

from __future__ import annotations

import base64
from dataclasses import dataclass, field
from datetime import datetime, timezone
import json
import os
import random
import re
import struct
import time
from typing import Any, Callable, Dict, List, Optional, Tuple
import urllib.error
import urllib.request
import uuid

from . import prompt_builder


@dataclass
class CandidateProposal:
    kind: str  # "tubescript" | "transaction" | "tool_call"
    payload: Any
    rationale: str = ""
    prompt_tokens: int = 0
    completion_tokens: int = 0


@dataclass
class VisualQaResult:
    passed: bool
    questions: List[Dict[str, Any]] = field(default_factory=list)
    feedback: str = ""
    tokens_used: int = 0


def _extract_code_block(text: str) -> str:
    m = re.search(r"```[a-zA-Z0-9_-]*[ \t]*\r?\n(.*?)```", text, re.DOTALL)
    return m.group(1).strip() if m else text.strip()


def extract_tool_call_block(text: str) -> Optional[List[Dict[str, Any]]]:
    """Detects read-only Self-Measure tool call JSON before TubeScript code extraction (D2)."""
    stripped = (text or "").strip()
    if not stripped or "tool_calls" not in stripped:
        return None
    candidates: List[str] = []
    for m in re.finditer(r"```(?:json)?[ \t]*\r?\n(.*?)```", stripped, re.DOTALL | re.IGNORECASE):
        candidates.append(m.group(1).strip())
    if stripped.startswith("{") and stripped.endswith("}"):
        candidates.append(stripped)
    for raw in candidates:
        try:
            obj = json.loads(raw)
        except Exception:
            continue
        if isinstance(obj, dict) and isinstance(obj.get("tool_calls"), list) and obj["tool_calls"]:
            calls = [c for c in obj["tool_calls"] if isinstance(c, dict) and c.get("tool")]
            if calls:
                return calls
    return None


def _proposal_from_llm_text(txt: str, rationale: str, pt: int, ct: int) -> CandidateProposal:
    tool_calls = extract_tool_call_block(txt)
    if tool_calls is not None:
        return CandidateProposal("tool_call", tool_calls, f"{rationale} (Self-Measure)", pt, ct)
    return CandidateProposal("tubescript", _extract_code_block(txt), rationale, pt, ct)


def _parse_vqa_llm_verdict(txt: str, tokens_used: int, ortho_png_path: str = "") -> VisualQaResult:
    if ortho_png_path:
        png_meta = _inspect_png_header(ortho_png_path)
        if png_meta is None or png_meta[0] < 64 or png_meta[1] < 64:
            return VisualQaResult(False, [], "Missing or invalid orthographic PNG for VQA.", tokens_used)

    stripped = (txt or "").strip()
    if not stripped:
        return VisualQaResult(False, [], "Empty Visual QA response from provider.", tokens_used)

    cleaned = _extract_code_block(stripped)
    for candidate in (cleaned, stripped):
        j_start = candidate.find("{")
        j_end = candidate.rfind("}")
        raw_json = candidate[j_start:j_end + 1] if (j_start >= 0 and j_end > j_start) else candidate
        try:
            obj = json.loads(raw_json)
            if isinstance(obj, dict) and "passed" in obj:
                qs = obj.get("questions", []) if isinstance(obj.get("questions"), list) else []
                passed = bool(obj["passed"])
                fb = str(obj.get("feedback", ""))
                return VisualQaResult(passed, qs, fb if fb else ("" if passed else "VQA checklist rejected."), tokens_used)
        except Exception:
            continue

    first_line = next((ln.strip().upper() for ln in stripped.splitlines() if ln.strip()), "")
    affirmative = bool(re.search(r"\b(YES|TRUE|PASS|PASSED)\b", first_line))
    negative = bool(re.search(r"\b(NO|FALSE|FAIL|FAILED|ERROR|MISSING|REJECT)\b", first_line))
    passed = affirmative and not negative
    return VisualQaResult(passed, [], "" if passed else stripped[:200], tokens_used)


def _inspect_png_header(png_path: str) -> Optional[Tuple[int, int, int]]:
    if not png_path or not os.path.exists(png_path):
        return None
    size = os.path.getsize(png_path)
    with open(png_path, "rb") as fp:
        hdr = fp.read(24)
    if len(hdr) < 24 or hdr[:8] != b"\x89PNG\r\n\x1a\n" or hdr[12:16] != b"IHDR":
        return None
    w, h = struct.unpack(">II", hdr[16:24])
    return int(w), int(h), int(size)


def _atomic_write_json(path: str, payload: Dict[str, Any]) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp_path = f"{path}.{os.getpid()}.{uuid.uuid4().hex[:6]}.tmp"
    with open(tmp_path, "w", encoding="utf-8") as fp:
        json.dump(payload, fp, indent=2, ensure_ascii=False)
    os.replace(tmp_path, path)


def _http_post_json_with_retry(
    url: str,
    headers: Dict[str, str],
    body_bytes: bytes,
    timeout_s: float = 90.0,
    max_retries: int = 4,
    base_delay_s: float = 0.4,
    sleep_fn: Callable[[float], None] = time.sleep,
) -> Dict[str, Any]:
    """Executes HTTP POST with bounded exponential backoff on HTTP 429 / 503."""
    last_exc: Optional[Exception] = None
    for attempt in range(max_retries + 1):
        req = urllib.request.Request(url, data=body_bytes, headers=headers, method="POST")
        try:
            with urllib.request.urlopen(req, timeout=timeout_s) as resp:
                return json.loads(resp.read().decode("utf-8"))
        except urllib.error.HTTPError as exc:
            last_exc = exc
            if exc.code in (429, 503) and attempt < max_retries:
                retry_hdr = exc.headers.get("Retry-After") if exc.headers else None
                delay: Optional[float] = None
                if retry_hdr is not None:
                    try:
                        delay = max(0.0, min(30.0, float(str(retry_hdr).strip())))
                    except ValueError:
                        delay = None
                if delay is None:
                    delay = min(15.0, base_delay_s * (2 ** attempt) + random.uniform(0.0, 0.1))
                if delay > 0.0:
                    sleep_fn(delay)
                continue
            raise
    if last_exc is not None:
        raise last_exc
    raise RuntimeError("HTTP retry loop exited unexpectedly.")


def evaluate_sensor_vqa_checklist(
    task_spec: Dict[str, Any],
    ortho_png_path: str,
    hlr_svg_path: str,
    verify_report: Dict[str, Any],
) -> VisualQaResult:
    """Deterministic 5-gate CADCodeVerify sensor verification on Ortho 2x2 PNG + TKHLR SVG."""
    questions: List[Dict[str, Any]] = []
    all_yes = True

    png_meta = _inspect_png_header(ortho_png_path)
    q1_ok = png_meta is not None and png_meta[0] >= 256 and png_meta[1] >= 256 and png_meta[2] > 800
    questions.append({
        "id": "VQA_01_ORTHO_QUAD_PNG",
        "question": "Are all 4 orthographic views rendered cleanly in the 2x2 quad sheet PNG?",
        "answer": "Yes" if q1_ok else "No",
    })
    all_yes = all_yes and q1_ok

    hlr_info = prompt_builder.inspect_hlr_svg(hlr_svg_path)
    svg_ok = bool(hlr_info["svgExists"] and hlr_info["hasVisibleStrokes"])
    has_hidden_strokes = bool(hlr_info["hasHiddenStrokes"])
    questions.append({
        "id": "VQA_02_TKHLR_SILHOUETTE",
        "question": "Does the OCCT TKHLR vector projection contain valid visible silhouette strokes?",
        "answer": "Yes" if svg_ok else "No",
    })
    all_yes = all_yes and svg_ok

    vol_ok = float(verify_report.get("totalVolumeMm3", 0.0)) > 1.0 and bool(verify_report.get("geometryValid", False))
    questions.append({
        "id": "VQA_03_MANIFOLD_SOLID_INTENT",
        "question": "Is the resulting 3D solid closed, watertight, and consistent with the requested feature topology?",
        "answer": "Yes" if vol_ok else "No",
    })
    all_yes = all_yes and vol_ok

    if task_spec.get("require_hidden_lines", False):
        questions.append({
            "id": "VQA_04_INTERNAL_BORE_OR_CAVITY",
            "question": "Are internal holes/cavities visible as dashed hidden lines in TKHLR projection?",
            "answer": "Yes" if has_hidden_strokes else "No",
        })
        all_yes = all_yes and has_hidden_strokes

    focus_handles = [str(h).strip() for h in task_spec.get("focus_handles", []) if str(h).strip()]
    if focus_handles:
        placed_som = set(str(h) for h in verify_report.get("placedSomHandles", []))
        if task_spec.get("require_focus_som", False):
            som_ok = bool(placed_som.intersection(focus_handles))
        else:
            focus_bodies = {h.split(".", 1)[0] for h in focus_handles if h.upper().startswith(("B", "T", "SM"))}
            som_ok = bool(placed_som.intersection(focus_handles)) or (
                bool(placed_som)
                and (
                    not focus_bodies
                    or any(s.split(".", 1)[0] in focus_bodies for s in placed_som)
                )
            )
        questions.append({
            "id": "VQA_05_ROI_SOM_LABELS",
            "question": f"Are requested focus handles {focus_handles} visibly labeled with Set-of-Mark pills?",
            "answer": "Yes" if som_ok else "No",
        })
        all_yes = all_yes and som_ok

    return VisualQaResult(
        passed=all_yes,
        questions=questions,
        feedback="" if all_yes else "Visual QA failed on orthographic PNG or TKHLR SVG verification.",
        tokens_used=120,
    )


class BaseCadAiProvider:
    model_id: str = "base"

    def generate_candidates(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        n_candidates: int = 1,
        repair_feedback: Optional[Dict[str, Any]] = None,
    ) -> List[CandidateProposal]:
        raise NotImplementedError

    def visual_qa_verify(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        ortho_png_path: str,
        hlr_svg_path: str,
        verify_report: Dict[str, Any],
    ) -> VisualQaResult:
        raise NotImplementedError


class MockDeterministicProvider(BaseCadAiProvider):
    """100% offline deterministic provider for CI Track B1, self-repair tests, and offline Ctrl+K Co-Pilot."""

    def __init__(self, model_id: str = "mock-deterministic") -> None:
        self.model_id = model_id

    def _synthesize_from_nl_prompt(self, prompt: str, snapshot: Dict[str, Any]) -> str:
        low = prompt.lower()
        wing = snapshot.get("brepWingedGraph", {})
        sel = snapshot.get("globalAndScan", {}).get("activeUserSelection", [])

        if ("fillet" in low or "bo tròn" in low or "bo cạnh" in low) and "B1" in wing:
            edges = wing["B1"].get("edges", [])
            cand_edges = [s["handle"] for s in sel if ".E" in s.get("handle", "")]
            if not cand_edges:
                cand_edges = [e["id"] for e in edges if e.get("convexity") == "Convex" and e.get("lenMm", 0) >= 8.0][:2]
            if cand_edges:
                r_match = re.search(r"r\s*=?\s*(\d+(?:\.\d+)?)", low)
                r_val = float(r_match.group(1)) if r_match else 3.0
                return f"ws.fillet(edges={cand_edges!r}, radius={r_val})\n"

        if any(k in low for k in ("sub-d", "subd", "fairing", "vỏ xe", "yếm xe", "shrink wrap", "shrink_wrap", "cowl", "fender", "surface shell")):
            return (
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=240.0, size_y=180.0, nx=8, ny=6, bulge=20.0, name='SubDFairing')\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            )

        if any(k in low for k in ("sheet metal", "sheet-metal", "kim loại tấm", "press-brake", "chấn", "edge flange", "bẻ mép", "u-channel", "hem", "jog")):
            return (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=120.0, height=70.0, rule='SS400-2.0-V16', name='SheetMetalBracket')\n"
                "ws.edge_flange(part=sm, edges=[0, 2], length=30.0, angle=90.0, position='MaterialInside')\n"
                "ws.normal_cut(part=sm, center=(60.0, 35.0), radius=5.0, kind='Circle', host_flange=0)\n"
                "ws.laser_etch(part=sm, text='SM-AI01', origin=(25.0, 35.0), text_height=6.0, host_flange=0)\n"
            )

        if "ống" in low or "tube" in low or "notch" in low or "roll cage" in low:
            return (
                "t1 = ws.bent_tube(pi_points=[(-260.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 260.0, 0.0)],\n"
                "                  od=48.3, wall=3.0, clr=110.0, min_clamp=70.0, role='MainHoop', name='MainHoop')\n"
                "t2 = ws.cut_weld_tube(start=(-130.0, 0.0, 0.0), end=(-130.0, 200.0, 0.0),\n"
                "                      od=38.0, wall=2.5, role='CrossBar', name='CrossBrace')\n"
                "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)\n"
                "ws.corner_gusset(tube_a=t1, tube_b=t2, leg=75.0, thickness=4.0, weld_gap=1.0, hole_dia=20.0)\n"
            )

        if "slot" in low or "rãnh" in low:
            return (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w='130 mm', h='80 mm', fillet_r=8.0)\n"
                "    sk.slot((-32.0, 0.0), (32.0, 0.0), width=11.0)\n"
                "ws.extrude(sk, depth='6 mm', name='SlottedBracketPlate')\n"
            )

        th_match = re.search(r"(\d+(?:\.\d+)?)\s*mm", low)
        thickness = float(th_match.group(1)) if th_match and 2.0 <= float(th_match.group(1)) <= 30.0 else 8.0
        support = "'XY'"
        for s in sel:
            h = s.get("handle", "")
            if ".F" in h:
                support = repr(h)
                break
        return (
            f"with ws.sketch(support={support}) as sk:\n"
            "    sk.center_rect((0.0, 0.0), w='120 mm', h='80 mm', fillet_r=8.0)\n"
            "    for sx in (-1, 1):\n"
            "        for sy in (-1, 1):\n"
            "            sk.circle((sx * 42.0, sy * 24.0), dia=10.5)\n"
            f"ws.extrude(sk, depth='{thickness} mm', name='FlangeBracket')\n"
        )

    def generate_candidates(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        n_candidates: int = 1,
        repair_feedback: Optional[Dict[str, Any]] = None,
    ) -> List[CandidateProposal]:
        if repair_feedback is None and task_spec.get("faulty_initial_tubescript"):
            return [
                CandidateProposal(
                    kind="tubescript",
                    payload=task_spec["faulty_initial_tubescript"],
                    rationale="Initial unverified candidate prior to DFM feedback.",
                    prompt_tokens=180,
                    completion_tokens=95,
                )
            ]

        if repair_feedback is not None and task_spec.get("faulty_initial_tubescript"):
            script = str(repair_feedback.get("failedTubeScript") or task_spec["faulty_initial_tubescript"])
            diag_codes = {d.get("code", "") for d in repair_feedback.get("diagnostics", [])}
            diag_text = " ".join(
                f"{d.get('code', '')} {d.get('message', '')}" for d in repair_feedback.get("diagnostics", [])
            ).upper()
            dfm = repair_feedback.get("dfmSummary", {})
            if (
                "OuterDiameter" in script
                or float(repair_feedback.get("maxLaserInnerPenetrationMm", dfm.get("maxLaserInnerPenetrationMm", 0.0))) > 1e-4
                or "LASER" in diag_text
            ):
                script = script.replace("OuterDiameter", "InnerDiameter")
            if (
                int(repair_feedback.get("bentTubeViolationCount", dfm.get("bentTubeViolationCount", 0))) > 0
                or any(k in diag_text for k in ("CLAMP", "STRAIGHT", "CLR", "TANGENT", "OVERLAP"))
                or any("CLAMP" in c for c in diag_codes)
            ):
                script = re.sub(r"min_clamp\s*=\s*\d+(?:\.\d+)?", "min_clamp=60.0", script)
                script = script.replace("(-90.0, 0.0, 0.0)", "(-280.0, 0.0, 0.0)")
            if "WARN_MIN_FLANGE_VDIE" in diag_codes or "MIN_FLANGE_VDIE" in diag_text:
                req_min = 12.0
                for d in repair_feedback.get("diagnostics", []):
                    if d.get("code") == "WARN_MIN_FLANGE_VDIE":
                        det = d.get("details") or {}
                        req_min = max(req_min, float(det.get("requiredValueMm", 11.2)))
                safe_len = round(max(15.0, req_min + 3.0), 1)
                def _fix_short_len(m: re.Match[str]) -> str:
                    cur = float(m.group(1))
                    return f"length={safe_len}" if cur < req_min else m.group(0)
                script = re.sub(r"length\s*=\s*(\d+(?:\.\d+)?)", _fix_short_len, script)
            if (
                "WARN_HOLE_TO_BEND" in diag_codes
                or "WARN_SLOT_TO_BEND" in diag_codes
                or "HOLE_TO_BEND" in diag_text
                or "SLOT_TO_BEND" in diag_text
            ):
                def _shift_cut_center(m: re.Match[str]) -> str:
                    cx, cy = float(m.group(1)), float(m.group(2))
                    nx = max(cx + 22.0, 45.0) if cx < 25.0 else (min(cx - 22.0, 55.0) if cx > 75.0 else cx)
                    ny = max(cy + 18.0, 30.0) if cy < 20.0 else (min(cy - 18.0, 35.0) if cy > 45.0 else cy)
                    return f"center=({nx:.1f}, {ny:.1f})"
                script = re.sub(r"center\s*=\s*\(\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)\s*\)", _shift_cut_center, script)
            if "WARN_MISSING_RELIEF" in diag_codes or "MISSING_RELIEF" in diag_text:
                script = script.replace("auto_relief=False", "auto_relief=True")
                script = re.sub(r"forced_relief_depth\s*=\s*\d+(?:\.\d+)?", "forced_relief_depth=5.0", script)
            if "ERR_FLAT_SELF_INTERSECTION" in diag_codes or "FLAT_SELF_INTERSECTION" in diag_text:
                script = script.replace("auto_miter=False", "auto_miter=True")
                script = re.sub(r"miter_gap\s*=\s*\d+(?:\.\d+)?", "miter_gap=1.0", script)
            if (
                "ERR_KEEPOUT_COLLISION" in diag_codes
                or "WARN_KEEPOUT_CLEARANCE" in diag_codes
                or "KEEPOUT" in diag_text
            ):
                m_thk = re.search(r"thickness\s*=\s*(\d+(?:\.\d+)?)", script)
                thk_arg = f", include_thickness=True, inward_thickness={float(m_thk.group(1)):.2f}" if m_thk else ""
                if "auto_push_out" not in script:
                    m_var = re.search(r"([a-zA-Z_][a-zA-Z0-9_]*)\s*=\s*ws\.(?:subd_primitive|subd_offset_wrap|auto_quad_wrap|subd_loft)\(", script)
                    sf_arg = f"feature={m_var.group(1)}, " if m_var else ""
                    m_clr = re.search(r"min_clearance\s*=\s*(\d+(?:\.\d+)?)", script)
                    clr_val = float(m_clr.group(1)) if m_clr else 15.0
                    push_line = f"ws.auto_push_out({sf_arg}min_clearance={clr_val:.1f}{thk_arg}, smooth_weight=0.15, max_iterations=16)\n"
                    if "ws.subd_thicken(" in script:
                        script = script.replace("ws.subd_thicken(", push_line + "ws.subd_thicken(", 1)
                    else:
                        script = script.rstrip() + "\n" + push_line
                else:
                    def _bump_push(m: re.Match[str]) -> str:
                        body = m.group(1)
                        mc = re.search(r"min_clearance\s*=\s*(\d+(?:\.\d+)?)", body)
                        if mc:
                            body = re.sub(r"min_clearance\s*=\s*\d+(?:\.\d+)?", f"min_clearance={float(mc.group(1)) + 1.5:.1f}", body, count=1)
                        if "smooth_weight" in body:
                            body = re.sub(r"smooth_weight\s*=\s*\d+(?:\.\d+)?", "smooth_weight=0.05", body, count=1)
                        if thk_arg and "inward_thickness" not in body:
                            body = body.rstrip() + thk_arg
                        return f"ws.auto_push_out({body})"
                    script = re.sub(r"ws\.auto_push_out\(([^)]*)\)", _bump_push, script, count=1)
            if "ERR_BOSS_BREACHED_OUTER_SKIN" in diag_codes or "BREACHED_OUTER_SKIN" in diag_text:
                script = re.sub(r"embed\s*=\s*\d+(?:\.\d+)?", "embed=0.15", script)
            if "ERR_SUBD_SELF_INTERSECT" in diag_codes or "SUBD_SELF_INTERSECT" in diag_text:
                script = script.replace("inject_fold=True", "inject_fold=False")
            return [
                CandidateProposal(
                    kind="tubescript",
                    payload=script,
                    rationale=f"Repaired DFM violations from diagnostics: {sorted(diag_codes)}",
                    prompt_tokens=240,
                    completion_tokens=100,
                )
            ]

        synths = task_spec.get("mock_step_synthesizers")
        if isinstance(synths, list) and synths:
            step_idx = int(task_spec.get("current_step_index", 0))
            fn = synths[min(step_idx, len(synths) - 1)]
            out_payload = fn(snapshot, snapshot.get("analyticObservations", {}))
            if isinstance(out_payload, dict) and "ops" in out_payload:
                return [CandidateProposal("transaction", out_payload, f"Step {step_idx + 1} canonical transaction.", 170, 90)]
            return [CandidateProposal("tubescript", str(out_payload), f"Step {step_idx + 1} TubeScript.", 170, 90)]

        if "canonical_transaction" in task_spec:
            cands = [
                CandidateProposal(
                    kind="transaction",
                    payload=task_spec["canonical_transaction"],
                    rationale="Canonical deterministic transaction.",
                    prompt_tokens=160,
                    completion_tokens=90,
                )
            ]
            if n_candidates >= 2 and "suboptimal_transaction" in task_spec:
                cands.insert(
                    0,
                    CandidateProposal(
                        kind="transaction",
                        payload=task_spec["suboptimal_transaction"],
                        rationale="Lower-reward candidate for Best-of-N ranking.",
                        prompt_tokens=160,
                        completion_tokens=85,
                    ),
                )
            return cands

        if "canonical_tubescript" in task_spec:
            cands = [
                CandidateProposal(
                    kind="tubescript",
                    payload=task_spec["canonical_tubescript"],
                    rationale="Canonical TubeScript macro.",
                    prompt_tokens=150,
                    completion_tokens=80,
                )
            ]
            if n_candidates >= 2 and "suboptimal_tubescript" in task_spec:
                cands.insert(
                    0,
                    CandidateProposal(
                        kind="tubescript",
                        payload=task_spec["suboptimal_tubescript"],
                        rationale="Suboptimal candidate for Best-of-N selection.",
                        prompt_tokens=150,
                        completion_tokens=75,
                    ),
                )
            return cands

        prompt = str(task_spec.get("prompt", "Create mounting flange bracket"))
        synthesized = self._synthesize_from_nl_prompt(prompt, snapshot)
        return [
            CandidateProposal(
                kind="tubescript",
                payload=synthesized,
                rationale="Synthesized parametric TubeScript from workspace snapshot & selection.",
                prompt_tokens=210,
                completion_tokens=110,
            )
        ]

    def visual_qa_verify(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        ortho_png_path: str,
        hlr_svg_path: str,
        verify_report: Dict[str, Any],
    ) -> VisualQaResult:
        _ = snapshot
        return evaluate_sensor_vqa_checklist(task_spec, ortho_png_path, hlr_svg_path, verify_report)


class AntigravityBridgeProvider(BaseCadAiProvider):
    """Queue-backed Live Spatial Co-Pilot provider bridging TubeCAD.exe <-> active Antigravity session."""

    def __init__(self, model_id: str = "antigravity-bridge", queue_dir: str = "", timeout_s: float = 0.0) -> None:
        self.model_id = model_id
        if queue_dir:
            self.queue_dir = os.path.abspath(queue_dir)
        elif os.environ.get("TUBECAD_COPILOT_QUEUE_DIR"):
            self.queue_dir = os.path.abspath(os.environ["TUBECAD_COPILOT_QUEUE_DIR"])
        else:
            repo_root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
            self.queue_dir = os.path.join(repo_root, "debug_output", "copilot_queue")
        self.timeout_s = timeout_s if timeout_s > 0.0 else float(os.environ.get("TUBECAD_BRIDGE_TIMEOUT_S", "180.0"))

    def generate_candidates(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        n_candidates: int = 1,
        repair_feedback: Optional[Dict[str, Any]] = None,
    ) -> List[CandidateProposal]:
        clean_spec = prompt_builder.sanitize_task_spec_for_llm(task_spec)
        sys_prompt = prompt_builder.build_system_prompt()
        user_prompt = prompt_builder.build_user_prompt(clean_spec, snapshot, repair_feedback=repair_feedback)

        req_id = f"req_{int(time.time() * 1000)}_{uuid.uuid4().hex[:8]}"
        pending_path = os.path.join(self.queue_dir, "pending", f"{req_id}.json")
        resp_path = os.path.join(self.queue_dir, "responses", f"{req_id}.json")
        completed_dir = os.path.join(self.queue_dir, "completed")
        os.makedirs(os.path.dirname(resp_path), exist_ok=True)
        os.makedirs(completed_dir, exist_ok=True)

        req_payload = {
            "requestId": req_id,
            "createdAtUtc": datetime.now(timezone.utc).isoformat(),
            "sidecarPid": os.getpid(),
            "expiresAtEpoch": round(time.time() + self.timeout_s, 3),
            "modelId": self.model_id,
            "nCandidates": max(1, int(n_candidates)),
            "taskSpec": clean_spec,
            "snapshot": snapshot,
            "repairFeedback": repair_feedback,
            "systemPrompt": sys_prompt,
            "userPrompt": user_prompt,
        }
        _atomic_write_json(pending_path, req_payload)

        deadline = time.monotonic() + self.timeout_s
        resp_data: Optional[Dict[str, Any]] = None
        try:
            while time.monotonic() < deadline:
                if os.path.exists(resp_path):
                    try:
                        with open(resp_path, "r", encoding="utf-8") as fp:
                            resp_data = json.load(fp)
                        if os.path.exists(pending_path):
                            try:
                                os.replace(pending_path, os.path.join(completed_dir, f"{req_id}_req.json"))
                            except OSError:
                                pass
                        break
                    except (OSError, json.JSONDecodeError):
                        pass
                time.sleep(0.05)
        finally:
            if resp_data is None and os.path.exists(pending_path):
                try:
                    os.replace(pending_path, os.path.join(completed_dir, f"{req_id}_expired.json"))
                except OSError:
                    pass

        if resp_data is None:
            raise TimeoutError(
                f"Antigravity Live Bridge timed out after {self.timeout_s:.0f}s waiting for '{resp_path}'."
            )

        if os.path.exists(resp_path):
            try:
                os.replace(resp_path, os.path.join(completed_dir, f"{req_id}_resp.json"))
            except OSError:
                pass

        raw_candidates: List[str] = []
        if isinstance(resp_data.get("candidates"), list):
            raw_candidates = [str(c) for c in resp_data["candidates"] if str(c).strip()]
        elif resp_data.get("tubescript"):
            raw_candidates = [str(resp_data["tubescript"])]

        if not raw_candidates:
            raise RuntimeError(f"Antigravity Bridge response '{req_id}' contained no TubeScript candidates.")

        est_pt = int(resp_data.get("promptTokens", max(1, (len(sys_prompt) + len(user_prompt)) // 4)))
        out: List[CandidateProposal] = []
        for idx, code_txt in enumerate(raw_candidates):
            clean_code = _extract_code_block(code_txt)
            est_ct = int(resp_data.get("completionTokens", max(1, len(clean_code) // 4)))
            out.append(
                CandidateProposal(
                    kind="tubescript",
                    payload=clean_code,
                    rationale=str(resp_data.get("rationale", "Antigravity Live Bridge TubeScript")),
                    prompt_tokens=est_pt if idx == 0 else 0,
                    completion_tokens=est_ct,
                )
            )
        return out

    def visual_qa_verify(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        ortho_png_path: str,
        hlr_svg_path: str,
        verify_report: Dict[str, Any],
    ) -> VisualQaResult:
        clean_spec = prompt_builder.sanitize_task_spec_for_llm(task_spec)
        res = evaluate_sensor_vqa_checklist(clean_spec, ortho_png_path, hlr_svg_path, verify_report)
        completed_dir = os.path.join(self.queue_dir, "completed")
        os.makedirs(completed_dir, exist_ok=True)
        audit_path = os.path.join(completed_dir, f"vqa_{int(time.time() * 1000)}_{uuid.uuid4().hex[:6]}.json")
        _atomic_write_json(audit_path, {
            "timestampUtc": datetime.now(timezone.utc).isoformat(),
            "orthoPngPath": ortho_png_path,
            "hlrSvgPath": hlr_svg_path,
            "vqaPrompt": prompt_builder.build_vqa_prompt(
                clean_spec, snapshot, hlr_svg_path, verify_report, ortho_png_path=ortho_png_path
            ),
            "passed": res.passed,
            "questions": res.questions,
        })
        return res


class OpenAiCompatibleProvider(BaseCadAiProvider):
    """Connects to OpenAI / Local Ollama / vLLM (/v1/chat/completions) via env config (0 hardcoded keys)."""

    def __init__(self, model_id: str, base_url: str = "", api_key: str = "") -> None:
        self.model_id = model_id
        self.base_url = (base_url or os.environ.get("TUBECAD_LLM_BASE_URL", "http://localhost:11434/v1")).rstrip("/")
        self.api_key = api_key or os.environ.get("TUBECAD_LLM_API_KEY", os.environ.get("OPENAI_API_KEY", ""))

    def _chat_post(self, messages: List[Dict[str, Any]], temperature: float = 0.2) -> Tuple[str, int, int]:
        url = f"{self.base_url}/chat/completions"
        headers = {"Content-Type": "application/json"}
        if self.api_key:
            headers["Authorization"] = f"Bearer {self.api_key}"
        body = json.dumps({"model": self.model_id, "messages": messages, "temperature": temperature}).encode("utf-8")
        data = _http_post_json_with_retry(url, headers=headers, body_bytes=body, timeout_s=90.0)
        choice = data["choices"][0]["message"]["content"]
        usage = data.get("usage", {})
        return choice, int(usage.get("prompt_tokens", 0)), int(usage.get("completion_tokens", 0))

    def generate_candidates(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        n_candidates: int = 1,
        repair_feedback: Optional[Dict[str, Any]] = None,
    ) -> List[CandidateProposal]:
        sys_msg = prompt_builder.build_system_prompt()
        user_txt = prompt_builder.build_user_prompt(task_spec, snapshot, repair_feedback=repair_feedback)
        proposals: List[CandidateProposal] = []
        for i in range(max(1, n_candidates)):
            txt, pt, ct = self._chat_post(
                [{"role": "system", "content": sys_msg}, {"role": "user", "content": user_txt}],
                temperature=0.1 if i == 0 else 0.4,
            )
            proposals.append(_proposal_from_llm_text(txt, "LLM TubeScript", pt, ct))
        return proposals

    def visual_qa_verify(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        ortho_png_path: str,
        hlr_svg_path: str,
        verify_report: Dict[str, Any],
    ) -> VisualQaResult:
        vqa_prompt = prompt_builder.build_vqa_prompt(
            task_spec, snapshot, hlr_svg_path, verify_report, ortho_png_path=ortho_png_path
        )
        content: List[Dict[str, Any]] = [{"type": "text", "text": vqa_prompt}]
        if ortho_png_path and os.path.exists(ortho_png_path):
            with open(ortho_png_path, "rb") as fp:
                b64 = base64.b64encode(fp.read()).decode("ascii")
            content.append({"type": "image_url", "image_url": {"url": f"data:image/png;base64,{b64}"}})
        txt, pt, ct = self._chat_post([{"role": "user", "content": content}], temperature=0.0)
        return _parse_vqa_llm_verdict(txt, pt + ct, ortho_png_path)


class GeminiProvider(BaseCadAiProvider):
    """Connects to Google Gemini REST API via x-goog-api-key HTTP header (0 URL query keys, 0 hardcoded keys)."""

    def __init__(self, model_id: str = "gemini-2.5-pro", api_key: str = "", base_url: str = "") -> None:
        clean_id = model_id.split(":", 1)[1].strip() if model_id.lower().startswith("gemini:") else model_id.strip()
        self.model_id = clean_id or "gemini-2.5-pro"
        self.base_url = (base_url or os.environ.get("GEMINI_API_BASE_URL", "https://generativelanguage.googleapis.com")).rstrip("/")
        self.api_key = api_key or os.environ.get("GEMINI_API_KEY", "")
        if not self.api_key:
            raise RuntimeError("GEMINI_API_KEY environment variable is required for GeminiProvider.")

    def _generate(self, parts: List[Dict[str, Any]], system_instruction: str = "") -> Tuple[str, int]:
        url = f"{self.base_url}/v1beta/models/{self.model_id}:generateContent"
        headers = {
            "Content-Type": "application/json",
            "x-goog-api-key": self.api_key,
        }
        payload: Dict[str, Any] = {"contents": [{"parts": parts}]}
        if system_instruction:
            payload["systemInstruction"] = {"parts": [{"text": system_instruction}]}
        body = json.dumps(payload).encode("utf-8")
        try:
            data = _http_post_json_with_retry(url, headers=headers, body_bytes=body, timeout_s=90.0)
        except Exception as exc:
            msg = str(exc)
            if self.api_key and self.api_key in msg:
                msg = msg.replace(self.api_key, "[REDACTED]")
            raise RuntimeError(f"Gemini API request failed: {msg}") from None
        cands = data.get("candidates") if isinstance(data, dict) else None
        if not isinstance(cands, list) or not cands:
            raise RuntimeError(f"Gemini response contained no candidates: {str(data)[:240]}")
        resp_parts = cands[0].get("content", {}).get("parts", [])
        if not isinstance(resp_parts, list) or not resp_parts:
            reason = cands[0].get("finishReason", "UNKNOWN")
            raise RuntimeError(f"Gemini candidate contained no content parts (finishReason={reason}).")
        non_thought = [
            str(p["text"]) for p in resp_parts
            if isinstance(p, dict) and "text" in p and not p.get("thought")
        ]
        all_texts = non_thought or [
            str(p["text"]) for p in resp_parts if isinstance(p, dict) and "text" in p
        ]
        if not all_texts:
            raise RuntimeError("Gemini candidate parts contained no text.")
        text = "\n".join(all_texts)
        tok = int(data.get("usageMetadata", {}).get("totalTokenCount", 0))
        return text, tok

    def generate_candidates(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        n_candidates: int = 1,
        repair_feedback: Optional[Dict[str, Any]] = None,
    ) -> List[CandidateProposal]:
        sys_msg = prompt_builder.build_system_prompt()
        user_txt = prompt_builder.build_user_prompt(task_spec, snapshot, repair_feedback=repair_feedback)
        out: List[CandidateProposal] = []
        for _ in range(max(1, n_candidates)):
            txt, tok = self._generate([{"text": user_txt}], system_instruction=sys_msg)
            out.append(_proposal_from_llm_text(txt, "Gemini TubeScript", tok, 0))
        return out

    def visual_qa_verify(
        self,
        task_spec: Dict[str, Any],
        snapshot: Dict[str, Any],
        ortho_png_path: str,
        hlr_svg_path: str,
        verify_report: Dict[str, Any],
    ) -> VisualQaResult:
        vqa_prompt = prompt_builder.build_vqa_prompt(
            task_spec, snapshot, hlr_svg_path, verify_report, ortho_png_path=ortho_png_path
        )
        parts: List[Dict[str, Any]] = [{"text": vqa_prompt}]
        if ortho_png_path and os.path.exists(ortho_png_path):
            with open(ortho_png_path, "rb") as fp:
                parts.append({"inline_data": {"mime_type": "image/png", "data": base64.b64encode(fp.read()).decode("ascii")}})
        txt, tok = self._generate(parts)
        return _parse_vqa_llm_verdict(txt, tok, ortho_png_path)


def create_provider(model_spec: str = "mock-deterministic") -> BaseCadAiProvider:
    m = (model_spec or "mock-deterministic").strip()
    low = m.lower()
    if low in ("mock", "mock-deterministic", "deterministic", "offline"):
        return MockDeterministicProvider(model_id=m)
    if low == "antigravity-bridge" or low == "antigravity" or low.startswith("antigravity:"):
        return AntigravityBridgeProvider(model_id=m)
    if low.startswith("gemini:") or low.startswith("gemini"):
        actual_gemini = m.split(":", 1)[1].strip() if ":" in m else m
        return GeminiProvider(model_id=actual_gemini or "gemini-2.5-pro")
    if ":" in m and m.split(":", 1)[0].lower() in ("openai", "ollama", "vllm"):
        _, actual_model = m.split(":", 1)
        return OpenAiCompatibleProvider(model_id=actual_model.strip())
    return OpenAiCompatibleProvider(model_id=m)
