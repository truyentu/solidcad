// tests/Unit/test_stage4_branch2_prompt_and_bridge.cpp
// Stage 4 Branch 2 (DEC-SC-033) Quantitative TDD & Integration Suite:
//   Suite A: prompt_builder.py full spatial context (Point2CAD, Selection, ROI, DAG, BRepGraph, 5 DFM rules) + Zero-Leakage Audit
//   Suite B: Gemini x-goog-api-key header (0 URL key), HTTP 429/503 Retry/Backoff, & 2-Phase Self-Repair preserving failed TubeScript
//   Suite C: blind_eval_harness.py atomic per-task checkpointing, blind L3 multi-step + repair waves & golden_references.json IoU
//   Suite D: Live Spatial Co-Pilot Antigravity <-> TubeCAD.exe (Push CLI + Ctrl+K 'antigravity-bridge' Queue + Round-2 DFM Repair + Undo)

#include "../Support/RequireAssertions.h"

#include "app/SpatialCopilotController.h"
#include "app/SpatialCopilotOverlays.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/TubeCore/TubeDfmClearance.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/FlightRecorder.h>
#include <TubeCAD/Workspace/HlrSvgExporter.h>
#include <TubeCAD/Workspace/LocalIpcBridge.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeShell.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shell.hxx>
#include <gp_Pnt.hxx>

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUndoStack>
#include <QWidget>

#include <cassert>
#include <iostream>

using namespace TubeCAD;

namespace {

QString findRepoRoot()
{
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("CMakeLists.txt"))) &&
            QFileInfo::exists(dir.filePath(QStringLiteral("AGENTS.md")))) {
            return dir.absolutePath();
        }
        if (!dir.cdUp()) break;
    }
    return QDir::currentPath();
}

QString findWorkerExe()
{
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString cand = appDir.filePath(QStringLiteral("tubecad_worker.exe"));
    assert(QFileInfo::exists(cand));
    return cand;
}

QString findPython3Exe()
{
    const QString envPy = qEnvironmentVariable("TUBECAD_PYTHON_EXECUTABLE").trimmed();
    if (!envPy.isEmpty() && QFileInfo::exists(envPy)) return envPy;

    const QString venvPy = QDir::home().filePath(
        QStringLiteral(".gemini/antigravity/plugin_data/brand-dev-kit/inspire-venv/Scripts/python.exe"));
    if (QFileInfo::exists(venvPy)) return venvPy;

    for (const QString& name : {QStringLiteral("python"), QStringLiteral("python3")}) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty() && !found.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive)) {
            return found;
        }
    }
    return {};
}

void testSuiteA_PromptPackAndZeroLeakageAudit()
{
    std::cout << "[Branch2 Suite A] TubeScript Prompt & Context Pack + Anti-Leakage Audit..." << std::endl;
    const QString pyExe = findPython3Exe();
    assert(!pyExe.isEmpty());
    const QString repoRoot = findRepoRoot();

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString pyScript = tmpDir.filePath(QStringLiteral("verify_suite_a.py"));
    {
        QFile f(pyScript);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        f.write(R"PY(
import json
import os
import sys

repo_root = sys.argv[1]
sys.path.insert(0, os.path.join(repo_root, "tools", "tubecad-ai-sidecar"))
sys.path.insert(0, os.path.join(repo_root, "tools", "ai-eval"))

from tubecad_sidecar import prompt_builder
from tasks_l1_l2 import get_l1_tasks, get_l2_tasks
from tasks_l3_l4 import get_l3_tasks, get_l4_tasks

sys_prompt = prompt_builder.build_system_prompt()
for token in (
    "ws.sketch", "sk.center_rect", "sk.slot", "ws.extrude", "ws.cut_extrude",
    "ws.hole_wizard", "ws.bent_tube", "ws.cut_weld_tube", "ws.notch", "ws.corner_gusset",
    "B1.F", "B1.E", "InnerDiameter", "min_clamp", "DIN 3124", "TIG", "DXF",
):
    assert token in sys_prompt, f"Missing '{token}' in system prompt"

mock_snapshot = {
    "globalAndScan": {
        "scanLoaded": True,
        "scanTriangleCount": 14400,
        "worldBBoxMm": {"min": [-90.0, -90.0, 15.0], "max": [90.0, 90.0, 79.15]},
        "activeCropBoxMm": {"min": [-50.0, 0.0, 14.0], "max": [-10.0, 40.0, 42.0]},
        "activeUserSelection": [
            {"handle": "B1.F2", "category": "SolidFace", "pickedPointWorld": [0.0, 0.0, 12.0]},
            {"handle": "B1.E4", "category": "SolidEdge", "pickedPointWorld": [30.0, 0.0, 12.0]},
        ],
    },
    "analyticObservations": {
        "stud": {
            "valid": True,
            "queryType": "extract_stud",
            "originOrPointMm": [-30.0, 20.0, 15.0],
            "normalOrAxis": [0.0, 0.0, 1.0],
            "nominalDiaMm": 10.0,
            "suggestedThread": "M10",
        }
    },
    "parametricDag": {
        "rollbackIndex": -1,
        "nodes": [{"id": 1, "name": "BaseBoss", "type": "solid.extrude", "status": "OK"}],
        "activeBodies": [{"bodyHandle": "B1", "name": "BaseBoss", "volumeMm3": 12000.0}],
    },
    "brepWingedGraph": {
        "B1": {
            "faces": [{"id": "B1.F2", "surf": "Plane", "normal": [0.0, 0.0, 1.0], "areaMm2": 1200.0}],
            "edges": [{"id": "B1.E4", "curve": "Line", "convexity": "Convex", "lenMm": 40.0}],
        }
    },
}

task_sample = {
    "id": "L2_02_stud_m10_clearance_boss",
    "tier": "L2",
    "title": "Stud Collar",
    "prompt": "Build collar over M10 stud",
    "roi_box_mm": {"min": [-45.0, 5.0, 14.0], "max": [-15.0, 35.0, 55.0]},
    "focus_handles": ["B1.F2", "B1.E4"],
    "canonical_tubescript": "SECRET_CANONICAL_CODE_DO_NOT_LEAK",
    "expected_volume_mm3": 11380.4194,
    "expected_bbox_mm": {"min": [-47.0, 3.0, 40.0], "max": [-13.0, 37.0, 54.0]},
}
clean_spec = prompt_builder.sanitize_task_spec_for_llm(task_sample)
prompt_builder.assert_zero_ground_truth_leakage(clean_spec)
user_prompt = prompt_builder.build_user_prompt(clean_spec, mock_snapshot)

assert "SECRET_CANONICAL_CODE_DO_NOT_LEAK" not in user_prompt
assert "11380.4194" not in user_prompt
for ctx_token in ("extract_stud", "M10", "B1.F2", "B1.E4", "BaseBoss", "-45.0"):
    assert ctx_token in user_prompt, f"Missing spatial context token '{ctx_token}' in user_prompt"

# Verify 0% canonical answer leakage across ALL 40 tasks!
all_40 = get_l1_tasks() + get_l2_tasks("dummy.stl") + get_l3_tasks() + get_l4_tasks("dummy.stl")
assert len(all_40) == 40
pb_src = open(prompt_builder.__file__, "r", encoding="utf-8").read()
for t in all_40:
    assert t["id"] not in pb_src, f"Benchmark task ID {t['id']} leaked into prompt_builder.py!"
    s_spec = prompt_builder.sanitize_task_spec_for_llm(t)
    prompt_builder.assert_zero_ground_truth_leakage(s_spec)
    up = prompt_builder.build_user_prompt(s_spec, {"globalAndScan": {}, "parametricDag": {}, "brepWingedGraph": {}})
    if "canonical_tubescript" in t:
        canon_full = t["canonical_tubescript"].strip()
        assert canon_full not in up, f"Full canonical script leaked for {t['id']}"
        for raw_ln in canon_full.splitlines():
            ln = raw_ln.strip()
            if len(ln) > 28 and not ln.startswith("with ws.sketch(") and not ln.startswith("for "):
                assert ln not in up, f"Canonical dimension/feature line '{ln}' leaked for {t['id']}"
    assert str(t["expected_volume_mm3"]) not in up, f"Golden volume leaked for {t['id']}"

print("SUITE_A_OK")
)PY");
    }

    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.start(pyExe, {pyScript, repoRoot});
    assert(p.waitForFinished(30000));
    assert(p.exitCode() == 0);
}

void testSuiteB_HeaderAuthRetryBackoffAndFailedScriptRepair()
{
    std::cout << "[Branch2 Suite B] Gemini x-goog-api-key Header, 429/503 Retry/Backoff & Failed-Code Self-Repair..." << std::endl;
    const QString pyExe = findPython3Exe();
    assert(!pyExe.isEmpty());
    const QString workerExe = findWorkerExe();
    const QString repoRoot = findRepoRoot();

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString pyScript = tmpDir.filePath(QStringLiteral("verify_suite_b.py"));
    {
        QFile f(pyScript);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        f.write(R"PY(
import http.server
import json
import os
import sys
import threading

repo_root = sys.argv[1]
worker_exe = sys.argv[2]
sys.path.insert(0, os.path.join(repo_root, "tools", "tubecad-ai-sidecar"))

from tubecad_sidecar import McpWorkerPool, SidecarOrchestrator, create_provider

state = {
    "gemini_calls": 0,
    "gemini_urls": [],
    "gemini_api_headers": [],
    "openai_calls": 0,
    "openai_user_prompts": [],
}

class HardenedMockHandler(http.server.BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def do_POST(self):
        ln = int(self.headers.get("Content-Length", "0"))
        body = json.loads(self.rfile.read(ln).decode("utf-8"))

        if ":generateContent" in self.path:
            state["gemini_calls"] += 1
            state["gemini_urls"].append(self.path)
            state["gemini_api_headers"].append(self.headers.get("x-goog-api-key", ""))
            # Simulate transient 429 then 503 before 200 OK!
            if state["gemini_calls"] == 1:
                self.send_response(429)
                self.send_header("Retry-After", "0")
                self.end_headers()
                self.wfile.write(b'{"error": "rate_limited"}')
                return
            if state["gemini_calls"] == 2:
                self.send_response(503)
                self.send_header("Retry-After", "0")
                self.end_headers()
                self.wfile.write(b'{"error": "service_unavailable"}')
                return
            parts = body["contents"][0]["parts"]
            has_img = any("inline_data" in p for p in parts)
            if has_img:
                gem_vqa_txt = " ".join(p.get("text", "") for p in parts if "text" in p)
                assert '"pngExists": true' in gem_vqa_txt, f"Gemini VQA prompt reported pngExists=false: {gem_vqa_txt[:220]}"
            txt = "YES\nVerified 2x2 views." if has_img else (
                "```python\n"
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=70.0, h=50.0)\n"
                "ws.extrude(sk, depth=6.0, name='HeaderAuthPlate')\n"
                "```"
            )
            raw = json.dumps({"candidates": [{"content": {"parts": [{"text": txt}]}}], "usageMetadata": {"totalTokenCount": 64}}).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return

        if self.path.endswith("/chat/completions"):
            state["openai_calls"] += 1
            if state["openai_calls"] == 1:
                self.send_response(429)
                self.send_header("Retry-After", "0")
                self.end_headers()
                self.wfile.write(b'{"error": "too_many_requests"}')
                return
            msgs = body["messages"]
            last_c = msgs[-1]["content"]
            if isinstance(last_c, list):
                text_part = " ".join(c.get("text", "") for c in last_c if c.get("type") == "text")
                assert "TKHLR" in text_part, "VQA prompt missing TKHLR hidden-line context!"
                assert '"pngExists": true' in text_part, f"OpenAI VQA prompt reported pngExists=false: {text_part[:220]}"
                reply = '{"passed": true, "questions": [{"id": "VQA_01", "answer": "Yes"}], "feedback": "Clean"}'
            else:
                state["openai_user_prompts"].append(last_c)
                if "Previous attempt failed" not in last_c:
                    # Round 1 emits OuterDiameter laser gouge DFM fault!
                    reply = (
                        "```python\n"
                        "t1 = ws.cut_weld_tube(start=(-200,0,0), end=(200,0,0), od=48.3, wall=3.0, role='MainHoop', name='H1')\n"
                        "t2 = ws.cut_weld_tube(start=(0,0,0), end=(0,220,0), od=38.0, wall=2.5, role='CrossBar', name='B1')\n"
                        "ws.notch(branch=t2, header=t1, mode='OuterDiameter', weld_gap=0.0)\n"
                        "```"
                    )
                else:
                    # Verify Round-2 repair prompt contains BOTH the failed Round-1 code AND C++ DFM diagnostics!
                    assert "OuterDiameter" in last_c, "Round-2 repair prompt did NOT include failed Round-1 TubeScript!"
                    reply = (
                        "```python\n"
                        "t1 = ws.cut_weld_tube(start=(-200,0,0), end=(200,0,0), od=48.3, wall=3.0, role='MainHoop', name='H1')\n"
                        "t2 = ws.cut_weld_tube(start=(0,0,0), end=(0,220,0), od=38.0, wall=2.5, role='CrossBar', name='B1')\n"
                        "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)\n"
                        "```"
                    )
            raw = json.dumps({"choices": [{"message": {"content": reply}}], "usage": {"prompt_tokens": 90, "completion_tokens": 45}}).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return

        self.send_response(404)
        self.end_headers()

httpd = http.server.HTTPServer(("127.0.0.1", 0), HardenedMockHandler)
port = httpd.server_address[1]
threading.Thread(target=httpd.serve_forever, daemon=True).start()

pool = McpWorkerPool(worker_exe, pool_size=1)
try:
    os.environ["GEMINI_API_BASE_URL"] = f"http://127.0.0.1:{port}"
    os.environ["GEMINI_API_KEY"] = "header-only-secret-999"
    pool.primary.rpc_call("workspace.load", {})
    gem = create_provider("gemini:gemini-2.5-flash")
    gem_orch = SidecarOrchestrator(provider=gem, worker_pool=pool, max_repair_rounds=3)
    gem_res = gem_orch.run_closed_loop({"title": "Gemini Header & Retry", "prompt": "70x50x6 plate"}, n_candidates=1)
    assert gem_res["passed"] is True
    assert state["gemini_calls"] >= 4  # 429 + 503 + 200 gen + 200 VQA
    for u in state["gemini_urls"]:
        assert "key=" not in u and "header-only-secret-999" not in u, f"Leaked API key in URL: {u}"
    assert all(h == "header-only-secret-999" for h in state["gemini_api_headers"])

    os.environ["TUBECAD_LLM_BASE_URL"] = f"http://127.0.0.1:{port}/v1"
    os.environ["TUBECAD_LLM_API_KEY"] = "oa-retry-token"
    pool.primary.rpc_call("workspace.load", {})
    oa = create_provider("openai:gpt-4o-mini")
    oa_orch = SidecarOrchestrator(provider=oa, worker_pool=pool, max_repair_rounds=3)
    oa_res = oa_orch.run_closed_loop({"title": "OpenAI DFM Code Repair", "prompt": "T-junction Laser ID"}, n_candidates=1)
    assert oa_res["passed"] is True
    assert oa_res["iterationsUsed"] == 2
    assert len(state["openai_user_prompts"]) == 2
finally:
    httpd.shutdown()
    pool.close()

print("SUITE_B_OK")
)PY");
    }

    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.start(pyExe, {pyScript, repoRoot, workerExe});
    assert(p.waitForFinished(60000));
    assert(p.exitCode() == 0);
}

void testSuiteC_BlindCheckpointedEvalHarness()
{
    std::cout << "[Branch2 Suite C] Blind Checkpointed Eval Harness (0 Leakage, Multi-Step L3, Repair & Golden IoU)..." << std::endl;
    const QString pyExe = findPython3Exe();
    assert(!pyExe.isEmpty());
    const QString workerExe = findWorkerExe();
    const QString repoRoot = findRepoRoot();
    const QString harnessPy = QDir(repoRoot).filePath(QStringLiteral("tools/ai-eval/blind_eval_harness.py"));
    assert(QFileInfo::exists(harnessPy));

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString driverPy = tmpDir.filePath(QStringLiteral("verify_suite_c.py"));
    {
        QFile f(driverPy);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        f.write(R"PY(
import json
import os
import subprocess
import sys

repo_root, worker_exe, work_dir, py_exe = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
harness = os.path.join(repo_root, "tools", "ai-eval", "blind_eval_harness.py")
state_path = os.path.join(work_dir, "eval_ckpt.json")
batches_dir = os.path.join(work_dir, "batches")

# 1) Wave 1: Prepare blind prompts for 3 representative tasks (L1_01, L2_02 scan Point2CAD, L3_02 2-step)
r1 = subprocess.run(
    [py_exe, harness, "prepare", "--worker", worker_exe, "--state", state_path,
     "--out-dir", batches_dir, "--task-ids", "L1_01_sym_flange_4bolt,L2_02_stud_m10_clearance_boss,L3_02_hollow_shell_enclosure",
     "--batch-size", "2"],
    capture_output=True, text=True, check=True,
)
manifest1 = json.loads(r1.stdout)
assert manifest1["pendingPromptCount"] == 3
assert len(manifest1["batchFiles"]) == 2

combined_blind_text = ""
for bf in manifest1["batchFiles"]:
    txt = open(bf, "r", encoding="utf-8").read()
    combined_blind_text += txt
    # Strict zero-leakage checks on exported blind files!
    for forbidden in ("canonical_tubescript", "expected_volume_mm3", "expected_bbox_mm", "mock_step_synthesizers", "55192.208", "11380.4194", "56641.8581"):
        assert forbidden not in txt, f"Ground-truth token '{forbidden}' leaked into {bf}!"

# Real Point2CAD extract_stud M10 and L3_02 B1 winged topology MUST be present in blind context!
assert "extract_stud" in combined_blind_text and "M10" in combined_blind_text
assert "B1.E" in combined_blind_text and "B1.F" in combined_blind_text

# Inspect L3_02 B1 edges from state snapshot (purely from captured snapshot, NOT ground truth) to test Step 0 -> Step 1!
st = json.load(open(state_path, "r", encoding="utf-8"))
l3_snap0 = st["tasks"]["L3_02_hollow_shell_enclosure"]["lastSnapshot"]
vert_edges = [
    e["id"] for e in l3_snap0["brepWingedGraph"]["B1"]["edges"]
    if e.get("convexity") == "Convex" and abs(e.get("axis", [0, 0, 0])[2]) > 0.9
]

# Deliberately submit a syntax error on L1_01 in Wave 1 to verify Round-2 repair + checkpoint persistence!
wave1_resp = os.path.join(work_dir, "wave1_resp.json")
json.dump({
    "L1_01_sym_flange_4bolt": "ws.extrude()\n",
    "L2_02_stud_m10_clearance_boss": (
        "pl = ws.datum_plane(name='CollarPl', origin=(-30.0, 20.0, 40.0), normal=(0.0, 0.0, 1.0))\n"
        "with ws.sketch(support=pl) as sk:\n"
        "    sk.circle((0.0, 0.0), dia=34.0)\n"
        "b = ws.extrude(sk, depth=14.0, name='Collar')\n"
        "ws.hole_wizard(target_body=b, bolt_size='M10', hole_type='Simple', points=[(-30.0, 20.0, 54.0)], axis=(0,0,-1), through_all=True)\n"
    ),
    "L3_02_hollow_shell_enclosure": f"ws.fillet(edges={vert_edges!r}, radius=6.0, name='VertFillets')\n",
}, open(wave1_resp, "w", encoding="utf-8"))

subprocess.run([py_exe, harness, "ingest-candidates", "--worker", worker_exe, "--state", state_path, "--responses", wave1_resp], check=True)

# 2) Wave 2: L2_02 is already awaiting VQA/done, while L1_01 needs Round-2 repair and L3_02 advances to Step 1!
r2 = subprocess.run(
    [py_exe, harness, "prepare", "--worker", worker_exe, "--state", state_path, "--out-dir", batches_dir, "--batch-size", "5"],
    capture_output=True, text=True, check=True,
)
manifest2 = json.loads(r2.stdout)
assert manifest2["pendingPromptCount"] == 2  # L1_01 (repair round 2) + L3_02 (step 1)!

st2 = json.load(open(state_path, "r", encoding="utf-8"))
l3_snap1 = st2["tasks"]["L3_02_hollow_shell_enclosure"]["lastSnapshot"]
top_faces = [
    f["id"] for f in l3_snap1["brepWingedGraph"]["B1"]["faces"]
    if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[2] > 0.95
]

wave2_resp = os.path.join(work_dir, "wave2_resp.json")
json.dump({
    "L1_01_sym_flange_4bolt": (
        "with ws.sketch(support='XY') as sk:\n"
        "    sk.center_rect((0.0, 0.0), w=120.0, h=80.0, fillet_r=8.0)\n"
        "    for sx in (-1, 1):\n"
        "        for sy in (-1, 1):\n"
        "            sk.circle((sx * 42.0, sy * 24.0), dia=10.5)\n"
        "ws.extrude(sk, depth=6.0, name='Flange4Bolt')\n"
    ),
    "L3_02_hollow_shell_enclosure": f"ws.shell(open_faces={[top_faces[0]]!r}, thickness=3.0, name='ShellBox')\n",
}, open(wave2_resp, "w", encoding="utf-8"))

subprocess.run([py_exe, harness, "ingest-candidates", "--worker", worker_exe, "--state", state_path, "--responses", wave2_resp], check=True)

# 3) Prepare & ingest VQA verdicts
vqa_prep = subprocess.run(
    [py_exe, harness, "prepare-vqa", "--state", state_path, "--out-dir", batches_dir],
    capture_output=True, text=True, check=True,
)
vqa_manifest = json.loads(vqa_prep.stdout)
assert vqa_manifest["pendingVqaCount"] == 3
for item in vqa_manifest["items"]:
    assert os.path.exists(item["orthoPngPath"]), f"Missing rendered Ortho 2x2 PNG for {item['id']}"

vqa_resp = os.path.join(work_dir, "vqa_resp.json")
json.dump({
    tid: {"passed": True, "questions": [{"id": "VQA_01", "answer": "Yes"}], "feedback": "Verified"}
    for tid in ("L1_01_sym_flange_4bolt", "L2_02_stud_m10_clearance_boss", "L3_02_hollow_shell_enclosure")
}, open(vqa_resp, "w", encoding="utf-8"))
subprocess.run([py_exe, harness, "ingest-vqa", "--state", state_path, "--responses", vqa_resp], check=True)

# 4) Finalize report + verify Track B1 replay
out_rep = os.path.join(work_dir, "final_report.json")
out_ledger = os.path.join(work_dir, "ledger.jsonl")
subprocess.run(
    [py_exe, harness, "finalize", "--worker", worker_exe, "--state", state_path,
     "--model", "test-blind-harness", "--output", out_rep, "--ledger", out_ledger, "--verify-replay"],
    check=True,
)
rep = json.load(open(out_rep, "r", encoding="utf-8"))
assert rep["totalTasks"] == 3 and rep["passedTasks"] == 3
assert rep["trackB1ReplayPassed"] == 3
assert rep["metrics"]["syntax_and_schema_pass_at_1_pct"] == round(100.0 * 2 / 3, 2)  # L1_01 failed round 1 syntax!
assert rep["metrics"]["closed_loop_pass_at_3_pct"] == 100.0
assert rep["metrics"]["geometric_fidelity"]["mean_volumetric_iou"] >= 0.99
print("SUITE_C_OK")
)PY");
    }

    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.start(pyExe, {driverPy, repoRoot, workerExe, tmpDir.path(), pyExe});
    assert(p.waitForFinished(120000));
    assert(p.exitCode() == 0);
}

void testSuiteD_LiveCopilotAntigravityBridgePushAndPull()
{
    std::cout << "[Branch2 Suite D] Live Spatial Co-Pilot Antigravity <-> TubeCAD.exe (Push & Ctrl+K Queue)..." << std::endl;
    const QString pyExe = findPython3Exe();
    assert(!pyExe.isEmpty());
    const QString workerExe = findWorkerExe();
    const QString repoRoot = findRepoRoot();

    const QString skillFile = QDir(repoRoot).filePath(QStringLiteral(".agents/skills/tubecad-live-copilot/SKILL.md"));
    assert(QFileInfo::exists(skillFile));
    {
        QFile sf(skillFile);
        assert(sf.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString txt = QString::fromUtf8(sf.readAll());
        assert(txt.contains(QStringLiteral("name: tubecad-live-copilot")));
    }

    const QString bridgeCli = QDir(repoRoot).filePath(QStringLiteral("tools/tubecad-ai-sidecar/antigravity_bridge_cli.py"));
    assert(QFileInfo::exists(bridgeCli));

    QTemporaryDir queueDir;
    assert(queueDir.isValid());
    qputenv("TUBECAD_COPILOT_QUEUE_DIR", queueDir.path().toUtf8());
    qputenv("TUBECAD_BRIDGE_TIMEOUT_S", QByteArrayLiteral("30"));

    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument wsDoc(&partDoc);
    QUndoStack undoStack;
    QWidget viewportHost;
    viewportHost.resize(1024, 720);

    SpatialCopilotController copilot(&wsDoc, &undoStack, nullptr, &viewportHost, nullptr);
    assert(copilot.level() == Workspace::CopilotLevel::L0_Offline);
    assert(!copilot.ipcBridge()->isListening());

    // Verify Ctrl+K palette contains "Antigravity (Live Bridge)" -> "antigravity-bridge"
    assert(copilot.ctrlKPaletteWidget() != nullptr);
    assert(copilot.ctrlKPaletteWidget()->selectModelSpec(QStringLiteral("antigravity-bridge")));
    assert(copilot.ctrlKPaletteWidget()->selectedModelSpec() == QStringLiteral("antigravity-bridge"));

    // 1) Direction 1 — PUSH (Antigravity -> TubeCAD.exe):
    copilot.setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);
    assert(copilot.ipcBridge()->isListening());
    const QString sessionManifest = QDir(queueDir.path()).filePath(QStringLiteral("live_session.json"));
    assert(QFileInfo::exists(sessionManifest));

    // 1a) Pushing a DFM-violating OuterDiameter notch MUST be blocked by C++ VerifierLoop (0 ghost staged!)
    {
        QProcess badPush;
        badPush.start(pyExe, {
            bridgeCli, QStringLiteral("push"),
            QStringLiteral("--pipe"), copilot.ipcBridge()->serverName(),
            QStringLiteral("--worker"), workerExe,
            QStringLiteral("--intent"), QStringLiteral("Bad Gouging Notch"),
            QStringLiteral("--tubescript"),
            QStringLiteral(
                "t1 = ws.cut_weld_tube(start=(-180,0,0), end=(180,0,0), od=48.3, wall=3.0, role='MainHoop', name='H')\n"
                "t2 = ws.cut_weld_tube(start=(0,0,0), end=(0,200,0), od=38.0, wall=2.5, role='CrossBar', name='B')\n"
                "ws.notch(branch=t2, header=t1, mode='OuterDiameter', weld_gap=0.0)\n")
        });
        QElapsedTimer badTimer;
        badTimer.start();
        while (!badPush.waitForFinished(25) && badTimer.elapsed() < 30000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        assert(badPush.state() == QProcess::NotRunning);
        assert(badPush.exitCode() != 0);
        assert(!copilot.hasActiveGhostPreview());
    }

    // 1b) Pushing a valid novel 3D Bracket stages Ghost Preview (DFM Verified) onto live TubeCAD.exe!
    {
        QProcess goodPush;
        goodPush.start(pyExe, {
            bridgeCli, QStringLiteral("push"),
            QStringLiteral("--pipe"), copilot.ipcBridge()->serverName(),
            QStringLiteral("--worker"), workerExe,
            QStringLiteral("--intent"), QStringLiteral("Gá Đỡ Lục Giác 12mm"),
            QStringLiteral("--tubescript"),
            QStringLiteral(
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.polygon((0.0, 0.0), sides=6, across_flats=76.0)\n"
                "    sk.circle((0.0, 0.0), dia=22.0)\n"
                "ws.extrude(sk, depth=12.0, name='HexMountBoss')\n")
        });
        while (!goodPush.waitForFinished(25)) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        assert(goodPush.exitCode() == 0);
    }
    assert(copilot.hasActiveGhostPreview());
    assert(copilot.ghostDfmVerified());
    assert(partDoc.bodyRegistry().activeCount() == 0);
    assert(copilot.acceptGhostPreview());
    assert(partDoc.bodyRegistry().activeCount() == 1);
    undoStack.undo();
    assert(partDoc.bodyRegistry().activeCount() == 0);

    // 2) Direction 2 — PULL / CTRL+K QUEUE (TubeCAD.exe Ctrl+K -> Antigravity -> Round-1 DFM Fail -> Round-2 Repair -> Ghost!)
    copilot.openCtrlKPalette();
    assert(copilot.ctrlKPaletteWidget()->selectModelSpec(QStringLiteral("antigravity-bridge")));

    QEventLoop loop;
    bool ghostStaged = false;
    QString errOut;
    QObject::connect(&copilot, &SpatialCopilotController::ghostProposalStaged, &loop, [&]() {
        ghostStaged = true;
        loop.quit();
    });
    QObject::connect(&copilot, &SpatialCopilotController::sidecarQueryFailed, &loop, [&](const QString& e) {
        errOut = e;
        loop.quit();
    });

    int answeredRounds = 0;
    QSet<QString> handledReqIds;
    QTimer bridgeResponder;
    bridgeResponder.setInterval(60);
    QObject::connect(&bridgeResponder, &QTimer::timeout, [&]() {
        const QDir pendingDir(QDir(queueDir.path()).filePath(QStringLiteral("pending")));
        const QStringList files = pendingDir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
        QString nextReqId;
        for (const QString& fname : files) {
            const QString rid = QFileInfo(fname).completeBaseName();
            if (!handledReqIds.contains(rid)) {
                handledReqIds.insert(rid);
                nextReqId = rid;
                break;
            }
        }
        if (nextReqId.isEmpty()) return;

        ++answeredRounds;
        const QString code = (answeredRounds == 1)
            ? QStringLiteral(
                  "t1 = ws.cut_weld_tube(start=(-220,0,0), end=(220,0,0), od=48.3, wall=3.0, role='MainHoop', name='MainBar')\n"
                  "t2 = ws.cut_weld_tube(start=(0,0,0), end=(0,240,0), od=38.0, wall=2.5, role='CrossBar', name='SideBar')\n"
                  "ws.notch(branch=t2, header=t1, mode='OuterDiameter', weld_gap=0.0)\n")
            : QStringLiteral(
                  "t1 = ws.cut_weld_tube(start=(-220,0,0), end=(220,0,0), od=48.3, wall=3.0, role='MainHoop', name='MainBar')\n"
                  "t2 = ws.cut_weld_tube(start=(0,0,0), end=(0,240,0), od=38.0, wall=2.5, role='CrossBar', name='SideBar')\n"
                  "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)\n"
                  "ws.corner_gusset(tube_a=t1, tube_b=t2, leg=75.0, thickness=4.0, weld_gap=1.0, hole_dia=18.0)\n");

        QProcess respProc;
        respProc.start(pyExe, {
            bridgeCli, QStringLiteral("respond"),
            QStringLiteral("--queue-dir"), queueDir.path(),
            QStringLiteral("--request-id"), nextReqId,
            QStringLiteral("--tubescript"), code
        });
        assert(respProc.waitForFinished(10000) && respProc.exitCode() == 0);
    });
    bridgeResponder.start();

    QTimer timeoutGuard;
    timeoutGuard.setSingleShot(true);
    QObject::connect(&timeoutGuard, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeoutGuard.start(45000);

    assert(copilot.submitCtrlKPrompt(
        QStringLiteral("Dựng khung chữ T cắt ngàm Laser ID kèm bản mã góc có lỗ giảm nhẹ"),
        QStringLiteral("antigravity-bridge")));
    loop.exec();
    bridgeResponder.stop();

    if (!errOut.isEmpty()) {
        std::cerr << "Bridge Ctrl+K error: " << errOut.toStdString() << std::endl;
    }
    assert(ghostStaged);
    assert(answeredRounds == 2); // Round 1 failed OuterDiameter DFM -> Round 2 repaired to InnerDiameter + Gusset!
    assert(copilot.hasActiveGhostPreview());
    assert(copilot.ghostDfmVerified());
    assert(copilot.acceptGhostPreview());
    assert(wsDoc.tubeAssembly().members().size() == 2);
    assert(partDoc.bodyRegistry().activeCount() == 1); // CornerGusset solid body!
    undoStack.undo();
    assert(wsDoc.tubeAssembly().members().empty());
    assert(partDoc.bodyRegistry().activeCount() == 0);

    // Return to L0 Offline -> live_session.json marked inactive & pipe closed!
    copilot.setLevel(Workspace::CopilotLevel::L0_Offline);
    assert(!copilot.ipcBridge()->isListening());
}

void testSuiteE_ReviewerAdversarialRegression()
{
    std::cout << "[Branch2 Suite E] Reviewer Adversarial Regressions (Fenced JSON, Multi-Step VQA, Off-Origin Face, Selection & Orphan Queue)..." << std::endl;
    const QString pyExe = findPython3Exe();
    assert(!pyExe.isEmpty());
    const QString workerExe = findWorkerExe();
    const QString repoRoot = findRepoRoot();
    const QString bridgeCli = QDir(repoRoot).filePath(QStringLiteral("tools/tubecad-ai-sidecar/antigravity_bridge_cli.py"));

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString advPy = tmpDir.filePath(QStringLiteral("verify_suite_e.py"));
    {
        QFile f(advPy);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        f.write(R"PY(
import json
import os
import subprocess
import sys

repo_root, worker_exe, work_dir, py_exe = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
sys.path.insert(0, os.path.join(repo_root, "tools", "tubecad-ai-sidecar"))
sys.path.insert(0, os.path.join(repo_root, "tools", "ai-eval"))

from tubecad_sidecar import McpWorkerPool, compile_tubescript, prompt_builder
from scan_fixture_gen import ensure_eval_scan_fixture

harness = os.path.join(repo_root, "tools", "ai-eval", "blind_eval_harness.py")

# 1) Idiomatic Python AST (ListComp, list.append, Slice, len, enumerate) + auto merge_target
comp_code = """
radii = [5.0, 6.0, 7.0]
picked = radii[:2]
pts = []
for idx, sgn in enumerate((-1, 1)):
    pts.append((sgn * 25.0, 0.0, 8.0))
holes_2d = [(sx * 30.0, sy * 18.0) for sx in (-1, 1) for sy in (-1, 1)]
assert_cnt = len(holes_2d)
with ws.sketch(support='XY') as sk1:
    sk1.center_rect(w=90.0, h=60.0)
    for hp in holes_2d:
        sk1.circle(hp, diameter=picked[0] * 2.0)
b1 = ws.extrude(sk1, depth=8.0, name='Base')
pl_top = ws.datum_plane(origin=(0.0, 0.0, 8.0), normal=(0.0, 0.0, 1.0))
with ws.sketch(support=pl_top) as sk2:
    sk2.center_rect(w=20.0, h=40.0)
b2 = ws.extrude(sk2, depth=12.0, merge=True, name='AutoMergedBoss')
"""
tx_idiom = compile_tubescript(comp_code, "Idiomatic AST Test")
assert len(tx_idiom["ops"]) >= 4

# 2) Off-origin +Z SolidFace Sketch frame & default inward cut_extrude flip + Standard snapshot centroidMm + dual-ray scan grid
scan_stl = ensure_eval_scan_fixture(os.path.join(work_dir, "adv_scan.stl"))
pool = McpWorkerPool(worker_exe, pool_size=1)
try:
    w = pool.primary
    w.rpc_call("workspace.load", {"stlFilePath": scan_stl})
    snap_scan = w.rpc_call("workspace.capture_snapshot", {"detailLevel": "Standard"})
    grid = prompt_builder.probe_scan_height_grid(w.rpc_call, snap_scan)
    # Overhanging tube at y < 0 has top ~77-79 mm AND floor deck underneath at z = 15.0 mm!
    assert any(g.get("zBottomMm") is not None and abs(g["zBottomMm"] - 15.0) < 0.5 and g["zSurfaceMm"] > 60.0 for g in grid), (
        f"Expected undercut floor zBottomMm=15.0 beneath arch in grid: {grid}"
    )

    w.rpc_call("workspace.load", {})
    off_base_tx = compile_tubescript(
        "pl = ws.datum_plane(name='OffPl', origin=(140.0, 75.0, 0.0), normal=(0.0, 0.0, 1.0))\n"
        "with ws.sketch(support=pl) as sk:\n"
        "    sk.center_rect((0.0, 0.0), w=60.0, h=50.0)\n"
        "ws.extrude(sk, depth=20.0, name='OffOriginBlock')\n"
    )
    w.rpc_call("workspace.stage_or_commit", {"transaction": off_base_tx, "stageMode": "CommitUndoable"})
    std_snap = w.rpc_call("workspace.capture_snapshot", {"detailLevel": "Standard"})
    b1_faces = std_snap["brepWingedGraph"]["B1"]["faces"]
    assert all("centroidMm" in f for f in b1_faces), "Standard snapshot omitted centroidMm on B-Rep faces!"
    top_f = [f["id"] for f in b1_faces if f["surf"] == "Plane" and f["normal"][2] > 0.95][0]

    # Cut pocket at local (0, 0) on off-origin +Z face WITHOUT explicit flip=True -> must cut at (140, 75, 20)!
    cut_tx = compile_tubescript(
        f"with ws.sketch(support={top_f!r}) as sk:\n"
        "    sk.circle((0.0, 0.0), dia=14.0)\n"
        "ws.cut_extrude(sk, target_body='B1', depth=8.0, name='CenteredFaceBore')\n"
    )
    vrep_cut = w.rpc_call("sandbox.verify_candidate", {"transaction": cut_tx})
    assert vrep_cut["pha1Passed"] is True, f"Off-origin SolidFace cut_extrude failed: {vrep_cut}"
    expected_vol = 60.0 * 50.0 * 20.0 - (3.141592653589793 * 7.0 * 7.0 * 8.0)
    assert abs(vrep_cut["totalVolumeMm3"] - expected_vol) < 5.0, f"Unexpected volume {vrep_cut['totalVolumeMm3']} vs {expected_vol}"
finally:
    pool.close()

# 3) Blind harness: ```json``` fenced response + preamble, multi-step L3 VQA repair, failed L3 setupTx replay exclusion & non-empty stateHashAfter
state_p = os.path.join(work_dir, "adv_state.json")
b_dir = os.path.join(work_dir, "adv_batches")
prep1 = json.loads(subprocess.run(
    [py_exe, harness, "prepare", "--worker", worker_exe, "--state", state_p, "--out-dir", b_dir,
     "--task-ids", "L3_01_lbracket_fillet_upstream_coedit,L3_02_hollow_shell_enclosure", "--batch-size", "5"],
    capture_output=True, text=True, check=True,
).stdout)
batch_md = open(prep1["batchFiles"][0], "r", encoding="utf-8").read()
assert "Output ONLY a single ```python" not in batch_md, "Contradictory single-python-block instruction leaked into JSON batch prompt!"

st = json.load(open(state_p, "r", encoding="utf-8"))
vert_edges = [
    e["id"] for e in st["tasks"]["L3_02_hollow_shell_enclosure"]["lastSnapshot"]["brepWingedGraph"]["B1"]["edges"]
    if e.get("convexity") == "Convex" and abs(e.get("axis", [0, 0, 0])[2]) > 0.9
]

# Write response wrapped in conversational preamble + ```json ... ``` fence + inner ```python``` fence!
resp_w1 = os.path.join(work_dir, "resp_w1.txt")
fenced_payload = (
    "Here are my blind solutions for Wave 1:\n```json\n"
    + json.dumps({
        "L3_01_lbracket_fillet_upstream_coedit": "ws.fillet(edges=['B99.E99'], radius=3.5)\n",
        "L3_02_hollow_shell_enclosure": f"```python\nws.fillet(edges={vert_edges!r}, radius=6.0)\n```",
    })
    + "\n```\n"
)
open(resp_w1, "w", encoding="utf-8").write(fenced_payload)
ing1 = json.loads(subprocess.run(
    [py_exe, harness, "ingest-candidates", "--worker", worker_exe, "--state", state_p, "--responses", resp_w1],
    capture_output=True, text=True, check=True,
).stdout)
assert ing1["needsRepair"] == 1 and ing1["nextStep"] == 1

# Exhaust L3_01 across Rounds 2 & 3 while advancing L3_02 Step 1
for r_num in (2, 3):
    subprocess.run([py_exe, harness, "prepare", "--worker", worker_exe, "--state", state_p, "--out-dir", b_dir], check=True)
    st_cur = json.load(open(state_p, "r", encoding="utf-8"))
    step_map = {"L3_01_lbracket_fillet_upstream_coedit": "ws.fillet(edges=['B99.E99'], radius=3.5)\n"}
    if r_num == 2:
        top_f = [
            f["id"] for f in st_cur["tasks"]["L3_02_hollow_shell_enclosure"]["lastSnapshot"]["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[2] > 0.95
        ][0]
        step_map["L3_02_hollow_shell_enclosure"] = f"ws.shell(open_faces={[top_f]!r}, thickness=3.0)\n"
    rp = os.path.join(work_dir, f"resp_w{r_num}.json")
    json.dump(step_map, open(rp, "w", encoding="utf-8"))
    subprocess.run([py_exe, harness, "ingest-candidates", "--worker", worker_exe, "--state", state_p, "--responses", rp], check=True)

# Prepare VQA -> must emit .md batch file! Fail L3_02 VQA on Round 1 (even though numSteps == 2!) -> must repair on Round 2!
vp1 = json.loads(subprocess.run(
    [py_exe, harness, "prepare-vqa", "--state", state_p, "--out-dir", b_dir],
    capture_output=True, text=True, check=True,
).stdout)
assert vp1["pendingVqaCount"] == 1
assert any(p.endswith(".md") for p in vp1.get("promptBatchFiles", [])), "prepare-vqa must emit .md prompt batches for blind agents!"

vqa_fail = os.path.join(work_dir, "vqa_fail.txt")
open(vqa_fail, "w", encoding="utf-8").write(
    '```json\n{"L3_02_hollow_shell_enclosure": {"passed": false, "feedback": "Re-verify shell wall thickness"}}\n```'
)
vi1 = json.loads(subprocess.run(
    [py_exe, harness, "ingest-vqa", "--state", state_p, "--responses", vqa_fail],
    capture_output=True, text=True, check=True,
).stdout)
assert vi1["returnedForRepair"] == 1, f"2-step L3 task failed to enter Round-2 repair after VQA rejection: {vi1}"

# Repair L3_02 Step 1 on Round 2 -> pass VQA -> finalize with --verify-replay
subprocess.run([py_exe, harness, "prepare", "--worker", worker_exe, "--state", state_p, "--out-dir", b_dir], check=True)
st_rep = json.load(open(state_p, "r", encoding="utf-8"))
top_f2 = [
    f["id"] for f in st_rep["tasks"]["L3_02_hollow_shell_enclosure"]["lastSnapshot"]["brepWingedGraph"]["B1"]["faces"]
    if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[2] > 0.95
][0]
rp_fix = os.path.join(work_dir, "resp_fix.json")
json.dump({"L3_02_hollow_shell_enclosure": f"ws.shell(open_faces={[top_f2]!r}, thickness=3.0)\n"}, open(rp_fix, "w", encoding="utf-8"))
subprocess.run([py_exe, harness, "ingest-candidates", "--worker", worker_exe, "--state", state_p, "--responses", rp_fix], check=True)

vqa_ok = os.path.join(work_dir, "vqa_ok.json")
json.dump({"L3_02_hollow_shell_enclosure": {"passed": True, "questions": [{"id": "VQA_01", "answer": "Yes"}], "feedback": ""}}, open(vqa_ok, "w", encoding="utf-8"))
subprocess.run([py_exe, harness, "ingest-vqa", "--state", state_p, "--responses", vqa_ok], check=True)

fin_out = os.path.join(work_dir, "adv_final.json")
subprocess.run(
    [py_exe, harness, "finalize", "--worker", worker_exe, "--state", state_p, "--model", "test-adv", "--output", fin_out, "--verify-replay"],
    check=True,
)
fin_rep = json.load(open(fin_out, "r", encoding="utf-8"))
assert fin_rep["passedTasks"] == 1
assert fin_rep["metrics"]["closed_loop_pass_at_1_pct"] == 0.0
assert fin_rep["metrics"]["closed_loop_pass_at_3_pct"] == 50.0
assert fin_rep["trackB1ReplayPassed"] == 1, f"Failed L3_01 setupTx must NOT count as replay pass: {fin_rep}"
trace_lines = [
    json.loads(ln) for ln in open(os.path.join(work_dir, "traces_track_b2", "L3_02_hollow_shell_enclosure.tctrace.jsonl"), "r", encoding="utf-8")
    if ln.strip()
]
tx_commits = [r for r in trace_lines if r.get("kind") == "tx_commit"]
assert len(tx_commits) == 3 and all(bool(r.get("stateHashAfter")) for r in tx_commits), f"Missing stateHashAfter in trace: {tx_commits}"

# 3b) Provider VQA strictness (0 false-positive pass on empty/error text), Gemini 2.5 thought filtering,
#     AntigravityBridgeProvider timeout cleanup, explicit --pipe non-fallback, & SidecarOrchestrator stepwise VQA repair!
import antigravity_bridge_cli as bcli
from tubecad_sidecar import BaseCadAiProvider, CandidateProposal, SidecarOrchestrator, VisualQaResult, providers

os.environ["GEMINI_API_KEY"] = "dummy-key"
gem_t = providers.GeminiProvider("gemini-2.5-flash")
gem_t._generate = lambda parts, system_instruction="": ("", 8)
assert gem_t.visual_qa_verify({"prompt": "t"}, {}, "", "", {}).passed is False, "Empty Gemini VQA must NOT pass!"

oa_t = providers.OpenAiCompatibleProvider("gpt-4o-mini")
oa_t._chat_post = lambda messages, temperature=0.0: ("Visual check FAILED: bore missing", 10, 5)
assert oa_t.visual_qa_verify({"prompt": "t"}, {}, "", "", {}).passed is False, "Failed prose OpenAI VQA must NOT pass!"
oa_t._chat_post = lambda messages, temperature=0.0: ("{}", 10, 5)
assert oa_t.visual_qa_verify({"prompt": "t"}, {}, "", "", {}).passed is False, "Empty JSON VQA without 'passed' must NOT pass!"

# AntigravityBridgeProvider timeout must leave 0 orphan files in pending/
to_qdir = os.path.join(work_dir, "timeout_queue")
to_prov = providers.AntigravityBridgeProvider(queue_dir=to_qdir, timeout_s=0.08)
try:
    to_prov.generate_candidates({"prompt": "Timeout test"}, {})
except TimeoutError:
    pass
assert os.listdir(os.path.join(to_qdir, "pending")) == [], "Timeout left orphan file in pending/!"
assert bcli.discover_live_tubecad(to_qdir, explicit_pipe="tubecad-copilot-nonexistent-999999")["found"] is False

# SidecarOrchestrator._run_stepwise_provider_loop must repair Round-1 Phase-2 VQA rejection!
class StepwiseVqaRepairProv(BaseCadAiProvider):
    model_id = "stepwise-vqa-repair"
    def __init__(self):
        self.g = 0
        self.v = 0
    def generate_candidates(self, task_spec, snapshot, n_candidates=1, repair_feedback=None):
        self.g += 1
        if self.g >= 2:
            assert repair_feedback is not None and "ERR_VISUAL_QA_MISMATCH" in json.dumps(repair_feedback)
        return [CandidateProposal("tubescript", "ws.offset_face(face='B1.F3', offset=10.0)\n", "ok", 10, 5)]
    def visual_qa_verify(self, task_spec, snapshot, ortho_png_path, hlr_svg_path, verify_report):
        self.v += 1
        return VisualQaResult(passed=(self.v >= 2), feedback="Retry VQA once")

pool2 = McpWorkerPool(worker_exe, pool_size=1)
try:
    pool2.primary.rpc_call("workspace.load", {})
    sv_prov = StepwiseVqaRepairProv()
    sv_orch = SidecarOrchestrator(provider=sv_prov, worker_pool=pool2, max_repair_rounds=3)
    sv_res = sv_orch.run_closed_loop({
        "title": "L3 Stepwise VQA Repair",
        "prompt": "Offset +X cap",
        "setup_tubescript": (
            "with ws.sketch(support='YZ') as prof:\n    prof.circle((0,0), dia=18.0)\n"
            "with ws.sketch(support='XY') as path:\n    path.open_polyline([(0,0), (95,0)])\n"
            "ws.sweep(prof, path, name='Rod')\n"
        ),
        "num_agent_steps": 1,
    }, n_candidates=1)
    assert sv_res["passed"] is True and sv_res["passAt1"] is False and sv_res["iterationsUsed"] == 2
finally:
    pool2.close()

print("SUITE_E_PY_OK")
)PY");
    }

    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.start(pyExe, {advPy, repoRoot, workerExe, tmpDir.path(), pyExe});
    assert(p.waitForFinished(120000));
    assert(p.exitCode() == 0);

    // 4) Live Ctrl+K activeUserSelection preservation + Esc cancel unlock + dead-PID orphan archival
    QTemporaryDir qDir;
    assert(qDir.isValid());
    qputenv("TUBECAD_COPILOT_QUEUE_DIR", qDir.path().toUtf8());
    qputenv("TUBECAD_BRIDGE_TIMEOUT_S", QByteArrayLiteral("30"));

    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument wsDoc(&partDoc);
    QUndoStack undoStack;
    QWidget viewportHost;
    viewportHost.resize(1024, 720);

    SpatialCopilotController copilot(&wsDoc, &undoStack, nullptr, &viewportHost, nullptr);
    copilot.openCtrlKPalette();
    assert(copilot.ctrlKPaletteWidget()->selectModelSpec(QStringLiteral("antigravity-bridge")));
    copilot.setActiveSelectionHints({{QStringLiteral("B1.F2"), QStringLiteral("BRepFace"), Eigen::Vector3d(10.0, 20.0, 30.0)}});

    assert(copilot.submitCtrlKPrompt(QStringLiteral("Typo request to cancel via Esc"), QStringLiteral("antigravity-bridge")));
    assert(copilot.isSidecarRunning());
    if (auto* presetBtn = copilot.ctrlKPaletteWidget()->findChild<QWidget*>(QStringLiteral("CopilotPresetFlange"))) {
        assert(!presetBtn->isEnabled());
    }

    // Wait until Request #1 lands in pending/ and verify activeUserSelection ("B1.F2") was NOT dropped!
    const QDir pendingDir(QDir(qDir.path()).filePath(QStringLiteral("pending")));
    QElapsedTimer waitPending;
    waitPending.start();
    while (pendingDir.entryList({QStringLiteral("*.json")}, QDir::Files).isEmpty() && waitPending.elapsed() < 10000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    const QStringList firstPending = pendingDir.entryList({QStringLiteral("*.json")}, QDir::Files);
    assert(firstPending.size() == 1);
    {
        QFile reqFile(pendingDir.filePath(firstPending.front()));
        assert(reqFile.open(QIODevice::ReadOnly));
        const QByteArray rawReq = reqFile.readAll();
        assert(rawReq.contains("B1.F2"));
    }

    // User closes Ctrl+K (Esc / X) while sidecar is still waiting -> MUST kill sidecar & unlock input!
    copilot.closeCtrlKPalette();
    assert(!copilot.isSidecarRunning());
    copilot.openCtrlKPalette();
    if (auto* inputEdit = copilot.ctrlKPaletteWidget()->findChild<QWidget*>(QStringLiteral("CopilotCtrlKInput"))) {
        assert(inputEdit->isEnabled());
    }

    // Submit Request #2 -> dead Request #1 must be archived as cancelled so respond (without --latest) answers Request #2!
    QEventLoop loop2;
    bool staged2 = false;
    QString err2;
    QObject::connect(&copilot, &SpatialCopilotController::ghostProposalStaged, &loop2, [&]() {
        staged2 = true;
        loop2.quit();
    });
    QObject::connect(&copilot, &SpatialCopilotController::sidecarQueryFailed, &loop2, [&](const QString& e) {
        err2 = e;
        loop2.quit();
    });
    assert(copilot.submitCtrlKPrompt(QStringLiteral("Valid second request after Esc"), QStringLiteral("antigravity-bridge")));

    waitPending.restart();
    bool answeredSecond = false;
    while (!staged2 && err2.isEmpty() && waitPending.elapsed() < 25000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        if (!answeredSecond) {
            QProcess listP;
            listP.start(pyExe, {bridgeCli, QStringLiteral("list-pending"), QStringLiteral("--queue-dir"), qDir.path()});
            assert(listP.waitForFinished(5000));
            const QJsonObject lObj = QJsonDocument::fromJson(listP.readAllStandardOutput()).object();
            const QJsonArray reqs = lObj.value(QStringLiteral("requests")).toArray();
            if (reqs.size() == 1 && reqs[0].toObject().value(QStringLiteral("prompt")).toString().contains(QLatin1String("Valid second"))) {
                QProcess respP;
                respP.start(pyExe, {
                    bridgeCli, QStringLiteral("respond"),
                    QStringLiteral("--queue-dir"), qDir.path(),
                    QStringLiteral("--tubescript"),
                    QStringLiteral("with ws.sketch(support='XY') as sk:\n    sk.center_rect((0,0), w=60, h=40)\nws.extrude(sk, depth=8)\n")
                });
                assert(respP.waitForFinished(5000) && respP.exitCode() == 0);
                answeredSecond = true;
            }
        }
    }
    if (!err2.isEmpty()) {
        std::cerr << "Suite E second request error: " << err2.toStdString() << std::endl;
    }
    assert(staged2);
    if (auto* tuneBtn = copilot.ghostBannerWidget()->findChild<QWidget*>(QStringLiteral("CopilotTuneGhostBtn"))) {
        assert(!tuneBtn->isHidden()); // Solid extrude proposal HAS CreateFeatureOp -> Tune button visible
    }
    copilot.rejectGhostPreview();

    // Pure tube proposal (0 CreateFeatureOp) must hide "Tune in Card" button!
    {
        QProcess tubePush;
        tubePush.start(pyExe, {
            bridgeCli, QStringLiteral("push"),
            QStringLiteral("--pipe"), copilot.ipcBridge()->serverName(),
            QStringLiteral("--worker"), workerExe,
            QStringLiteral("--intent"), QStringLiteral("Pure Tube Strut"),
            QStringLiteral("--tubescript"),
            QStringLiteral("ws.cut_weld_tube(start=(-150,0,0), end=(150,0,0), od=48.3, wall=3.0, role='MainHoop', name='Strut')\n")
        });
        while (!tubePush.waitForFinished(25)) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        assert(tubePush.exitCode() == 0);
        assert(copilot.hasActiveGhostPreview());
        if (auto* tuneBtn = copilot.ghostBannerWidget()->findChild<QWidget*>(QStringLiteral("CopilotTuneGhostBtn"))) {
            assert(tuneBtn->isHidden());
        }
        copilot.rejectGhostPreview();
    }
    copilot.setLevel(Workspace::CopilotLevel::L0_Offline);
}

// ============================================================================
// SUITE F: L4_07 Dual-Leg U-Bend CrossBar Auto-Notch + AD-03 Crash Isolation
// ============================================================================
void testSuiteF_L407DualLegNotchAndSandboxWorkerCrashIsolation()
{
    const QString repoRoot = findRepoRoot();
    const QString workerExe = findWorkerExe();
    const QString pyExe = findPython3Exe();
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    // 1) Compile exact L4_07 candidate + overlapping-AABB & blocked-TIG variants via TubeScript compiler
    const QString genTxPy = tmpDir.filePath(QStringLiteral("suite_f_compile.py"));
    const QString txJsonPath = tmpDir.filePath(QStringLiteral("suite_f_txs.json"));
    {
        QFile f(genTxPy);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(R"PY(
import json, os, sys
repo_root, out_json = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(repo_root, "tools", "tubecad-ai-sidecar"))
from tubecad_sidecar.tubescript_compiler import compile_tubescript

l407_code = (
    "hoop = ws.bent_tube(pi_points=[(-350.0, 0.0, 0.0), (-350.0, 0.0, 600.0), (350.0, 0.0, 600.0), (350.0, 0.0, 0.0)],\n"
    "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
    "door_bar = ws.cut_weld_tube(start=(-350.0, 0.0, 180.0), end=(-350.0, 450.0, 180.0),\n"
    "                            od=38.0, wall=2.5, role='DoorBar', name='DoorBar')\n"
    "cross_bar = ws.cut_weld_tube(start=(-350.0, 0.0, 360.0), end=(350.0, 0.0, 360.0),\n"
    "                             od=38.0, wall=2.5, role='CrossBar', name='CrossBar')\n"
    "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
)

overlap_clear_code = (
    "hoop = ws.bent_tube(pi_points=[(-350.0, 0.0, 0.0), (-350.0, 0.0, 600.0), (350.0, 0.0, 600.0), (350.0, 0.0, 0.0)],\n"
    "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
    "door_bar = ws.cut_weld_tube(start=(-350.0, 0.0, 260.0), end=(-350.0, 450.0, 260.0),\n"
    "                            od=38.0, wall=2.5, role='DoorBar', name='DoorBarOverlapAabb')\n"
    "cross_bar = ws.cut_weld_tube(start=(-350.0, 0.0, 360.0), end=(350.0, 0.0, 360.0),\n"
    "                             od=38.0, wall=2.5, role='CrossBar', name='CrossBar')\n"
    "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
)

tig_blocked_code = (
    "hoop = ws.bent_tube(pi_points=[(-350.0, 0.0, 0.0), (-350.0, 0.0, 600.0), (350.0, 0.0, 600.0), (350.0, 0.0, 0.0)],\n"
    "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
    "cross_bar = ws.cut_weld_tube(start=(-350.0, 0.0, 360.0), end=(350.0, 0.0, 360.0),\n"
    "                             od=38.0, wall=2.5, role='CrossBar', name='CrossBar')\n"
    "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
    "pl = ws.datum_plane(name='BlockWallPl', origin=(-310.0, -45.0, 382.0), normal=(0.0, 0.0, 1.0))\n"
    "with ws.sketch(support=pl, name='BlockWallSk') as sk:\n"
    "    sk.center_rect((0.0, 45.0), w=140.0, h=95.0)\n"
    "ws.extrude(sk, depth=14.0, name='TigBlockerPlate')\n"
)

with open(out_json, "w", encoding="utf-8") as fp:
    json.dump({
        "l407": compile_tubescript(l407_code, "L4_07_Repro"),
        "overlapClear": compile_tubescript(overlap_clear_code, "L4_07_OverlapAabbClear"),
        "tigBlocked": compile_tubescript(tig_blocked_code, "L4_07_TigBlocked"),
    }, fp)
)PY");
    }
    {
        QProcess cp;
        cp.setProcessChannelMode(QProcess::ForwardedChannels);
        cp.start(pyExe, {genTxPy, repoRoot, txJsonPath});
        assert(cp.waitForFinished(15000) && cp.exitCode() == 0);
    }

    // 2) AD-03 Sandbox Worker Crash Isolation (McpStdioWorkerClient, McpWorkerPool, SidecarOrchestrator, blind_eval_harness.py)
    const QString crashIsolationPy = tmpDir.filePath(QStringLiteral("suite_f_crash_isolation.py"));
    {
        QFile f(crashIsolationPy);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(R"PY(
import json, os, subprocess, sys, time

repo_root, worker_exe, work_dir, py_exe = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
sys.path.insert(0, os.path.join(repo_root, "tools", "tubecad-ai-sidecar"))
sys.path.insert(0, os.path.join(repo_root, "tools", "ai-eval"))

from tubecad_sidecar import (
    BaseCadAiProvider,
    CandidateProposal,
    McpStdioWorkerClient,
    McpWorkerPool,
    SidecarOrchestrator,
    VisualQaResult,
    compile_tubescript,
)

# Build a proxy worker (.cmd -> .py -> real tubecad_worker.exe) that hard-crashes (exit 139, 0 bytes stdout)
# whenever sandbox.verify_candidate receives an intentSummary or op name containing 'TRIGGER_WORKER_CRASH'
proxy_py = os.path.join(work_dir, "crashing_worker_proxy.py")
proxy_cmd = os.path.join(work_dir, "crashing_worker_proxy.cmd")
crash_log = os.path.join(work_dir, "crash_events.log")

with open(proxy_py, "w", encoding="utf-8") as fp:
    fp.write(f'''import json, os, subprocess, sys, threading
real_exe = {worker_exe!r}
crash_log = {crash_log!r}
env = os.environ.copy()
wdir = os.path.dirname(os.path.abspath(real_exe))
env["PATH"] = wdir + os.pathsep + env.get("PATH", "")
env["QT_PLUGIN_PATH"] = wdir

child = subprocess.Popen([real_exe] + sys.argv[1:], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0, env=env)

def pump_stdout():
    try:
        while True:
            chunk = child.stdout.read(4096)
            if not chunk:
                break
            sys.stdout.buffer.write(chunk)
            sys.stdout.buffer.flush()
    except Exception:
        pass

t = threading.Thread(target=pump_stdout, daemon=True)
t.start()

try:
    while True:
        hdr = sys.stdin.buffer.readline()
        if not hdr:
            break
        clen = -1
        cur = hdr
        raw_hdrs = bytearray(hdr)
        while True:
            s = cur.decode("ascii", errors="replace").strip()
            if not s and clen >= 0:
                break
            if s.lower().startswith("content-length:"):
                clen = int(s.split(":", 1)[1].strip())
            cur = sys.stdin.buffer.readline()
            if not cur:
                break
            raw_hdrs.extend(cur)
        if clen <= 0:
            break
        body = sys.stdin.buffer.read(clen)
        txt = body.decode("utf-8", errors="replace")
        if "sandbox.verify_candidate" in txt and "TRIGGER_WORKER_CRASH" in txt:
            with open(crash_log, "a", encoding="utf-8") as lf:
                lf.write("CRASHED\\n")
            if child.poll() is None:
                child.kill()
                child.wait(timeout=2)
            os._exit(139)
        child.stdin.write(bytes(raw_hdrs) + body)
        child.stdin.flush()
finally:
    if child.poll() is None:
        child.kill()
        child.wait(timeout=2)
''')

with open(proxy_cmd, "w", encoding="utf-8") as fp:
    fp.write(f'@echo off\r\n"{py_exe}" -u "{proxy_py}" %*\r\n')

# 2a) McpStdioWorkerClient: crash during sandbox.verify_candidate -> structured ERR_SANDBOX_WORKER_CRASH + state-preserving respawn!
client = McpStdioWorkerClient(proxy_cmd)
try:
    old_pid = client._proc.pid
    client.rpc_call("workspace.load", {})
    setup_tx = compile_tubescript(
        "with ws.sketch(support='YZ') as prof:\n    prof.circle((0,0), dia=18.0)\n"
        "with ws.sketch(support='XY') as path:\n    path.open_polyline([(0,0), (95,0)])\n"
        "ws.sweep(prof, path, name='BaseRod')\n",
        "UpstreamSetup",
    )
    client.rpc_call("workspace.stage_or_commit", {"transaction": setup_tx, "stageMode": "CommitUndoable"})

    poison_tx = compile_tubescript("ws.offset_face(face='B1.F3', offset=10.0, name='TRIGGER_WORKER_CRASH')\n", "TRIGGER_WORKER_CRASH")
    crash_rep = client.rpc_call("sandbox.verify_candidate", {"transaction": poison_tx, "verifyOptions": {}})
    assert crash_rep.get("pha1Passed") is False, f"Expected pha1Passed=False, got {crash_rep}"
    assert float(crash_rep.get("rewardTotal", 0.0)) == -10.0
    codes = [d.get("code") for d in crash_rep.get("diagnostics", [])]
    assert "ERR_SANDBOX_WORKER_CRASH" in codes, f"Missing ERR_SANDBOX_WORKER_CRASH in {codes}"
    assert getattr(client, "respawn_count", 0) >= 1
    assert client._proc.poll() is None and client._proc.pid != old_pid

    # Consecutive crash via MCP tools/call envelope ('call_tool') must ALSO isolate & respawn!
    pid_after_1 = client._proc.pid
    mcp_crash_rep = client.call_tool("sandbox.verify_candidate", {"transaction": poison_tx, "verifyOptions": {}})
    assert mcp_crash_rep.get("pha1Passed") is False
    assert any(d.get("code") == "ERR_SANDBOX_WORKER_CRASH" for d in mcp_crash_rep.get("diagnostics", []))
    assert client.respawn_count >= 2 and client._proc.pid != pid_after_1

    # Verify upstream BaseRod ('B1') was automatically replayed onto respawned worker!
    good_tx = compile_tubescript("ws.offset_face(face='B1.F3', offset=10.0, name='CleanOffset')\n", "CleanOffsetAfterRespawn")
    good_rep = client.rpc_call("sandbox.verify_candidate", {"transaction": good_tx, "verifyOptions": {}})
    assert good_rep.get("pha1Passed") is True, f"Upstream state lost after worker respawn: {good_rep}"
finally:
    client.close()

# 2b) McpWorkerPool + SidecarOrchestrator: Round-1 worker crash -> Round-2 self-repair passes!
class CrashThenRepairProvider(BaseCadAiProvider):
    model_id = "crash-then-repair"
    def __init__(self):
        self.calls = 0
    def generate_candidates(self, task_spec, snapshot, n_candidates=2, repair_feedback=None):
        self.calls += 1
        if self.calls == 1:
            return [
                CandidateProposal("tubescript", "with ws.sketch(support='XY') as sk:\n    sk.center_rect((0,0), w=60, h=40)\nws.extrude(sk, depth=10, name='TRIGGER_WORKER_CRASH')\n", "r1a", 10, 10),
                CandidateProposal("tubescript", "with ws.sketch(support='XY') as sk:\n    sk.center_rect((0,0), w=50, h=30)\nws.extrude(sk, depth=10, name='TRIGGER_WORKER_CRASH')\n", "r1b", 10, 10),
            ]
        assert repair_feedback is not None, "Missing repair_feedback after worker crash!"
        fb_txt = json.dumps(repair_feedback)
        assert "ERR_SANDBOX_WORKER_CRASH" in fb_txt, f"Expected ERR_SANDBOX_WORKER_CRASH in feedback: {fb_txt}"
        assert "TRIGGER_WORKER_CRASH" in repair_feedback.get("failedTubeScript", "")
        return [
            CandidateProposal("tubescript", "with ws.sketch(support='XY') as sk:\n    sk.center_rect((0,0), w=80, h=50)\nws.extrude(sk, depth=12, name='RecoveredPlate')\n", "r2", 10, 10),
        ]
    def visual_qa_verify(self, task_spec, snapshot, ortho_png_path, hlr_svg_path, verify_report):
        return VisualQaResult(passed=True, feedback="Clean")

pool = McpWorkerPool(proxy_cmd, pool_size=2)
try:
    pool.sync_workspace_json({})
    orch = SidecarOrchestrator(provider=CrashThenRepairProvider(), worker_pool=pool, max_repair_rounds=3)
    ores = orch.run_closed_loop({"title": "Crash Recovery Plate", "prompt": "Extrude 80x50x12 plate"}, n_candidates=2)
    assert ores["passed"] is True and ores["passAt1"] is False and ores["iterationsUsed"] == 2, f"Unexpected orch result: {ores}"
finally:
    pool.close()

# 2c) blind_eval_harness.py ingest-candidates: Task 1 crashes worker -> respawn -> Task 2 (exact L4_07!) succeeds in same run!
harness_py = os.path.join(repo_root, "tools", "ai-eval", "blind_eval_harness.py")
st_path = os.path.join(work_dir, "crash_harness_state.json")
batches_dir = os.path.join(work_dir, "crash_batches")
resp_json = os.path.join(work_dir, "crash_resp.json")

subprocess.check_call([
    py_exe, harness_py, "prepare",
    "--worker", proxy_cmd,
    "--state", st_path,
    "--out-dir", batches_dir,
    "--task-ids", "L1_01_sym_flange_4bolt,L4_07_auto_notch_tri_node_frame",
    "--reset-pending",
])

with open(resp_json, "w", encoding="utf-8") as fp:
    json.dump({
        "L1_01_sym_flange_4bolt": (
            "with ws.sketch(support='XY') as sk:\n"
            "    sk.center_rect((0,0), w=100, h=80)\n"
            "ws.extrude(sk, depth=10, name='TRIGGER_WORKER_CRASH')\n"
        ),
        "L4_07_auto_notch_tri_node_frame": (
            "hoop = ws.bent_tube(pi_points=[(-350.0, 0.0, 0.0), (-350.0, 0.0, 600.0), (350.0, 0.0, 600.0), (350.0, 0.0, 0.0)],\n"
            "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
            "door_bar = ws.cut_weld_tube(start=(-350.0, 0.0, 180.0), end=(-350.0, 450.0, 180.0),\n"
            "                            od=38.0, wall=2.5, role='DoorBar', name='DoorBar')\n"
            "cross_bar = ws.cut_weld_tube(start=(-350.0, 0.0, 360.0), end=(350.0, 0.0, 360.0),\n"
            "                             od=38.0, wall=2.5, role='CrossBar', name='CrossBar')\n"
            "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
        ),
    }, fp)

t_ing = time.perf_counter()
ing_out = subprocess.check_output([
    py_exe, harness_py, "ingest-candidates",
    "--worker", proxy_cmd,
    "--state", st_path,
    "--responses", resp_json,
], text=True, encoding="utf-8")
ing_elapsed = time.perf_counter() - t_ing
ing_summary = json.loads(ing_out)
assert ing_summary["needsRepair"] == 1 and ing_summary["readyForVqa"] == 1, f"Unexpected summary: {ing_summary}"
assert ing_elapsed < 20.0, f"ingest-candidates took too long: {ing_elapsed:.2f}s"

with open(st_path, "r", encoding="utf-8") as fp:
    saved_st = json.load(fp)
t1_st = saved_st["tasks"]["L1_01_sym_flange_4bolt"]
t2_st = saved_st["tasks"]["L4_07_auto_notch_tri_node_frame"]
assert t1_st["status"] == "pending_gen" and t1_st["currentRound"] == 2
assert any(d.get("code") == "ERR_SANDBOX_WORKER_CRASH" for d in t1_st["repairFeedback"]["diagnostics"])
assert t2_st["status"] == "pending_vqa" and t2_st["verifyReport"]["pha1Passed"] is True

print("SUITE_F_CRASH_ISOLATION_OK")
)PY");
    }

    QProcess pCrash;
    pCrash.setProcessChannelMode(QProcess::ForwardedChannels);
    pCrash.start(pyExe, {crashIsolationPy, repoRoot, workerExe, tmpDir.path(), pyExe});
    assert(pCrash.waitForFinished(60000));
    assert(pCrash.exitCode() == 0);
    std::cout << "[SuiteF] AD-03 Worker Crash Isolation & Respawn PASSED!" << std::endl;

    // 3) Direct C++ VerifierLoop + Ortho 2x2 PNG + TKHLR SVG regression on L4_07 (< 8.0s budget!)
    QFile txFile(txJsonPath);
    assert(txFile.open(QIODevice::ReadOnly));
    const QJsonObject txBundle = QJsonDocument::fromJson(txFile.readAll()).object();

    auto runCppVerify = [&](const QString& key, const QString& visSubdir, qint64* outElapsedMs) -> Workspace::SandboxVerifyReport {
        Model::PartDocument pDoc;
        Workspace::CadWorkspaceDocument baseWs(&pDoc);
        Model::CadTransaction tx;
        QString parseErr;
        assert(Model::CadTransaction::fromJson(txBundle.value(key).toObject(), tx, &parseErr));
        Workspace::VerifyOptions vopts;
        if (!visSubdir.isEmpty()) {
            vopts.visualOutputDir = QDir(tmpDir.path()).filePath(visSubdir);
        }
        QElapsedTimer timer;
        timer.start();
        const auto rep = Workspace::VerifierLoop::verifyCandidateTransaction(baseWs, tx, vopts);
        if (outElapsedMs) *outElapsedMs = timer.elapsed();
        return rep;
    };

    qint64 l407Ms = 0;
    const auto rep407 = runCppVerify(QStringLiteral("l407"), QStringLiteral("vis_l407"), &l407Ms);
    std::cout << "[SuiteF] C++ L4_07 verify+sensors elapsed=" << l407Ms << " ms, pha1=" << rep407.pha1Passed
              << ", R=" << rep407.rewardTotal << std::endl;
    assert(rep407.pha1Passed && rep407.geometryValid && rep407.dfmAllClear);
    assert(std::abs(rep407.rewardTotal - 10.0) < 1e-6);
    assert(rep407.maxLaserInnerPenetrationMm <= 1e-4);
    assert(rep407.tigBlockedJunctionCount == 0);
    assert(!rep407.orthoPngPath.isEmpty() && QFileInfo(rep407.orthoPngPath).size() > 1024);
    assert(!rep407.hlrSvgPath.isEmpty() && QFileInfo(rep407.hlrSvgPath).size() > 256);
    assert(l407Ms < 8000); // Previously stalled > 90,000 ms in BRepExtrema_DistShapeShape!

    qint64 overlapMs = 0;
    const auto repOverlap = runCppVerify(QStringLiteral("overlapClear"), QString(), &overlapMs);
    std::cout << "[SuiteF] C++ Overlapping-AABB 3-tube elapsed=" << overlapMs << " ms, pha1=" << repOverlap.pha1Passed << std::endl;
    assert(repOverlap.pha1Passed && repOverlap.dfmAllClear && overlapMs < 8000);

    qint64 blockedMs = 0;
    const auto repBlocked = runCppVerify(QStringLiteral("tigBlocked"), QString(), &blockedMs);
    std::cout << "[SuiteF] C++ Solid-blocker TIG check elapsed=" << blockedMs << " ms, tigBlocked="
              << repBlocked.tigBlockedJunctionCount << std::endl;
    assert(repBlocked.geometryValid && repBlocked.tigBlockedJunctionCount > 0 && !repBlocked.pha1Passed && blockedMs < 8000);
}

void testL407ReplayTraceCliRegression()
{
    const QString repoRoot = findRepoRoot();
    const QString workerExe = findWorkerExe();
    const QString pyExe = findPython3Exe();
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    const QString genTxPy = tmpDir.filePath(QStringLiteral("l407_trace_compile.py"));
    const QString txJsonPath = tmpDir.filePath(QStringLiteral("l407_trace_tx.json"));
    {
        QFile f(genTxPy);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(R"PY(
import json, os, sys
repo_root, out_json = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(repo_root, "tools", "tubecad-ai-sidecar"))
from tubecad_sidecar.tubescript_compiler import compile_tubescript

l407_code = (
    "hoop = ws.bent_tube(pi_points=[(-340.0, 0.0, 0.0), (-340.0, 0.0, 540.0), (340.0, 0.0, 540.0), (340.0, 0.0, 0.0)],\n"
    "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
    "door_bar = ws.cut_weld_tube(start=(-340.0, 0.0, 180.0), end=(-340.0, 400.0, 180.0),\n"
    "                            od=38.0, wall=2.5, role='DoorBar', name='DoorBar')\n"
    "cross_bar = ws.cut_weld_tube(start=(-340.0, 0.0, 360.0), end=(340.0, 0.0, 360.0),\n"
    "                             od=38.0, wall=2.5, role='CrossBar', name='CrossBar')\n"
    "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
)
overlap_aabb_code = (
    "hoop = ws.bent_tube(pi_points=[(-340.0, 0.0, 0.0), (-340.0, 0.0, 540.0), (340.0, 0.0, 540.0), (340.0, 0.0, 0.0)],\n"
    "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
    "door_bar = ws.cut_weld_tube(start=(-340.0, 0.0, 260.0), end=(-340.0, 400.0, 260.0),\n"
    "                            od=38.0, wall=2.5, role='DoorBar', name='DoorBarNearZ260')\n"
    "cross_bar = ws.cut_weld_tube(start=(-340.0, 0.0, 360.0), end=(340.0, 0.0, 360.0),\n"
    "                             od=38.0, wall=2.5, role='CrossBar', name='CrossBar')\n"
    "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
)
with open(out_json, "w", encoding="utf-8") as fp:
    json.dump({
        "l407": compile_tubescript(l407_code, "3-Member Roll Cage Frame via 3-Tier AutoNotchSolver [Step 1]"),
        "overlapAabb": compile_tubescript(overlap_aabb_code, "Overlapping AABB 3-Member Roll Cage Replay"),
    }, fp)
)PY");
    }
    {
        QProcess cp;
        cp.setProcessChannelMode(QProcess::ForwardedChannels);
        cp.start(pyExe, {genTxPy, repoRoot, txJsonPath});
        assert(cp.waitForFinished(15000) && cp.exitCode() == 0);
    }
    QFile txFile(txJsonPath);
    assert(txFile.open(QIODevice::ReadOnly));
    const QJsonObject txBundle = QJsonDocument::fromJson(txFile.readAll()).object();

    // End-to-End CLI `tubecad_worker.exe --mode=replay-trace` on exact Track B2 L4_07 trace AND overlapping-AABB z=260 trace (< 12s + exact stateHash match + negative hash guard)
    for (const QString& caseKey : {QStringLiteral("l407"), QStringLiteral("overlapAabb")}) {
        Model::PartDocument traceDoc;
        Workspace::CadWorkspaceDocument traceWs(&traceDoc);
        const QJsonObject emptyProjJson = traceWs.serializeToJson(Workspace::CadWorkspaceDocument::kSchemaVersionV3);
        const QString hashBefore = traceWs.computeWorkspaceStateHash();

        Model::CadTransaction l407Tx;
        QString parseErr;
        assert(Model::CadTransaction::fromJson(txBundle.value(caseKey).toObject(), l407Tx, &parseErr));
        Model::ExecutedCadTransaction execOut;
        QString execErr;
        assert(traceWs.executeTransaction(l407Tx, &execOut, &execErr));
        const QString hashAfter = traceWs.computeWorkspaceStateHash();
        assert(!hashBefore.isEmpty() && !hashAfter.isEmpty() && hashBefore != hashAfter);
        const double expectedVolMm3 = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(traceWs.tubeAssembly().members()[0].activeShape())
                                    + TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(traceWs.tubeAssembly().members()[1].activeShape())
                                    + TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(traceWs.tubeAssembly().members()[2].activeShape());
        assert(expectedVolMm3 > 100000.0);

        const QString traceJsonlPath = QDir(tmpDir.path()).filePath(QStringLiteral("%1_auto_notch_tri_node_frame.tctrace.jsonl").arg(caseKey));
        {
            QFile tf(traceJsonlPath);
            assert(tf.open(QIODevice::WriteOnly | QIODevice::Truncate));
            const QJsonObject initLine{
                {QStringLiteral("kind"), QStringLiteral("workspace_init")},
                {QStringLiteral("workspaceProject"), emptyProjJson},
                {QStringLiteral("stateHash"), QString()}
            };
            const QJsonObject commitLine{
                {QStringLiteral("kind"), QStringLiteral("tx_commit")},
                {QStringLiteral("transaction"), l407Tx.toJson()},
                {QStringLiteral("stateHashBefore"), hashBefore},
                {QStringLiteral("stateHashAfter"), hashAfter}
            };
            tf.write(QJsonDocument(initLine).toJson(QJsonDocument::Compact) + '\n');
            tf.write(QJsonDocument(commitLine).toJson(QJsonDocument::Compact) + '\n');
        }

        const QString replayOutDir = QDir(tmpDir.path()).filePath(QStringLiteral("replay_%1_out").arg(caseKey));
        QProcess replayProc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString wDir = QFileInfo(workerExe).absolutePath();
        env.insert(QStringLiteral("PATH"), wDir + QDir::listSeparator() + env.value(QStringLiteral("PATH")));
        env.insert(QStringLiteral("QT_PLUGIN_PATH"), wDir);
        replayProc.setProcessEnvironment(env);

        QElapsedTimer replayTimer;
        replayTimer.start();
        replayProc.start(workerExe, {
            QStringLiteral("--mode=replay-trace"),
            QStringLiteral("--input"), traceJsonlPath,
            QStringLiteral("--output"), replayOutDir
        });
        const bool finishedFast = replayProc.waitForFinished(12000);
        const qint64 replayMs = replayTimer.elapsed();
        if (!finishedFast) {
            replayProc.kill();
            replayProc.waitForFinished(2000);
        }
        std::cout << "[SuiteF] CLI replay-trace " << caseKey.toStdString() << " elapsed=" << replayMs << " ms, finished=" << finishedFast << std::endl;
        assert(finishedFast && replayMs < 12000);
        assert(replayProc.exitStatus() == QProcess::NormalExit && replayProc.exitCode() == 0);

        QFile repFile(QDir(replayOutDir).filePath(QStringLiteral("replay_report.json")));
        assert(repFile.open(QIODevice::ReadOnly));
        const QJsonObject repObj = QJsonDocument::fromJson(repFile.readAll()).object();
        assert(repObj.value(QStringLiteral("success")).toBool());
        assert(repObj.value(QStringLiteral("replayedCommits")).toInt() == 1);
        assert(repObj.value(QStringLiteral("hashMatches")).toInt() == 2);
        assert(repObj.value(QStringLiteral("hashMismatches")).toInt(-1) == 0);
        assert(std::abs(repObj.value(QStringLiteral("finalVolumeMm3")).toDouble() - expectedVolMm3) <= 1e-3);
        assert(std::abs(repObj.value(QStringLiteral("finalRewardTotal")).toDouble() - 10.0) <= 1e-6);
        assert(repObj.value(QStringLiteral("orthoPngPaths")).toArray().size() == 1);
        assert(repObj.value(QStringLiteral("hlrSvgPaths")).toArray().size() == 1);
        assert(repObj.value(QStringLiteral("brepJsonPaths")).toArray().size() == 1);
        assert(QFileInfo(repObj.value(QStringLiteral("orthoPngPaths")).toArray()[0].toString()).size() > 1024);
        assert(QFileInfo(repObj.value(QStringLiteral("hlrSvgPaths")).toArray()[0].toString()).size() > 256);
        assert(QFileInfo(repObj.value(QStringLiteral("brepJsonPaths")).toArray()[0].toString()).size() > 256);

        if (caseKey != QStringLiteral("l407")) continue;

        // Negative edge case: tampered stateHashAfter MUST fail replay-trace with hashMismatches == 1
        const QString badTracePath = QDir(tmpDir.path()).filePath(QStringLiteral("L4_07_tampered_hash.tctrace.jsonl"));
        {
            QFile bf(badTracePath);
            assert(bf.open(QIODevice::WriteOnly | QIODevice::Truncate));
            const QJsonObject initLine{
                {QStringLiteral("kind"), QStringLiteral("workspace_init")},
                {QStringLiteral("workspaceProject"), emptyProjJson},
                {QStringLiteral("stateHash"), QString()}
            };
            const QJsonObject badCommit{
                {QStringLiteral("kind"), QStringLiteral("tx_commit")},
                {QStringLiteral("transaction"), l407Tx.toJson()},
                {QStringLiteral("stateHashBefore"), hashBefore},
                {QStringLiteral("stateHashAfter"), QStringLiteral("000000000000deadbeef0000")}
            };
            bf.write(QJsonDocument(initLine).toJson(QJsonDocument::Compact) + '\n');
            bf.write(QJsonDocument(badCommit).toJson(QJsonDocument::Compact) + '\n');
        }
        const QString badReplayDir = QDir(tmpDir.path()).filePath(QStringLiteral("replay_l407_tampered_out"));
        QProcess badProc;
        badProc.setProcessEnvironment(env);
        badProc.start(workerExe, {
            QStringLiteral("--mode=replay-trace"),
            QStringLiteral("--input"), badTracePath,
            QStringLiteral("--output"), badReplayDir
        });
        assert(badProc.waitForFinished(12000));
        assert(badProc.exitStatus() == QProcess::NormalExit && badProc.exitCode() != 0);
        QFile badRepFile(QDir(badReplayDir).filePath(QStringLiteral("replay_report.json")));
        assert(badRepFile.open(QIODevice::ReadOnly));
        const QJsonObject badRepObj = QJsonDocument::fromJson(badRepFile.readAll()).object();
        assert(!badRepObj.value(QStringLiteral("success")).toBool());
        assert(badRepObj.value(QStringLiteral("hashMatches")).toInt() == 1);
        assert(badRepObj.value(QStringLiteral("hashMismatches")).toInt() == 1);
    }
}

void testReviewerStep2HardeningRegressions()
{
    std::cout << "[Reviewer Step2] Open-Shell TIG, Geometric StateHash + Multi-Step Undo/Redo Replay & HLR Const Isolation..." << std::endl;

    // 1) Open TopoDS_Shell (5-sided open-front +Y hood, 0 TopAbs_SOLIDs, > 85 mm clear of torch)
    //    MUST NOT trigger false-positive solid-interior TIG collision, while close open shell & wire fallback work!
    {
        TubeCore::TubeFrameAssembly asmTubes;
        TubeCore::CutWeldMemberSpec hdr;
        hdr.name = QStringLiteral("HeaderY");
        hdr.role = TubeCore::TubeRole::MainHoop;
        hdr.startPoint = Eigen::Vector3d(0.0, -180.0, 0.0);
        hdr.endPoint = Eigen::Vector3d(0.0, 180.0, 0.0);
        hdr.outerDiameterMm = 48.3;
        hdr.wallThicknessMm = 3.0;
        const int hId = asmTubes.addCutWeldMember(hdr);

        TubeCore::CutWeldMemberSpec br;
        br.name = QStringLiteral("BranchNegX");
        br.role = TubeCore::TubeRole::CrossBar;
        br.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
        br.endPoint = Eigen::Vector3d(-160.0, 0.0, 0.0);
        br.outerDiameterMm = 38.0;
        br.wallThicknessMm = 2.5;
        const int bId = asmTubes.addCutWeldMember(br);
        assert(hId > 0 && bId > 0);

        // Build 5-face open TopoDS_Shell from box [-240..240, -240..240, -240..240] omitting the +Y face (open front!)
        const TopoDS_Shape refBox = BRepPrimAPI_MakeBox(gp_Pnt(-240.0, -240.0, -240.0), gp_Pnt(240.0, 240.0, 240.0)).Shape();
        TopoDS_Shell openHood;
        BRep_Builder bb;
        bb.MakeShell(openHood);
        int faceAdded = 0;
        for (TopExp_Explorer fExp(refBox, TopAbs_FACE); fExp.More(); fExp.Next()) {
            const TopoDS_Face f = TopoDS::Face(fExp.Current());
            BRepMesh_IncrementalMesh(f, 0.5);
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
            if (!tri.IsNull() && tri->NbNodes() >= 3) {
                const gp_Pnt n1 = tri->Node(1).Transformed(loc.Transformation());
                const gp_Pnt n2 = tri->Node(2).Transformed(loc.Transformation());
                const gp_Pnt n3 = tri->Node(3).Transformed(loc.Transformation());
                if (n1.Y() > 239.0 && n2.Y() > 239.0 && n3.Y() > 239.0) continue; // omit +Y face -> open shell!
            }
            bb.Add(openHood, f);
            ++faceAdded;
        }
        assert(faceAdded == 5);
        assert(!TopExp_Explorer(openHood, TopAbs_SOLID).More());

        const auto clearShellRep = TubeCore::TigTorchClearanceChecker::checkJunction(
            *asmTubes.member(bId), *asmTubes.member(hId), nullptr, {openHood});
        assert(clearShellRep.valid);
        std::cout << "  openHood >85mm clear: accessible=" << clearShellRep.accessibleCount
                  << "/" << clearShellRep.totalPoints << ", blocked=" << clearShellRep.blockedCount << std::endl;
        assert(clearShellRep.allAccessible && clearShellRep.blockedCount == 0);

        // Close open shell right across the weld seam (-X = -32 mm) MUST still detect collision!
        const TopoDS_Shape nearBox = BRepPrimAPI_MakeBox(gp_Pnt(-38.0, -60.0, -60.0), gp_Pnt(-30.0, 60.0, 60.0)).Shape();
        TopoDS_Shell nearOpenSheet;
        bb.MakeShell(nearOpenSheet);
        for (TopExp_Explorer fExp(nearBox, TopAbs_FACE); fExp.More(); fExp.Next()) {
            bb.Add(nearOpenSheet, fExp.Current());
            break; // single thin face sheet!
        }
        const auto nearSheetRep = TubeCore::TigTorchClearanceChecker::checkJunction(
            *asmTubes.member(bId), *asmTubes.member(hId), nullptr, {nearOpenSheet});
        assert(nearSheetRep.valid && nearSheetRep.blockedCount > 0 && !nearSheetRep.allAccessible);

        // Unmeshed 1D TopoDS_Wire fallback obstacle (extractDfmShapeMesh == false -> po.fallbackShape):
        // distant wire is fast & clear; intersecting wire at weld seam blocks!
        const TopoDS_Shape farWire = BRepBuilderAPI_MakePolygon(
            gp_Pnt(300.0, 300.0, 300.0), gp_Pnt(340.0, 300.0, 300.0), gp_Pnt(340.0, 340.0, 300.0), true).Wire();
        QElapsedTimer wireTimer;
        wireTimer.start();
        const auto farWireRep = TubeCore::TigTorchClearanceChecker::checkJunction(
            *asmTubes.member(bId), *asmTubes.member(hId), nullptr, {farWire});
        assert(farWireRep.valid && farWireRep.allAccessible && wireTimer.elapsed() < 500);
    }

    // 2) HlrSvgExporter::exportQuadSheetSvg MUST NOT overwrite fine Poly_Triangulation on const workspace shapes!
    {
        QTemporaryDir hlrTmp;
        assert(hlrTmp.isValid());
        Model::PartDocument pDoc;
        Workspace::CadWorkspaceDocument ws(&pDoc);
        TubeCore::CutWeldMemberSpec cw;
        cw.name = QStringLiteral("FineMeshedTube");
        cw.startPoint = Eigen::Vector3d(-120.0, 0.0, 0.0);
        cw.endPoint = Eigen::Vector3d(120.0, 0.0, 0.0);
        cw.outerDiameterMm = 48.3;
        cw.wallThicknessMm = 3.0;
        const int tid = ws.tubeAssembly().addCutWeldMember(cw);
        assert(tid > 0);

        const TopoDS_Shape& liveShape = ws.tubeAssembly().member(tid)->activeShape();
        BRepMesh_IncrementalMesh(liveShape, 0.08, Standard_False, 0.12, Standard_False);
        auto countShapeTris = [](const TopoDS_Shape& sh) {
            int total = 0;
            for (TopExp_Explorer exp(sh, TopAbs_FACE); exp.More(); exp.Next()) {
                TopLoc_Location loc;
                const Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(TopoDS::Face(exp.Current()), loc);
                if (!t.IsNull()) total += t->NbTriangles();
            }
            return total;
        };
        const int trisBeforeHlr = countShapeTris(liveShape);
        assert(trisBeforeHlr > 80);

        const auto svgRep = Workspace::HlrSvgExporter::exportQuadSheetSvg(
            ws, hlrTmp.filePath(QStringLiteral("const_check.svg")));
        assert(svgRep.success && svgRep.visibleSegmentCount > 0);
        const int trisAfterHlr = countShapeTris(liveShape);
        std::cout << "  HLR const mesh tris before=" << trisBeforeHlr << ", after=" << trisAfterHlr << std::endl;
        assert(trisAfterHlr == trisBeforeHlr);
    }

    // 3) Geometric Workspace StateHash sensitivity (moved tube / OD vs ID notch / multi-step undo-redo CLI replay)
    {
        const QString repoRoot = findRepoRoot();
        const QString workerExe = findWorkerExe();
        const QString pyExe = findPython3Exe();
        QTemporaryDir tmpDir;
        assert(tmpDir.isValid());

        const QString pyGen = tmpDir.filePath(QStringLiteral("gen_hash_cases.py"));
        const QString outJson = tmpDir.filePath(QStringLiteral("hash_cases.json"));
        {
            QFile f(pyGen);
            assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(R"PY(
import json, os, sys
repo_root, out_p = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(repo_root, "tools", "tubecad-ai-sidecar"))
from tubecad_sidecar import compile_tubescript

base_tubes = (
    "hoop = ws.bent_tube(pi_points=[(-340.0, 0.0, 0.0), (-340.0, 0.0, 540.0), (340.0, 0.0, 540.0), (340.0, 0.0, 0.0)],\n"
    "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
    "door_bar = ws.cut_weld_tube(start=(-340.0, 0.0, 180.0), end=(-340.0, 400.0, 180.0),\n"
    "                            od=38.0, wall=2.5, role='DoorBar', name='DoorBar')\n"
    "cross_bar = ws.cut_weld_tube(start=(-340.0, 0.0, 360.0), end=(340.0, 0.0, 360.0),\n"
    "                             od=38.0, wall=2.5, role='CrossBar', name='CrossBar')\n"
)
moved_tubes = (
    "hoop = ws.bent_tube(pi_points=[(-340.0, 0.0, 0.0), (-340.0, 0.0, 540.0), (340.0, 0.0, 540.0), (340.0, 0.0, 0.0)],\n"
    "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
    "door_bar = ws.cut_weld_tube(start=(-340.0, 0.0, 260.0), end=(-340.0, 400.0, 260.0),\n"
    "                            od=38.0, wall=2.5, role='DoorBar', name='DoorBarMoved')\n"
    "cross_bar = ws.cut_weld_tube(start=(-340.0, 0.0, 360.0), end=(340.0, 0.0, 360.0),\n"
    "                             od=38.0, wall=2.5, role='CrossBar', name='CrossBar')\n"
)
json.dump({
    "step1Unnotched": compile_tubescript(base_tubes, "Step1Unnotched"),
    "step2AutoNotchId": compile_tubescript("ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n", "Step2AutoNotchId"),
    "step2AutoNotchOd": compile_tubescript("ws.auto_notch_all(mode='OuterDiameter', weld_gap=0.0)\n", "Step2AutoNotchOd"),
    "fullZ180": compile_tubescript(base_tubes + "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n", "FullZ180"),
    "fullZ260": compile_tubescript(moved_tubes + "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n", "FullZ260"),
}, open(out_p, "w", encoding="utf-8"))
)PY");
        }
        {
            QProcess p;
            p.start(pyExe, {pyGen, repoRoot, outJson});
            assert(p.waitForFinished(15000) && p.exitCode() == 0);
        }
        QFile jf(outJson);
        assert(jf.open(QIODevice::ReadOnly));
        const QJsonObject bundle = QJsonDocument::fromJson(jf.readAll()).object();

        auto parseTx = [&](const QString& k) {
            Model::CadTransaction tx;
            QString err;
            assert(Model::CadTransaction::fromJson(bundle.value(k).toObject(), tx, &err));
            return tx;
        };

        Workspace::CadWorkspaceDocument ws180, ws260;
        const QString hEmpty = ws180.computeWorkspaceStateHash();
        assert(ws180.executeTransaction(parseTx(QStringLiteral("fullZ180"))));
        assert(ws260.executeTransaction(parseTx(QStringLiteral("fullZ260"))));
        const QString h180 = ws180.computeWorkspaceStateHash();
        const QString h260 = ws260.computeWorkspaceStateHash();
        std::cout << "  h180=" << h180.toStdString() << " vs h260=" << h260.toStdString() << std::endl;
        assert(h180 != h260); // Moving DoorBar by +80mm in Z MUST change workspace state hash!

        // Multi-step commit -> auto_notch_all -> undo -> redo + ID vs OD notch distinction!
        Workspace::CadWorkspaceDocument wsMulti;
        const QJsonObject emptyProj = wsMulti.serializeToJson(Workspace::CadWorkspaceDocument::kSchemaVersionV3);
        Model::ExecutedCadTransaction ex1, ex2Id, ex2Od;
        assert(wsMulti.executeTransaction(parseTx(QStringLiteral("step1Unnotched")), &ex1));
        const QString hAfterStep1 = wsMulti.computeWorkspaceStateHash();
        assert(wsMulti.executeTransaction(parseTx(QStringLiteral("step2AutoNotchId")), &ex2Id));
        const QString hAfterNotchId = wsMulti.computeWorkspaceStateHash();
        assert(hAfterStep1 != hAfterNotchId);

        assert(wsMulti.undoExecutedTransaction(ex2Id));
        assert(wsMulti.computeWorkspaceStateHash() == hAfterStep1);
        assert(wsMulti.executeTransaction(parseTx(QStringLiteral("step2AutoNotchOd")), &ex2Od));
        const QString hAfterNotchOd = wsMulti.computeWorkspaceStateHash();
        assert(hAfterNotchId != hAfterNotchOd); // InnerDiameter vs OuterDiameter notch MUST have distinct hashes!
        assert(wsMulti.undoExecutedTransaction(ex2Od));
        assert(wsMulti.computeWorkspaceStateHash() == hAfterStep1);

        // Re-apply ID notch -> undo -> redo and verify via CLI --mode=replay-trace!
        assert(wsMulti.executeTransaction(parseTx(QStringLiteral("step2AutoNotchId")), &ex2Id));
        assert(wsMulti.computeWorkspaceStateHash() == hAfterNotchId);

        const QString multiTrace = tmpDir.filePath(QStringLiteral("multi_undo_redo.tctrace.jsonl"));
        {
            QFile tf(multiTrace);
            assert(tf.open(QIODevice::WriteOnly | QIODevice::Truncate));
            auto writeLine = [&](const QJsonObject& o) {
                tf.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
            };
            writeLine({{QStringLiteral("kind"), QStringLiteral("workspace_init")}, {QStringLiteral("workspaceProject"), emptyProj}, {QStringLiteral("stateHash"), hEmpty}});
            writeLine({{QStringLiteral("kind"), QStringLiteral("tx_commit")}, {QStringLiteral("transaction"), ex1.transaction().toJson()}, {QStringLiteral("stateHashBefore"), hEmpty}, {QStringLiteral("stateHashAfter"), hAfterStep1}});
            writeLine({{QStringLiteral("kind"), QStringLiteral("tx_commit")}, {QStringLiteral("transaction"), ex2Id.transaction().toJson()}, {QStringLiteral("stateHashBefore"), hAfterStep1}, {QStringLiteral("stateHashAfter"), hAfterNotchId}});
            writeLine({{QStringLiteral("kind"), QStringLiteral("tx_undo")}, {QStringLiteral("stateHashRestored"), hAfterStep1}});
            writeLine({{QStringLiteral("kind"), QStringLiteral("tx_redo")}, {QStringLiteral("stateHashAfter"), hAfterNotchId}});
        }

        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString wDir = QFileInfo(workerExe).absolutePath();
        env.insert(QStringLiteral("PATH"), wDir + QDir::listSeparator() + env.value(QStringLiteral("PATH")));
        env.insert(QStringLiteral("QT_PLUGIN_PATH"), wDir);

        const QString multiOut = tmpDir.filePath(QStringLiteral("replay_multi_out"));
        QProcess rp;
        rp.setProcessEnvironment(env);
        rp.start(workerExe, {QStringLiteral("--mode=replay-trace"), QStringLiteral("--input"), multiTrace, QStringLiteral("--output"), multiOut});
        assert(rp.waitForFinished(15000) && rp.exitCode() == 0);
        QFile rf(QDir(multiOut).filePath(QStringLiteral("replay_report.json")));
        assert(rf.open(QIODevice::ReadOnly));
        const QJsonObject rObj = QJsonDocument::fromJson(rf.readAll()).object();
        assert(rObj.value(QStringLiteral("success")).toBool());
        assert(rObj.value(QStringLiteral("replayedCommits")).toInt() == 2);
        assert(rObj.value(QStringLiteral("replayedUndos")).toInt() == 1);
        assert(rObj.value(QStringLiteral("replayedRedos")).toInt() == 1);
        assert(rObj.value(QStringLiteral("hashMatches")).toInt() == 7);
        assert(rObj.value(QStringLiteral("hashMismatches")).toInt(-1) == 0);

        // Negative geometric tamper test: substituting fullZ260 transaction while keeping h180 stateHashAfter MUST fail replay-trace!
        const QString geomTamperTrace = tmpDir.filePath(QStringLiteral("geom_tamper.tctrace.jsonl"));
        {
            QFile tf(geomTamperTrace);
            assert(tf.open(QIODevice::WriteOnly | QIODevice::Truncate));
            tf.write(QJsonDocument(QJsonObject{{QStringLiteral("kind"), QStringLiteral("workspace_init")}, {QStringLiteral("workspaceProject"), emptyProj}, {QStringLiteral("stateHash"), hEmpty}}).toJson(QJsonDocument::Compact) + '\n');
            tf.write(QJsonDocument(QJsonObject{{QStringLiteral("kind"), QStringLiteral("tx_commit")}, {QStringLiteral("transaction"), parseTx(QStringLiteral("fullZ260")).toJson()}, {QStringLiteral("stateHashBefore"), hEmpty}, {QStringLiteral("stateHashAfter"), h180}}).toJson(QJsonDocument::Compact) + '\n');
        }
        const QString tamperOut = tmpDir.filePath(QStringLiteral("replay_geom_tamper_out"));
        QProcess bp;
        bp.setProcessEnvironment(env);
        bp.start(workerExe, {QStringLiteral("--mode=replay-trace"), QStringLiteral("--input"), geomTamperTrace, QStringLiteral("--output"), tamperOut});
        assert(bp.waitForFinished(15000) && bp.exitCode() != 0);
    }

    // 4) Nested Multi-Shell Cavity TopoDS_Solid (OuterBox \ InnerCavity, 0 free edges) AND
    //    Mixed TopoDS_Compound (open TopoDS_Shell + closed TopoDS_Solid burying tool) for BOTH TIG & DIN 3124 Wrench!
    {
        TubeCore::TubeFrameAssembly cavTubes;
        TubeCore::CutWeldMemberSpec hdr;
        hdr.name = QStringLiteral("CavHeader");
        hdr.role = TubeCore::TubeRole::MainHoop;
        hdr.startPoint = Eigen::Vector3d(0.0, -120.0, 0.0);
        hdr.endPoint = Eigen::Vector3d(0.0, 120.0, 0.0);
        hdr.outerDiameterMm = 48.3;
        hdr.wallThicknessMm = 3.0;
        const int hId = cavTubes.addCutWeldMember(hdr);

        TubeCore::CutWeldMemberSpec br;
        br.name = QStringLiteral("CavBranch");
        br.role = TubeCore::TubeRole::CrossBar;
        br.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
        br.endPoint = Eigen::Vector3d(-110.0, 0.0, 0.0);
        br.outerDiameterMm = 38.0;
        br.wallThicknessMm = 2.5;
        const int bId = cavTubes.addCutWeldMember(br);
        assert(hId > 0 && bId > 0);

        const TopoDS_Shape outerBox = BRepPrimAPI_MakeBox(gp_Pnt(-240.0, -240.0, -240.0), gp_Pnt(240.0, 240.0, 240.0)).Shape();
        const TopoDS_Shape innerVoid = BRepPrimAPI_MakeBox(gp_Pnt(-180.0, -180.0, -180.0), gp_Pnt(180.0, 180.0, 180.0)).Shape();
        BRepAlgoAPI_Cut cavCut(outerBox, innerVoid);
        cavCut.SetRunParallel(Standard_False);
        cavCut.Build();
        assert(cavCut.IsDone() && !cavCut.Shape().IsNull());
        const TopoDS_Shape hollowEnclosure = cavCut.Shape();

        // Inside the [-180..180]^3 hollow cavity: both TIG torch (24/24) and DIN 3124 wrench MUST be clear!
        const auto tigCavRep = TubeCore::TigTorchClearanceChecker::checkJunction(
            *cavTubes.member(bId), *cavTubes.member(hId), nullptr, {hollowEnclosure});
        assert(tigCavRep.valid && tigCavRep.allAccessible && tigCavRep.blockedCount == 0);

        const auto wrenchCavRep = Model::VirtualWrenchClearanceChecker::check(
            Eigen::Vector3d(0.0, 0.0, 0.0), Eigen::Vector3d(0.0, 0.0, 1.0), 9.25, 50.0, nullptr, {hollowEnclosure});
        assert(wrenchCavRep.clear && !wrenchCavRep.bodyCollision);

        // Mixed TopoDS_Compound: 1 open TopoDS_Shell face + 1 closed solid [-240..240]^3 completely burying torch & wrench!
        BRep_Builder bb;
        TopoDS_Shell singleFaceShell;
        bb.MakeShell(singleFaceShell);
        for (TopExp_Explorer fExp(BRepPrimAPI_MakeBox(gp_Pnt(260.0, -20.0, -20.0), gp_Pnt(265.0, 20.0, 20.0)).Shape(), TopAbs_FACE);
             fExp.More(); fExp.Next()) {
            bb.Add(singleFaceShell, fExp.Current());
            break;
        }
        TopoDS_Compound mixedComp;
        bb.MakeCompound(mixedComp);
        bb.Add(mixedComp, singleFaceShell);
        bb.Add(mixedComp, outerBox);

        const auto tigMixedRep = TubeCore::TigTorchClearanceChecker::checkJunction(
            *cavTubes.member(bId), *cavTubes.member(hId), nullptr, {mixedComp});
        assert(tigMixedRep.valid && tigMixedRep.blockedCount == tigMixedRep.totalPoints && !tigMixedRep.allAccessible);

        const auto wrenchMixedRep = Model::VirtualWrenchClearanceChecker::check(
            Eigen::Vector3d(0.0, 0.0, 0.0), Eigen::Vector3d(0.0, 0.0, 1.0), 9.25, 50.0, nullptr, {mixedComp});
        assert(!wrenchMixedRep.clear && wrenchMixedRep.bodyCollision);
    }

    // 5) Axially Re-Clocked 90-deg Saddle Notch StateHash Sensitivity (same Volume, Area, COM=(0,0,zc), start/end!)
    {
        auto buildSingleClockedVerticalTubeWs = [](bool headerAlongY) {
            Workspace::CadWorkspaceDocument ws;
            TubeCore::CutWeldMemberSpec vSpec;
            vSpec.name = QStringLiteral("VertCol");
            vSpec.role = TubeCore::TubeRole::CrossBar;
            vSpec.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
            vSpec.endPoint = Eigen::Vector3d(0.0, 0.0, 300.0);
            vSpec.outerDiameterMm = 48.3;
            vSpec.wallThicknessMm = 3.0;
            const int vId = ws.tubeAssembly().addCutWeldMember(vSpec);

            TubeCore::TubeFrameAssembly hdrTmp;
            TubeCore::CutWeldMemberSpec hSpec;
            hSpec.name = QStringLiteral("ClockHdr");
            hSpec.role = TubeCore::TubeRole::MainHoop;
            hSpec.startPoint = headerAlongY ? Eigen::Vector3d(0.0, -150.0, 300.0) : Eigen::Vector3d(-150.0, 0.0, 300.0);
            hSpec.endPoint = headerAlongY ? Eigen::Vector3d(0.0, 150.0, 300.0) : Eigen::Vector3d(150.0, 0.0, 300.0);
            hSpec.outerDiameterMm = 48.3;
            hSpec.wallThicknessMm = 3.0;
            const int hId = hdrTmp.addCutWeldMember(hSpec);
            assert(vId > 0 && hId > 0);

            TubeCore::NotchRequest nReq;
            nReq.branchId = vId;
            nReq.headerId = hId;
            nReq.wallMode = TubeCore::LaserWallMode::InnerDiameter;
            const auto nRes = TubeCore::TubeNotchEngine::applyNotchToShape(
                *ws.tubeAssembly().member(vId), ws.tubeAssembly().member(vId)->activeShape(), *hdrTmp.member(hId), nReq);
            assert(nRes.success && !nRes.notchedShape.IsNull());
            ws.tubeAssembly().setNotchedShape(vId, nRes.notchedShape);
            return ws.computeWorkspaceStateHash();
        };
        const QString hClock0 = buildSingleClockedVerticalTubeWs(false);
        const QString hClock90 = buildSingleClockedVerticalTubeWs(true);
        std::cout << "  hClock0=" << hClock0.toStdString() << " vs hClock90=" << hClock90.toStdString() << std::endl;
        assert(hClock0 != hClock90); // 90-deg re-clocked saddle notch MUST NOT collide on computeWorkspaceStateHash!
    }

    // 6) LocalIpcBridge GhostPreview Delta on Already-Notched Tube (hasNotch: true -> true) + Cross-PID live_session Guard!
    {
        Model::PartDocument pDoc;
        Workspace::CadWorkspaceDocument ws(&pDoc);
        // Add an untouched solid plate B1 + 3 tubes (T1 left header, T3 right header, T2 brace ALREADY notched on left!)
        Model::Sketch* sk = pDoc.addSketch(Geometry::Plane::XY());
        auto* p0 = sk->addPoint(-30.0, -20.0); auto* p1 = sk->addPoint(30.0, -20.0);
        auto* p2 = sk->addPoint(30.0, 20.0);   auto* p3 = sk->addPoint(-30.0, 20.0);
        sk->addLine(p0, p1); sk->addLine(p1, p2); sk->addLine(p2, p3); sk->addLine(p3, p0);

        Model::CadTransaction basePlateTx;
        Model::CreateFeatureOp extOp;
        extOp.featureId = -100;
        extOp.typeId = QStringLiteral("solid.extrude");
        extOp.name = QStringLiteral("UntouchedPlate");
        extOp.params.setObjectRef(QStringLiteral("sketchId"), sk->id());
        extOp.params.setLength(QStringLiteral("depthMm"), 8.0);
        basePlateTx.ops.push_back(extOp);
        assert(ws.executeTransaction(basePlateTx));
        assert(pDoc.bodyRegistry().activeCount() == 1);

        TubeCore::CutWeldMemberSpec hLeft{0, QStringLiteral("LeftHdr"), TubeCore::TubeRole::MainHoop,
                                          Eigen::Vector3d(-200.0, -120.0, 80.0), Eigen::Vector3d(-200.0, 120.0, 80.0), 48.3, 3.0};
        TubeCore::CutWeldMemberSpec brace{0, QStringLiteral("SpanBrace"), TubeCore::TubeRole::CrossBar,
                                          Eigen::Vector3d(-200.0, 0.0, 80.0), Eigen::Vector3d(200.0, 0.0, 80.0), 38.0, 2.5};
        TubeCore::CutWeldMemberSpec hRight{0, QStringLiteral("RightHdr"), TubeCore::TubeRole::MainHoop,
                                           Eigen::Vector3d(200.0, -120.0, 80.0), Eigen::Vector3d(200.0, 120.0, 80.0), 48.3, 3.0};
        const int tLeft = ws.tubeAssembly().addCutWeldMember(hLeft);
        const int tBrace = ws.tubeAssembly().addCutWeldMember(brace);
        const int tRight = ws.tubeAssembly().addCutWeldMember(hRight);
        assert(tLeft > 0 && tBrace > 0 && tRight > 0);

        Model::CadTransaction firstNotchTx;
        Model::WorkspaceDomainOp n1;
        n1.domainTypeId = QStringLiteral("tube.notch");
        n1.params.setInt(QStringLiteral("branchId"), tBrace);
        n1.params.setInt(QStringLiteral("headerId"), tLeft);
        n1.params.setString(QStringLiteral("wallMode"), QStringLiteral("InnerDiameter"));
        firstNotchTx.ops.push_back(n1);
        assert(ws.executeTransaction(firstNotchTx));
        assert(ws.tubeAssembly().member(tBrace)->hasNotch); // Already notched!

        Workspace::LocalIpcBridge bridge(&ws);
        Model::CadTransaction secondNotchTx;
        Model::WorkspaceDomainOp n2;
        n2.domainTypeId = QStringLiteral("tube.notch");
        n2.params.setInt(QStringLiteral("branchId"), tBrace);
        n2.params.setInt(QStringLiteral("headerId"), tRight);
        n2.params.setString(QStringLiteral("wallMode"), QStringLiteral("InnerDiameter"));
        secondNotchTx.ops.push_back(n2);

        Workspace::GhostProposal ghostProp;
        QString gErr;
        assert(bridge.buildAndStageGhostProposal(secondNotchTx, Workspace::VerifyOptions{}, &ghostProp, &gErr));
        int previewSolids = 0;
        for (TopExp_Explorer sExp(ghostProp.previewShape, TopAbs_SOLID); sExp.More(); sExp.Next()) ++previewSolids;
        std::cout << "  re-notched tube ghost previewSolids=" << previewSolids << " (expected 1)" << std::endl;
        assert(previewSolids == 1); // ONLY the newly re-notched brace T2 — 0 duplication of B1, T1, T3!

        // Cross-PID live_session.json guard: tearing down an L0 controller MUST NOT clobber another live server's manifest!
        QTemporaryDir sessDir;
        assert(sessDir.isValid());
        const QByteArray prevEnvQ = qgetenv("TUBECAD_COPILOT_QUEUE_DIR");
        qputenv("TUBECAD_COPILOT_QUEUE_DIR", sessDir.path().toUtf8());
        bridge.setLevel(Workspace::CopilotLevel::L3_GoalAgent);
        assert(bridge.isListening());
        const QString liveManifest = QDir(sessDir.path()).filePath(QStringLiteral("live_session.json"));
        {
            QFile mf(liveManifest);
            assert(mf.open(QIODevice::WriteOnly | QIODevice::Truncate));
            mf.write(QJsonDocument(QJsonObject{
                {QStringLiteral("active"), true},
                {QStringLiteral("pid"), 999999}, // Simulate another live TubeCAD.exe PID owning bridge.serverName()!
                {QStringLiteral("level"), QStringLiteral("L3 Agent")},
                {QStringLiteral("pipeName"), bridge.serverName()}
            }).toJson());
        }
        {
            QUndoStack uStack;
            QWidget dummyHost;
            SpatialCopilotController secondaryCopilot(&ws, &uStack, nullptr, &dummyHost, nullptr);
            // secondaryCopilot destructor calls syncLiveSessionManifest(true) -> must NOT clobber PID 999999's live pipe!
        }
        {
            QFile mf(liveManifest);
            assert(mf.open(QIODevice::ReadOnly));
            const QJsonObject afterObj = QJsonDocument::fromJson(mf.readAll()).object();
            assert(afterObj.value(QStringLiteral("active")).toBool() == true);
            assert(afterObj.value(QStringLiteral("pid")).toInteger() == 999999);
            assert(afterObj.value(QStringLiteral("pipeName")).toString() == bridge.serverName());
        }
        if (prevEnvQ.isEmpty()) qunsetenv("TUBECAD_COPILOT_QUEUE_DIR");
        else qputenv("TUBECAD_COPILOT_QUEUE_DIR", prevEnvQ);
    }
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    QTemporaryDir defaultQueueIsolation;
    assert(defaultQueueIsolation.isValid());
    qputenv("TUBECAD_COPILOT_QUEUE_DIR", defaultQueueIsolation.path().toUtf8());
    QApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--only-reviewer-step2"))) {
        testReviewerStep2HardeningRegressions();
        std::cout << "[Stage4Branch2PromptPackAndLiveBridgeTest] REVIEWER STEP2 PASSED!" << std::endl;
        return 0;
    }
    if (app.arguments().contains(QStringLiteral("--only-l407-replay"))) {
        testL407ReplayTraceCliRegression();
        testReviewerStep2HardeningRegressions();
        std::cout << "[Stage4Branch2PromptPackAndLiveBridgeTest] L4_07 REPLAY-TRACE PASSED!" << std::endl;
        return 0;
    }
    if (app.arguments().contains(QStringLiteral("--only-suite-f"))) {
        testSuiteF_L407DualLegNotchAndSandboxWorkerCrashIsolation();
        testL407ReplayTraceCliRegression();
        testReviewerStep2HardeningRegressions();
        std::cout << "[Stage4Branch2PromptPackAndLiveBridgeTest] SUITE F PASSED!" << std::endl;
        return 0;
    }
    testSuiteA_PromptPackAndZeroLeakageAudit();
    testSuiteB_HeaderAuthRetryBackoffAndFailedScriptRepair();
    testSuiteC_BlindCheckpointedEvalHarness();
    testSuiteD_LiveCopilotAntigravityBridgePushAndPull();
    testSuiteE_ReviewerAdversarialRegression();
    testSuiteF_L407DualLegNotchAndSandboxWorkerCrashIsolation();
    testL407ReplayTraceCliRegression();
    testReviewerStep2HardeningRegressions();
    std::cout << "[Stage4Branch2PromptPackAndLiveBridgeTest] ALL SUITES A..F PASSED!" << std::endl;
    return 0;
}
