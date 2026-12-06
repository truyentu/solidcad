# SC-G0-01 — Computer Use runtime repair

Date: 2026-11-11 (Asia/Bangkok). State: VERIFIED_RUNTIME_AND_NATIVE_INVENTORY, screenshot/TubeCAD GUI not tested. User authorizes repair after the helper recheck. Acceptance/spec0.2 and CAD scope are unchanged.

## Evidence and scope

- Both node_repl and CUA fail before user code: `failed to write kernel assets: The system cannot find the path specified. (os error 3)`. Node/CUA kernel resets do not resolve it.
- TEMP root and runtime binaries exist. A running Node kernel points to `Temp/.tmpxdEAdV/kernel.js`, but both file and parent directory are absent. This proves a missing runtime temp directory exists; it does not yet identify the failing session's directory or what removed it.
- Read-only process ancestry identifies the current exec host as Codex PID6564, with its direct node_repl child PID5612. All process IDs must be revalidated before use.
- Official OpenAI documentation search has no exact-error result. [Plugin troubleshooting](https://developers.openai.com/plugins/deploy/troubleshooting) supports isolating client/server boundaries and collecting diagnostics, not a specific kernel-assets remedy.

## Execution plan

1. Preserve the failing supported-tool calls as RED evidence. Inspect only the current session's verified node_repl descendants for literal temporary directory paths; do not dump general process memory or credentials to disk/output.
2. If an exact missing runtime-owned `.tmpXXXXXX` directory is established, validate it is directly under the user's TEMP root, has no existing file/reparse conflict and belongs to the selected live launcher. Record a concrete repair proposal before mutation.
3. Recreate only the verified missing empty directory with sandbox escalation. Do not copy/patch kernel code, delete files, change settings, kill/spawn helpers or terminate the host. Let the existing supported runtime write its own assets.
4. Verify with the real node_repl tool, then a fresh Sky window inventory. Verify CUA separately if its own initialization still fails; do not infer CUA/GUI success from a generic JS result.
5. Record actual outcome, changed files, recovery boundaries and next action in status/work log. Do not launch TubeCAD or rerun CAD build/tests for a runtime-only repair.

## Acceptance

- Runtime initialization executes a simple JS probe through the supported tool.
- Fresh `sky.list_windows()` returns normally, or any distinct helper error is recorded separately.
- No production project/runtime code, credentials, privacy/access settings or unrelated process is changed.
- Any unresolved native-helper/CUA/GUI acceptance remains open.

## Concrete repair proposal

Read-only diagnostic against the verified current-session launcher PID5612/parent6564 returned exactly one literal TEMP directory: `C:\Users\admin\AppData\Local\Temp\.tmplqWfMG`. It is absent, with a validated direct parent under TEMP. Recreate only this empty directory after revalidating the live launcher, path and no existing/reparse conflict. The supported runtime must regenerate `kernel.js`/`package.json` itself; success is determined by the real JS/inventory tools, not directory existence alone.

After directory recreation, real node_repl JS and @oai/sky initialization pass; `sky.list_windows()` returns15 windows/0 TubeCAD. CUA remains a separate failing path. Verified ancestry identifies CUA wrapper24128 under current host6564, with node_repl child24340; the same read-only diagnostic returns exactly one absent directory `C:\Users\admin\AppData\Local\Temp\.tmpVDcEc2`. Apply the same empty-directory-only repair with fresh ancestry validation, then retest CUA separately.

## Verified outcome

- Both proposals executed successfully through approved escalated shell commands; [JS restoration](../../../../debug_output/mini-cad-g0-01/20261111_runtime_repair/directory-restoration.json), [CUA restoration](../../../../debug_output/mini-cad-g0-01/20261111_runtime_repair/cua-directory-restoration.json). Exactly two absent empty TEMP directories recreated. Existing runtime regenerates its own asset files; both generated kernel.js hashes match. No asset code copied or patched.
- Supported node_repl prints `NODE_REPL_RUNTIME_PROBE_OK`; @oai/sky import prints `SKY_INITIALIZED`. Fresh sky.list_windows returns15 windows/0 TubeCAD normally. Supported CUA getState returns native apps; completion summary received. No active-request error in these new native inventory calls.
- CUA separately reports browser access host unavailable. Browser connection is outside this native-runtime repair; no browser operation attempted. No screenshot, actual TubeCAD launch/input/render or CAD acceptance inferred from inventory.
- [Final summary](../../../../debug_output/mini-cad-g0-01/20261111_runtime_repair/summary.json): source403/delta0 against recorded freeze. No production/build/test/SDK/source change, deletion, process stop, host restart, security/privacy change or CAD test rerun.
- Direct cause established: running launcher state referenced TEMP asset directories that no longer existed. What removed those directories remains unknown. One-off diagnostic/restore scripts contain verified current process/path values and must not be reused without fresh identity/path evidence.
- Runtime repair complete. Next Mini CAD action remains one uniquely owned TubeCAD GUI smoke under existing authorization/sandbox requirements, using fresh inventory and actual screenshot/AX. F12/Q01/G0 remain open.
