"""Binary Content-Length MCP stdio client, multi-worker sandbox pool & Windows NamedPipe client."""

from __future__ import annotations

from collections import deque
from concurrent.futures import ThreadPoolExecutor
import json
import os
import subprocess
import threading
import time
from typing import Any, Deque, Dict, List, Optional


def encode_mcp_frame(payload: Dict[str, Any]) -> bytes:
    body = json.dumps(payload, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
    header = f"Content-Length: {len(body)}\r\n\r\n".encode("ascii")
    return header + body


def read_mcp_frame(stream: Any) -> Dict[str, Any]:
    content_length = -1
    while True:
        raw_line = stream.readline()
        if not raw_line:
            raise EOFError("MCP stream closed while awaiting header.")
        line = raw_line.decode("ascii", errors="replace").strip()
        if not line:
            if content_length >= 0:
                break
            continue
        if line.lower().startswith("content-length:"):
            content_length = int(line.split(":", 1)[1].strip())
    if content_length <= 0:
        raise ValueError(f"Invalid MCP Content-Length: {content_length}")
    buf = bytearray()
    while len(buf) < content_length:
        chunk = stream.read(content_length - len(buf))
        if not chunk:
            raise EOFError("MCP stream closed mid-frame.")
        buf.extend(chunk)
    return json.loads(buf.decode("utf-8"))


def make_worker_crash_verify_report(
    detail_msg: str,
    exit_code: Optional[int] = None,
    stderr_tail: str = "",
) -> Dict[str, Any]:
    details: Dict[str, Any] = {"workerRespawned": True}
    if exit_code is not None:
        details["exitCode"] = int(exit_code)
    if stderr_tail:
        details["stderrTail"] = stderr_tail[-1000:]
    return {
        "pha1Passed": False,
        "geometryValid": False,
        "dfmAllClear": False,
        "rewardTotal": -10.0,
        "sGeom": 0.0,
        "sDfm": 0.0,
        "sParametric": 0.0,
        "totalVolumeMm3": 0.0,
        "danglingEdgeLengthMm": 0.0,
        "selfIntersectionRatioPct": 0.0,
        "solveSpaceConflictCount": 0,
        "solveSpaceConflictIds": [],
        "danglingTopoRefCount": 0,
        "dfmSummary": {
            "bentTubeViolationCount": 0,
            "unnotchedIntersectionCount": 0,
            "maxLaserInnerPenetrationMm": 0.0,
            "minStlClearanceMm": 0.0,
            "stlCollisionCount": 0,
            "wrenchCollisionCount": 0,
            "tigBlockedJunctionCount": 0,
            "flatPlateValid": False,
            "flatPlateThicknessMm": 0.0,
        },
        "diagnostics": [
            {
                "severity": "ERROR",
                "code": "ERR_SANDBOX_WORKER_CRASH",
                "sourceId": "SandboxWorker",
                "message": f"Sandbox worker crashed or closed stdio stream during verification ({detail_msg}); worker respawned cleanly.",
                "details": details,
            }
        ],
    }


class McpStdioWorkerClient:
    """Thread-safe MCP / JSON-RPC 2.0 client over binary Content-Length stdio to tubecad_worker."""

    def __init__(
        self,
        worker_exe: str,
        project_path: str = "",
        shm_scan_name: str = "",
        rpc_timeout_s: Optional[float] = None,
    ) -> None:
        self.worker_exe = worker_exe
        self.project_path = project_path
        self.shm_scan_name = shm_scan_name
        if rpc_timeout_s is None:
            rpc_timeout_s = float(os.environ.get("TUBECAD_WORKER_RPC_TIMEOUT_S", "60.0"))
        self.rpc_timeout_s = max(0.05, float(rpc_timeout_s))
        self.respawn_count = 0
        self._lock = threading.Lock()
        self._next_id = 1
        self._proc: Any = None
        self._stderr_tail: Deque[str] = deque(maxlen=24)
        self._last_load_params: Optional[Dict[str, Any]] = None
        self._attached_shm_name: str = shm_scan_name
        self._committed_txs: List[Dict[str, Any]] = []
        self._redo_txs: List[Dict[str, Any]] = []
        with self._lock:
            self._spawn_process_locked()

    def _spawn_process_locked(self) -> None:
        cmd = [self.worker_exe, "--mode=sandbox-rpc"]
        if self.project_path:
            cmd.extend(["--project", self.project_path])
        if self.shm_scan_name:
            cmd.extend(["--shm-scan", self.shm_scan_name])
        env = os.environ.copy()
        worker_dir = os.path.dirname(os.path.abspath(self.worker_exe))
        env["PATH"] = worker_dir + os.pathsep + env.get("PATH", "")
        env["QT_PLUGIN_PATH"] = worker_dir
        proc = subprocess.Popen(
            cmd,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            bufsize=0,
            env=env,
        )
        self._proc = proc
        self._stderr_tail.clear()

        def _drain_stderr(err_pipe: Any, sink: Deque[str]) -> None:
            try:
                while True:
                    raw = err_pipe.readline()
                    if not raw:
                        break
                    txt = raw.decode("utf-8", errors="replace").rstrip("\r\n")
                    if txt:
                        sink.append(txt)
            except Exception:
                pass

        if proc.stderr is not None:
            threading.Thread(target=_drain_stderr, args=(proc.stderr, self._stderr_tail), daemon=True).start()
        self._next_id = 1
        self._raw_rpc_locked("initialize", {"clientInfo": {"name": "tubecad-ai-sidecar", "version": "1.0.0"}})

    def _terminate_dead_process_locked(self) -> Optional[int]:
        if self._proc is None:
            return None
        rc: Optional[int] = None
        try:
            if self._proc.poll() is None:
                self._proc.kill()
            rc = self._proc.wait(timeout=2.0)
        except Exception:
            rc = self._proc.poll()
        for pipe in (self._proc.stdin, self._proc.stdout, self._proc.stderr):
            if pipe is not None:
                try:
                    pipe.close()
                except Exception:
                    pass
        return rc

    def _raw_rpc_locked(self, method: str, params: Optional[Dict[str, Any]] = None) -> Dict[str, Any]:
        if self._proc is None or self._proc.stdin is None or self._proc.stdout is None:
            raise EOFError("Worker stdio pipes unavailable.")
        proc_ref = self._proc
        req_id = self._next_id
        self._next_id += 1
        frame = encode_mcp_frame({
            "jsonrpc": "2.0",
            "id": req_id,
            "method": method,
            "params": params or {},
        })
        timed_out = {"hit": False}
        watchdog: Optional[threading.Timer] = None
        if self.rpc_timeout_s > 0.0 and method != "sandbox.shutdown":
            def _on_timeout() -> None:
                timed_out["hit"] = True
                try:
                    if proc_ref.poll() is None:
                        proc_ref.kill()
                except Exception:
                    pass

            watchdog = threading.Timer(self.rpc_timeout_s, _on_timeout)
            watchdog.daemon = True
            watchdog.start()
        try:
            proc_ref.stdin.write(frame)
            proc_ref.stdin.flush()
            resp = read_mcp_frame(proc_ref.stdout)
        except (EOFError, BrokenPipeError, OSError, ValueError):
            if timed_out["hit"]:
                raise TimeoutError(f"Sandbox worker timed out after {self.rpc_timeout_s:.2f}s in '{method}'.")
            raise
        finally:
            if watchdog is not None:
                watchdog.cancel()
        if timed_out["hit"]:
            raise TimeoutError(f"Sandbox worker timed out after {self.rpc_timeout_s:.2f}s in '{method}'.")
        if "error" in resp:
            err = resp["error"]
            raise RuntimeError(f"RPC Error ({err.get('code')}): {err.get('message')}")
        return resp.get("result", {})

    def _respawn_and_restore_locked(self) -> Optional[int]:
        rc = self._terminate_dead_process_locked()
        self._spawn_process_locked()
        self.respawn_count += 1
        try:
            if self._last_load_params is not None:
                self._raw_rpc_locked("workspace.load", self._last_load_params)
            if self._attached_shm_name and (self._last_load_params is None or "sharedMemoryName" not in self._last_load_params):
                self._raw_rpc_locked("scan.attach_shared_memory", {"sharedMemoryName": self._attached_shm_name})
            for tx in self._committed_txs:
                self._raw_rpc_locked("workspace.stage_or_commit", {"transaction": tx, "stageMode": "CommitUndoable"})
        except Exception:
            self._last_load_params = None
            self._committed_txs.clear()
            self._redo_txs.clear()
            if self._proc is None or self._proc.poll() is not None:
                self._terminate_dead_process_locked()
                self._spawn_process_locked()
                self.respawn_count += 1
        return rc

    def respawn(self) -> Optional[int]:
        with self._lock:
            return self._respawn_and_restore_locked()

    def _record_state_transition_locked(self, method: str, params: Optional[Dict[str, Any]], res: Dict[str, Any]) -> None:
        eff_method = str(params.get("name", "")) if method == "tools/call" and isinstance(params, dict) else method
        eff_params = (params.get("arguments") or {}) if method == "tools/call" and isinstance(params, dict) else (params or {})
        eff_res = res.get("structuredContent", {}) if method == "tools/call" and isinstance(res, dict) else res
        if eff_method == "workspace.load":
            self._last_load_params = dict(eff_params)
            self._committed_txs.clear()
            self._redo_txs.clear()
            self._attached_shm_name = str(eff_params.get("sharedMemoryName", ""))
        elif eff_method == "scan.attach_shared_memory":
            self._attached_shm_name = str(eff_params.get("sharedMemoryName") or eff_params.get("mappingName") or "")
        elif eff_method == "workspace.stage_or_commit":
            stage_mode = str(eff_params.get("stageMode", "CommitUndoable"))
            if stage_mode.lower() != "ghostpreview" and eff_res.get("committed", True):
                tx = eff_res.get("resolvedTransaction") or eff_params.get("transaction")
                if isinstance(tx, dict):
                    self._committed_txs.append(tx)
                    self._redo_txs.clear()
        elif eff_method == "workspace.undo":
            if self._committed_txs:
                self._redo_txs.append(self._committed_txs.pop())
        elif eff_method == "workspace.redo":
            if self._redo_txs:
                self._committed_txs.append(self._redo_txs.pop())

    def initialize(self) -> Dict[str, Any]:
        return self.rpc_call("initialize", {"clientInfo": {"name": "tubecad-ai-sidecar", "version": "1.0.0"}})

    def rpc_call(self, method: str, params: Optional[Dict[str, Any]] = None) -> Dict[str, Any]:
        is_mcp_tool = (method == "tools/call" and isinstance(params, dict))
        eff_method = str(params.get("name", "")) if is_mcp_tool and isinstance(params, dict) else method
        is_verify = (eff_method == "sandbox.verify_candidate")

        with self._lock:
            if method != "sandbox.shutdown" and (self._proc is None or self._proc.poll() is not None):
                self._respawn_and_restore_locked()
            try:
                res = self._raw_rpc_locked(method, params)
            except (EOFError, BrokenPipeError, OSError, ValueError, TimeoutError) as exc:
                if method == "sandbox.shutdown":
                    raise
                err_tail = "\n".join(self._stderr_tail)
                rc = self._respawn_and_restore_locked()
                if is_verify:
                    crash_rep = make_worker_crash_verify_report(
                        f"{type(exc).__name__}: {exc}", exit_code=rc, stderr_tail=err_tail
                    )
                    if is_mcp_tool:
                        return {
                            "isError": False,
                            "structuredContent": crash_rep,
                            "content": [{"type": "text", "text": json.dumps(crash_rep, ensure_ascii=False)}],
                        }
                    return crash_rep
                if eff_method in (
                    "initialize",
                    "ping",
                    "tools/list",
                    "workspace.load",
                    "workspace.capture_snapshot",
                    "scan.query_analytic",
                    "scan.attach_shared_memory",
                ):
                    res = self._raw_rpc_locked(method, params)
                else:
                    raise
            self._record_state_transition_locked(method, params, res)
            return res

    def call_tool(self, name: str, arguments: Dict[str, Any]) -> Dict[str, Any]:
        res = self.rpc_call("tools/call", {"name": name, "arguments": arguments})
        if res.get("isError"):
            txt = ""
            for c in res.get("content", []):
                if c.get("type") == "text":
                    txt = c.get("text", "")
            raise RuntimeError(f"MCP tool '{name}' failed: {txt}")
        return res.get("structuredContent", {})

    def close(self) -> None:
        if self._proc is None:
            return
        try:
            if self._proc.poll() is None:
                self.rpc_call("sandbox.shutdown", {})
                self._proc.wait(timeout=5.0)
        except Exception:
            if self._proc is not None and self._proc.poll() is None:
                self._proc.kill()
                self._proc.wait(timeout=3.0)


class McpWorkerPool:
    """Manages K isolated tubecad_worker --mode=sandbox-rpc processes for parallel Best-of-N verification."""

    def __init__(
        self,
        worker_exe: str,
        pool_size: int = 2,
        shm_scan_name: str = "",
        rpc_timeout_s: Optional[float] = None,
    ) -> None:
        self.worker_exe = worker_exe
        self.pool_size = max(1, min(8, int(pool_size)))
        self.shm_scan_name = shm_scan_name
        self.workers: List[McpStdioWorkerClient] = [
            McpStdioWorkerClient(worker_exe, shm_scan_name=shm_scan_name, rpc_timeout_s=rpc_timeout_s)
            for _ in range(self.pool_size)
        ]

    @property
    def primary(self) -> McpStdioWorkerClient:
        return self.workers[0]

    def sync_workspace_json(self, project_json: Dict[str, Any], shm_name: str = "") -> None:
        eff_shm = shm_name or self.shm_scan_name
        for w in self.workers:
            args: Dict[str, Any] = {}
            if project_json:
                args["projectJson"] = project_json
            if eff_shm:
                args["sharedMemoryName"] = eff_shm
            w.rpc_call("workspace.load", args)

    def verify_candidates_parallel(
        self,
        candidates: List[Dict[str, Any]],
        baseline_project_json: Optional[Dict[str, Any]] = None,
        verify_options: Optional[Dict[str, Any]] = None,
    ) -> List[Dict[str, Any]]:
        if baseline_project_json is not None:
            self.sync_workspace_json(baseline_project_json)

        def _eval_one(idx_tx: Any) -> Dict[str, Any]:
            idx, tx = idx_tx
            worker = self.workers[idx % len(self.workers)]
            try:
                return worker.rpc_call(
                    "sandbox.verify_candidate",
                    {"transaction": tx, "verifyOptions": verify_options or {}},
                )
            except (EOFError, BrokenPipeError, OSError, ValueError, TimeoutError) as exc:
                rc = worker.respawn() if hasattr(worker, "respawn") else None
                return make_worker_crash_verify_report(f"{type(exc).__name__}: {exc}", exit_code=rc)

        with ThreadPoolExecutor(max_workers=len(self.workers)) as pool:
            return list(pool.map(_eval_one, enumerate(candidates)))

    def close(self) -> None:
        for w in self.workers:
            w.close()
        self.workers.clear()


class LocalNamedPipeRpcClient:
    """Connects to TubeCAD.exe's QLocalServer (Windows NamedPipe) using Content-Length JSON-RPC 2.0."""

    def __init__(self, pipe_name: str, timeout_s: float = 5.0) -> None:
        full_path = pipe_name if pipe_name.startswith("\\\\.\\pipe\\") else f"\\\\.\\pipe\\{pipe_name}"
        deadline = time.monotonic() + timeout_s
        last_err: Optional[Exception] = None
        self._fp = None
        while time.monotonic() < deadline:
            try:
                self._fp = open(full_path, "r+b", buffering=0)
                break
            except OSError as exc:
                last_err = exc
                time.sleep(0.05)
        if self._fp is None:
            raise RuntimeError(f"Could not connect to TubeCAD NamedPipe '{full_path}': {last_err}")
        self._next_id = 1

    def rpc_call(self, method: str, params: Optional[Dict[str, Any]] = None) -> Dict[str, Any]:
        if self._fp is None:
            raise RuntimeError("NamedPipe connection is closed.")
        req_id = self._next_id
        self._next_id += 1
        frame = encode_mcp_frame({
            "jsonrpc": "2.0",
            "id": req_id,
            "method": method,
            "params": params or {},
        })
        self._fp.write(frame)
        resp = read_mcp_frame(self._fp)
        if "error" in resp:
            err = resp["error"]
            raise RuntimeError(f"IPC Error ({err.get('code')}): {err.get('message')}")
        return resp.get("result", {})

    def close(self) -> None:
        if self._fp is not None:
            try:
                self._fp.close()
            finally:
                self._fp = None
