#!/usr/bin/env python3
"""D5 Loopback HTTP Verification for Python GeminiProvider + SidecarOrchestrator Self-Measure + VerifierLoop."""

from __future__ import annotations

import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
import sys
import threading
from typing import Any, Dict, List

THIS_DIR = os.path.dirname(os.path.abspath(__file__))
SIDECAR_ROOT = os.path.abspath(os.path.join(THIS_DIR, ".."))
REPO_ROOT = os.path.abspath(os.path.join(SIDECAR_ROOT, "..", ".."))
sys.path.insert(0, SIDECAR_ROOT)

from tubecad_sidecar import GeminiProvider, McpWorkerPool, SidecarOrchestrator


def run_gemini_loopback_suite(worker_exe: str) -> int:
    secret_key = "AIzaSy-TEST-LOOPBACK-DO-NOT-LEAK-98765"
    state: Dict[str, Any] = {
        "requests": [],
        "turn": 0,
        "fail_403": False,
    }

    class MockGeminiHandler(BaseHTTPRequestHandler):
        def log_message(self, format: str, *args: Any) -> None:
            return

        def do_POST(self) -> None:
            length = int(self.headers.get("Content-Length", "0"))
            raw = self.rfile.read(length) if length > 0 else b"{}"
            body = json.loads(raw.decode("utf-8"))
            state["requests"].append({
                "path": self.path,
                "headers": {k.lower(): v for k, v in self.headers.items()},
                "body": body,
            })

            if state["fail_403"]:
                self.send_response(403)
                self.send_header("Content-Type", "application/json")
                self.end_headers()
                self.wfile.write(json.dumps({"error": {"message": f"Invalid key {secret_key}"}}).encode("utf-8"))
                return

            turn = state["turn"]
            state["turn"] += 1

            # Turn 0: HTTP 503 transient outage -> must retry!
            if turn == 0:
                self.send_response(503)
                self.send_header("Retry-After", "0")
                self.end_headers()
                self.wfile.write(b'{"error":"overloaded"}')
                return

            # Turn 1: HTTP 429 rate limit -> must retry!
            if turn == 1:
                self.send_response(429)
                self.send_header("Retry-After", "0")
                self.end_headers()
                self.wfile.write(b'{"error":"rate_limited"}')
                return

            # Turn 2: Self-Measure read-only tool_call (D2)
            if turn == 2:
                reply = (
                    "```json\n"
                    '{"tool_calls": [{"tool": "cad.measure", "params": {"entityA": "B1", "entityB": "T1"}}]}\n'
                    "```"
                )
            elif turn == 3:
                # Turn 3: Final TubeScript v2 using observed measurement -> RHS Box-Cope + Auto EndCap
                user_text = body["contents"][0]["parts"][0]["text"]
                assert "cad.measure" in user_text, "Turn 3 prompt must include cad.measure observation!"
                reply = (
                    "```python\n"
                    "b = ws.cut_weld_tube(start=(0, 0, 40), end=(0, 200, 40), profile='RHS', width=60.0, height=40.0, wall=3.0, name='RhsBranch')\n"
                    "ws.notch(b, 'T1', mode='OuterDiameter', weld_gap=1.0)\n"
                    "ws.end_cap(b, at_end='Auto', thickness=4.0, name='RhsCap')\n"
                    "```"
                )
            else:
                # Turn 4+: Multimodal VQA verdict
                reply = '{"passed": true, "questions": [{"q": "RHS Box-Cope + Auto EndCap valid?", "a": true}], "feedback": "OK"}'

            resp_obj = {
                "candidates": [{"content": {"parts": [{"text": reply}]}}],
                "usageMetadata": {"totalTokenCount": 420},
            }
            payload = json.dumps(resp_obj).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)

    server = HTTPServer(("127.0.0.1", 0), MockGeminiHandler)
    port = server.server_address[1]
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()

    pool = McpWorkerPool(worker_exe, pool_size=1)
    try:
        provider = GeminiProvider(
            model_id="gemini:gemini-2.5-pro",
            api_key=secret_key,
            base_url=f"http://127.0.0.1:{port}",
        )
        orch = SidecarOrchestrator(provider=provider, worker_pool=pool, max_repair_rounds=2)

        for w in pool.workers:
            w.rpc_call("workspace.load", {})

        task_spec = {
            "id": "GEMINI_LOOPBACK_SELF_MEASURE_V2",
            "prompt": "Measure B1 to T1, then add an intersecting RHS 60x40x3 branch coped to T1 with Auto EndCap.",
            "setup_tubescript": (
                "ws.cut_weld_tube(start=(-180, 0, 40), end=(180, 0, 40), profile='RHS', width=60.0, height=40.0, wall=3.0, name='RhsHeader')\n"
                "with ws.sketch(support='XY', name='BaseSk') as sk:\n"
                "    sk.center_rect((140.0, 0.0), w=60.0, h=40.0)\n"
                "ws.extrude(sk, depth=8.0, name='BasePad')\n"
            ),
            "commit_to_worker": True,
        }
        res = orch.run_closed_loop(task_spec=task_spec, n_candidates=1)
        assert res["passed"], f"Gemini loopback closed-loop failed: {res}"
        vrep = res["verifyReport"]
        assert float(vrep.get("rewardTotal", 0.0)) >= 10.0, f"Expected rewardTotal==10.0, got {vrep}"
        assert len(state["requests"]) >= 4, f"Expected >= 4 HTTP calls (503, 429, tool_call, final, optional VQA), got {len(state['requests'])}"

        for idx_r, req in enumerate(state["requests"]):
            assert req["path"] == "/v1beta/models/gemini-2.5-pro:generateContent", f"Bad path: {req['path']}"
            assert secret_key not in req["path"], "API key must NEVER appear in URL query string!"
            assert req["headers"].get("x-goog-api-key") == secret_key, "Missing x-goog-api-key header!"
            if idx_r < 4:
                sys_inst = req["body"].get("systemInstruction", {}).get("parts", [{}])[0].get("text", "")
                assert "ws.cut_weld_tube" in sys_inst and "cad.measure" in sys_inst, "Missing v2 systemInstruction!"

        # Verify key redaction on HTTP 403 error
        state["fail_403"] = True
        redacted_ok = False
        try:
            provider._generate([{"text": "ping"}], system_instruction="sys")
        except RuntimeError as exc:
            assert secret_key not in str(exc), f"Secret leaked in exception: {exc}"
            redacted_ok = True
        assert redacted_ok, "Expected RuntimeError on 403!"

        print("[PASS] Python GeminiProvider loopback: x-goog-api-key, systemInstruction, 503/429 retry, Self-Measure -> VerifierLoop reward=10.0, key redaction")
        return 0
    finally:
        pool.close()
        server.shutdown()
        server.server_close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--worker", required=True)
    args = parser.parse_args()
    return run_gemini_loopback_suite(args.worker)


if __name__ == "__main__":
    raise SystemExit(main())
