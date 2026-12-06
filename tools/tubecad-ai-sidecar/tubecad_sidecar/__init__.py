"""TubeCAD Dual-Native AI Sidecar (MCP Client, Safe TubeScript Compiler, Prompt Pack & 2-Phase Verifier Orchestrator)."""

from . import prompt_builder
from .tubescript_compiler import TubeScriptCompileError, TubeScriptSecurityError, compile_tubescript
from .mcp_worker_pool import (
    LocalNamedPipeRpcClient,
    McpStdioWorkerClient,
    McpWorkerPool,
    make_worker_crash_verify_report,
)
from .providers import (
    AntigravityBridgeProvider,
    BaseCadAiProvider,
    CandidateProposal,
    GeminiProvider,
    MockDeterministicProvider,
    OpenAiCompatibleProvider,
    VisualQaResult,
    create_provider,
    evaluate_sensor_vqa_checklist,
)
from .orchestrator import SidecarOrchestrator

__all__ = [
    "prompt_builder",
    "TubeScriptCompileError",
    "TubeScriptSecurityError",
    "compile_tubescript",
    "McpStdioWorkerClient",
    "McpWorkerPool",
    "LocalNamedPipeRpcClient",
    "make_worker_crash_verify_report",
    "BaseCadAiProvider",
    "CandidateProposal",
    "VisualQaResult",
    "MockDeterministicProvider",
    "AntigravityBridgeProvider",
    "OpenAiCompatibleProvider",
    "GeminiProvider",
    "create_provider",
    "evaluate_sensor_vqa_checklist",
    "SidecarOrchestrator",
]
