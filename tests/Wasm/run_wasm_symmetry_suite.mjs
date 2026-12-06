// tests/Wasm/run_wasm_symmetry_suite.mjs
// Official Web-P1 Node.js <-> Windows x64 Symmetry Acceptance Suite (W1-T1 .. W1-T6, SPEC-WEB-P1-v1.0 §3).

import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import {
  WasmKernelClient,
  WsReferenceWorkerClient,
  decodeTcmsPacket,
  decodeTcexPacket,
} from './wasm_and_ws_clients.mjs';
import {
  ConstraintType,
  pv,
  make37DegObliquePlane,
  buildOblique37ConstrainedSketchSnapshot,
  buildConstrainedRectPlateSnapshot,
  buildWavyBinaryStlBuffer,
} from './wasm_cad_tx_builders.mjs';

const repoRoot = path.resolve(import.meta.dirname, '../..');
const wasmMjsPath = path.join(repoRoot, 'out/wasm-sdk/dist/tubecad_kernel.mjs');
const workerExePath = path.join(repoRoot, 'out/vscode-build/bin/Release/tubecad_worker.exe');
const pg1StlPath = path.join(repoRoot, 'PG1_aligned.stl');
const reportDir = path.join(repoRoot, 'debug_output/web-p1');
const reportJsonPath = path.join(reportDir, 'wasm_symmetry_suite_report.json');

function relDiff(a, b) {
  return Math.abs(a - b) / Math.max(1.0, Math.abs(a), Math.abs(b));
}

async function resetBothWorkspaces(wasm, x64) {
  const [rw, rx] = await Promise.all([wasm.call('workspace.load', {}), x64.call('workspace.load', {})]);
  assert.ok(!rw.json.error && !rx.json.error);
  assert.equal(rw.json.result.stateHash, rx.json.result.stateHash);
}

// ============================================================================
// W1-T1: SolveSpace on 37° Oblique Plane & SlvsFatalErrorException Recovery
// ============================================================================
async function runW1_T1(wasm, x64) {
  console.log('\n=== [W1-T1] SolveSpace 37° Oblique Sketch + SK2D Projection + Conflict & SlvsFatalErrorException Recovery ===');
  await resetBothWorkspaces(wasm, x64);

  const obPlane = make37DegObliquePlane([15.0, -25.0, 40.0]);
  const txCreateOblique = {
    actor: 'UserCard',
    intentSummary: 'W1-T1 37deg oblique constrained sketch',
    ops: [
      {
        op: 'CreateSketchOp',
        sketchId: -101,
        name: 'Oblique37Sketch',
        supportKind: 'Plane',
        plane: pv.plane(obPlane.origin, obPlane.normal, obPlane.xAxis),
        initialSnapshot: buildOblique37ConstrainedSketchSnapshot({ includeConflict: false }),
      },
    ],
  };

  const [cw, cx] = await Promise.all([
    wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', returnSceneTcms: true, transaction: txCreateOblique }),
    x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', returnSceneTcms: true, transaction: txCreateOblique }),
  ]);
  assert.ok(!cw.json.error, `Wasm W1-T1 commit error: ${JSON.stringify(cw.json.error)}`);
  assert.ok(!cx.json.error, `x64 W1-T1 commit error: ${JSON.stringify(cx.json.error)}`);

  const [sw, sx, serW, serX] = await Promise.all([
    wasm.call('workspace.capture_snapshot', { detailLevel: 'Full' }),
    x64.call('workspace.capture_snapshot', { detailLevel: 'Full' }),
    wasm.call('workspace.serialize', { schemaVersion: 3 }),
    x64.call('workspace.serialize', { schemaVersion: 3 }),
  ]);

  const skNodeW = sw.json.result.parametricDag.nodes.find((n) => n.type === 'sketch');
  const skNodeX = sx.json.result.parametricDag.nodes.find((n) => n.type === 'sketch');
  assert.equal(skNodeW.dof, 0, 'Expected DOF === 0 on Wasm');
  assert.equal(skNodeX.dof, 0, 'Expected DOF === 0 on x64');
  assert.equal(skNodeW.hasConflicts, false);

  // Compare solved 2D coordinates & radii between Wasm and x64 (<= 1e-6 mm)
  const wSk = serW.json.result.projectJson.sketches[0];
  const xSk = serX.json.result.projectJson.sketches[0];
  assert.equal(wSk.entities.length, xSk.entities.length);
  let maxSolvedDiffMm = 0.0;
  let checkedPoints = 0;
  let checkedCircles = 0;
  for (let i = 0; i < wSk.entities.length; i++) {
    const we = wSk.entities[i];
    const xe = xSk.entities[i];
    assert.equal(we.type, xe.type);
    if (we.type === 'Point') {
      const dx = Math.abs(we.x - xe.x);
      const dy = Math.abs(we.y - xe.y);
      maxSolvedDiffMm = Math.max(maxSolvedDiffMm, dx, dy);
      checkedPoints++;
    } else if (we.type === 'Circle') {
      maxSolvedDiffMm = Math.max(maxSolvedDiffMm, Math.abs(we.radius - xe.radius));
      checkedCircles++;
    }
  }
  assert.equal(checkedPoints, 6);
  assert.equal(checkedCircles, 1);
  assert.ok(maxSolvedDiffMm <= 1e-6, `Expected Wasm <-> x64 solved diff <= 1e-6 mm, got ${maxSolvedDiffMm}`);

  // Positive 2: Decode TCMS v1 "SK2D" and verify 37° oblique plane projection
  const tcms = decodeTcmsPacket(cw.binaryBuffer);
  assert.ok(tcms.sk2d && tcms.sk2d.segmentCount > 0 && tcms.sk2d.profileTriCount > 0);
  const [ox, oy, oz] = obPlane.origin;
  const [nx, ny, nz] = obPlane.normal;
  let sawNonPlanarZ = false;
  for (let i = 0; i < tcms.sk2d.sketchSegmentPositions.length; i += 3) {
    const px = tcms.sk2d.sketchSegmentPositions[i];
    const py = tcms.sk2d.sketchSegmentPositions[i + 1];
    const pz = tcms.sk2d.sketchSegmentPositions[i + 2];
    const planeDist = Math.abs(nx * (px - ox) + ny * (py - oy) + nz * (pz - oz));
    assert.ok(planeDist <= 1e-4, `SK2D segment point off 37° plane by ${planeDist} mm`);
    if (Math.abs(pz - oz) > 2.0) sawNonPlanarZ = true;
  }
  assert.ok(sawNonPlanarZ, 'SK2D coordinates were flattened to constant Z instead of 37° oblique plane!');

  for (let i = 0; i < tcms.sk2d.profileVertices.length; i += 3) {
    const px = tcms.sk2d.profileVertices[i];
    const py = tcms.sk2d.profileVertices[i + 1];
    const pz = tcms.sk2d.profileVertices[i + 2];
    const signedDist = nx * (px - ox) + ny * (py - oy) + nz * (pz - oz);
    assert.ok(Math.abs(signedDist - 0.05) <= 1e-4, `SK2D profile vertex signed offset ${signedDist} != +0.05 mm`);
  }

  // Negative 1: Overconstrained conflicting constraint IDs match x64 100%
  const txOverconstrained = {
    actor: 'UserCard',
    intentSummary: 'Overconstrained conflict check',
    ops: [
      {
        op: 'CreateSketchOp',
        sketchId: -102,
        name: 'ConflictSketch',
        supportKind: 'Plane',
        plane: pv.plane(obPlane.origin, obPlane.normal, obPlane.xAxis),
        initialSnapshot: buildOblique37ConstrainedSketchSnapshot({ includeConflict: true }),
      },
    ],
  };
  const [vw, vx] = await Promise.all([
    wasm.call('sandbox.verify_candidate', { transaction: txOverconstrained }),
    x64.call('sandbox.verify_candidate', { transaction: txOverconstrained }),
  ]);
  assert.ok(vw.json.result.solveSpaceConflictCount > 0, 'Expected SolveSpace conflict count > 0');
  assert.deepEqual(
    vw.json.result.solveSpaceConflictIds,
    vx.json.result.solveSpaceConflictIds,
    'Wasm and x64 conflictingConstraintIds must match 100%'
  );

  // Negative 2: Direct C ABI tc_verify_slvs_fatal_recovery + live 37° solve on SAME instance
  const slvsRecoveryRc = wasm.mod._tc_verify_slvs_fatal_recovery(wasm.inst);
  assert.equal(slvsRecoveryRc, 1, 'tc_verify_slvs_fatal_recovery(inst) must return 1');

  const postRecoveryTx = {
    actor: 'UserCard',
    intentSummary: 'Post-fatal-recovery 37deg sketch solve on same instance',
    ops: [
      {
        op: 'CreateSketchOp',
        sketchId: -103,
        name: 'PostRecoveryObliqueSketch',
        supportKind: 'Plane',
        plane: pv.plane([0.0, 10.0, 20.0], obPlane.normal, obPlane.xAxis),
        initialSnapshot: buildOblique37ConstrainedSketchSnapshot({ includeConflict: false }),
      },
    ],
  };
  const postRes = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    transaction: postRecoveryTx,
  });
  assert.ok(!postRes.json.error, 'Post-recovery sketch commit failed');
  const postSnap = await wasm.call('workspace.capture_snapshot', { detailLevel: 'Standard' });
  const postSketches = postSnap.json.result.parametricDag.nodes.filter((n) => n.type === 'sketch');
  assert.equal(postSketches.length, 2);
  assert.ok(postSketches.every((s) => s.dof === 0 && !s.hasConflicts));

  console.log(`  [PASS W1-T1] maxSolvedDiffMm=${maxSolvedDiffMm.toExponential(3)}, conflictIds=${JSON.stringify(vw.json.result.solveSpaceConflictIds)}, slvsRecovery=1`);
  return { maxSolvedDiffMm, conflictIds: vw.json.result.solveSpaceConflictIds, slvsFatalRecovery: slvsRecoveryRc };
}

// ============================================================================
// W1-T2: Extrude UpToStl + Fillet R3.0 Preserving TopoRef v2 Under Parent Edit
// ============================================================================
async function runW1_T2(wasm, x64) {
  console.log('\n=== [W1-T2] Extrude UpToStl + Fillet R3.0 TopoRef v2 Resilience + Negative Controls ===');
  await resetBothWorkspaces(wasm, x64);

  const wavyStl = buildWavyBinaryStlBuffer(44, 44);
  const [stW, stX] = await Promise.all([
    wasm.streamStlBuffer(wavyStl, 'wavy_ref.stl', 64 * 1024),
    x64.streamStlBuffer(wavyStl, 'wavy_ref.stl', 64 * 1024),
  ]);
  assert.ok(!stW.finishOut.json.error && !stX.finishOut.json.error);
  assert.equal(stW.finishOut.json.result.contentDigest64, stX.finishOut.json.result.contentDigest64);
  assert.equal(stW.finishOut.json.result.vertexReallocCount, 0);

  // Oblique 37° sketch below wavy STL extruding along +normal UpToStl with weldOffsetGapMm = 1.5 mm
  const obPlane = make37DegObliquePlane([15.0, 15.0, 0.0]);
  const txExtrudeUpToStl = {
    actor: 'UserCard',
    intentSummary: 'Extrude 37deg bracket UpToStl',
    ops: [
      {
        op: 'CreateSketchOp',
        sketchId: -201,
        name: 'UpToStlSketch37',
        supportKind: 'Plane',
        plane: pv.plane(obPlane.origin, obPlane.normal, obPlane.xAxis),
        initialSnapshot: buildConstrainedRectPlateSnapshot(60.0, 40.0, 0.0),
      },
      {
        op: 'CreateFeatureOp',
        featureId: -202,
        typeId: 'solid.extrude',
        name: 'BracketUpToStl',
        params: {
          sketchId: pv.objRef(-201),
          directionMode: pv.enm('UpToStl', 4),
          depthMm: pv.len(20.0),
          weldOffsetGapMm: pv.len(1.5),
        },
      },
    ],
  };

  const [ew, ex] = await Promise.all([
    wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txExtrudeUpToStl }),
    x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txExtrudeUpToStl }),
  ]);
  assert.ok(!ew.json.error, `Wasm UpToStl error: ${JSON.stringify(ew.json.error)}`);
  assert.ok(!ex.json.error, `x64 UpToStl error: ${JSON.stringify(ex.json.error)}`);

  const extrudeFeatId = ew.json.result.createdFeatureIds[0];
  const b1Graph = ew.json.result.brepWingedGraph.B1;
  assert.ok(b1Graph && b1Graph.volumeMm3 > 10000.0);

  // Pick a clean straight Convex edge on B1 (length >= 35 mm, bottom rectangular edge) for R3.0 Fillet
  const candEdge = b1Graph.edges.find((e) => e.curve === 'Line' && e.convexity === 'Convex' && e.lenMm >= 55.0);
  assert.ok(candEdge, 'Expected a straight convex edge on B1');

  const txFillet = {
    actor: 'UserCard',
    intentSummary: `Fillet R3.0 on ${candEdge.id}`,
    ops: [
      {
        op: 'CreateFeatureOp',
        featureId: -203,
        typeId: 'solid.fillet',
        name: 'EdgeFilletR3',
        params: {
          radiusMm: pv.len(3.0),
          tangentPropagation: pv.bool(false),
          edgeRefs: pv.topoList([candEdge.id]),
        },
      },
    ],
  };

  const [fw, fx] = await Promise.all([
    wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txFillet }),
    x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txFillet }),
  ]);
  assert.ok(!fw.json.error && !fx.json.error);

  // Confirm B1.E* string handle was upgraded to structured TopoRef v2 before commit
  const resolvedEdgeVal = fw.json.result.resolvedTransaction.ops[0].params.edgeRefs.val[0];
  assert.equal(typeof resolvedEdgeVal, 'object', 'Expected handle string upgraded to TopoRef v2 object');
  assert.ok(resolvedEdgeVal.creatorFeatureId > 0, 'Expected valid creatorFeatureId in TopoRef v2');

  // Edit parent Extrude (weldOffsetGapMm: 1.5 -> 3.0 mm, fromOffsetMm: 0.0 -> 3.0 mm) and recompute history!
  const txEditParent = {
    actor: 'UserCard',
    intentSummary: 'Edit parent Extrude UpToStl offsets',
    ops: [
      {
        op: 'UpdateFeatureParamsOp',
        featureId: extrudeFeatId,
        beforeParams: {},
        afterParams: {
          sketchId: pv.objRef(1),
          directionMode: pv.enm('UpToStl', 4),
          depthMm: pv.len(20.0),
          fromOffsetMm: pv.len(3.0),
          weldOffsetGapMm: pv.len(3.0),
        },
      },
    ],
  };

  const [uw, ux] = await Promise.all([
    wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txEditParent }),
    x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txEditParent }),
  ]);
  assert.ok(!uw.json.error, `Wasm parent edit failed: ${JSON.stringify(uw.json.error)}`);
  assert.ok(!ux.json.error, `x64 parent edit failed: ${JSON.stringify(ux.json.error)}`);

  const vrW = uw.json.result.verifyReport;
  const vrX = ux.json.result.verifyReport;
  assert.equal(vrW.danglingTopoRefCount, 0, 'TopoRef v2 broke after parent Extrude edit!');
  assert.equal(vrW.geometryValid, true);
  assert.ok(Math.abs(vrW.rewardTotal - 10.0) <= 1e-6, `Expected R_total == 10.0, got ${vrW.rewardTotal}`);
  const volRelErr = relDiff(vrW.totalVolumeMm3, vrX.totalVolumeMm3);
  assert.ok(volRelErr <= 1e-6, `Expected B1 volume relErr <= 1e-6, got ${volRelErr}`);

  // Negative Controls: Non-existent edge "B1.E999" & unphysical R=500.0 mm
  const hashBeforeNeg = uw.json.result.stateHashAfter;
  const badHandleRes = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'CreateFeatureOp',
          featureId: -299,
          typeId: 'solid.fillet',
          params: { radiusMm: pv.len(3.0), edgeRefs: pv.topoList(['B1.E999']) },
        },
      ],
    },
  });
  assert.ok(badHandleRes.json.error && badHandleRes.json.error.code === -32000);
  assert.match(badHandleRes.json.error.message, /ERR_UNKNOWN_TOPO_HANDLE/);

  const negRadiusRes = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'CreateFeatureOp',
          featureId: -297,
          typeId: 'solid.fillet',
          params: { baseFeatureId: pv.objRef('B1'), radiusMm: pv.len(-5.0), filletAllEdges: pv.bool(true) },
        },
      ],
    },
  });
  assert.ok(negRadiusRes.json.error && negRadiusRes.json.error.code === -32000);

  // Verify unphysical R = 500.0 mm via sandbox.verify_candidate fails BRepCheck (rewardTotal == -10.0) without mutating stateHash
  const hugeFilletVerify = await wasm.call('sandbox.verify_candidate', {
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'CreateFeatureOp',
          featureId: -298,
          typeId: 'solid.fillet',
          params: {
            baseFeatureId: pv.objRef('B1'),
            radiusMm: pv.len(500.0),
            filletAllEdges: pv.bool(true),
          },
        },
      ],
    },
  });
  assert.equal(hugeFilletVerify.json.result.geometryValid, false);
  assert.equal(hugeFilletVerify.json.result.rewardTotal, -10.0);

  const checkHash = await wasm.call('workspace.serialize', { schemaVersion: 3 });
  assert.equal(checkHash.json.result.stateHash, hashBeforeNeg, 'Negative Fillet mutated committed stateHash!');

  console.log(`  [PASS W1-T2] volWasm=${vrW.totalVolumeMm3.toFixed(3)} mm³, volRelErr=${volRelErr.toExponential(3)}, R_total=${vrW.rewardTotal}`);
  return { volWasmMm3: vrW.totalVolumeMm3, volRelErr, rewardTotal: vrW.rewardTotal };
}

// ============================================================================
// W1-T3: BentTube + 2-Click Laser ID Notch (pen == 0.000 mm) & DEC-SC-004 YBC
// ============================================================================
async function runW1_T3(wasm, x64) {
  console.log('\n=== [W1-T3] BentTube Ø48.3x3.0 + 45° Branch Ø42.4x2.6 2-Click ID Notch + YBC & MinClamp/Parallel Negatives ===');
  await resetBothWorkspaces(wasm, x64);

  const txTubeNotch = {
    actor: 'UserCard',
    intentSummary: 'BentTube T1 + 45deg CutWeld T2 + Laser InnerDiameter Cope Notch',
    ops: [
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.bent_member',
        name: 'MainBentHeader',
        params: {
          role: pv.str('MainHoop'),
          piPoints: pv.vec3List([
            [0.0, 250.0, 0.0],
            [420.0, 250.0, 0.0],
            [420.0, 250.0, 380.0],
          ]),
          outerDiameterMm: pv.len(48.3),
          wallThicknessMm: pv.len(3.0),
          clrMm: pv.len(145.0),
          minClampLengthMm: pv.len(75.0),
        },
      },
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.cut_weld_member',
        name: 'Diag45Branch',
        params: {
          role: pv.str('CrossBar'),
          startPoint: pv.vec3(160.0, 250.0, 0.0),
          endPoint: pv.vec3(340.0, 430.0, 0.0),
          outerDiameterMm: pv.len(42.4),
          wallThicknessMm: pv.len(2.6),
        },
      },
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.notch',
        name: 'LaserIdCopeNotch',
        params: {
          branchId: pv.int(2),
          headerId: pv.int(1),
          notchType: pv.str('Cope'),
          wallMode: pv.str('InnerDiameter'),
        },
      },
    ],
  };

  const [tw, tx] = await Promise.all([
    wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txTubeNotch }),
    x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txTubeNotch }),
  ]);
  assert.ok(!tw.json.error, `Wasm tube notch error: ${JSON.stringify(tw.json.error)}`);
  assert.ok(!tx.json.error, `x64 tube notch error: ${JSON.stringify(tx.json.error)}`);

  const vrW = tw.json.result.verifyReport;
  const vrX = tx.json.result.verifyReport;
  assert.equal(vrW.dfmAllClear, true, 'Expected dfmAllClear === true (fit gap <= 0.05 mm & 0 penetration)');
  assert.equal(vrW.dfmSummary.maxLaserInnerPenetrationMm, 0.0, 'Expected 0.000 mm inner penetration');
  assert.equal(vrW.dfmSummary.unnotchedIntersectionCount, 0);
  assert.ok(Math.abs(vrW.rewardTotal - 10.0) <= 1e-6, `Expected R_total == 10.0, got ${vrW.rewardTotal}`);
  const tubeVolRelErr = relDiff(vrW.totalVolumeMm3, vrX.totalVolumeMm3);
  assert.ok(tubeVolRelErr <= 1e-6, `Expected notched tube volume relErr <= 1e-6, got ${tubeVolRelErr}`);

  // YBC symmetry & DEC-SC-004 (CutWeldMember ybcTable == [])
  const [yw, yx] = await Promise.all([wasm.call('workspace.export_ybc_json', {}), x64.call('workspace.export_ybc_json', {})]);
  const mW = yw.json.result.members;
  const mX = yx.json.result.members;
  assert.equal(mW.length, 2);
  assert.ok(relDiff(mW[0].totalDevelopedLengthMm, mX[0].totalDevelopedLengthMm) <= 1e-6);
  assert.equal(mW[0].ybcTable.length, 1);
  assert.ok(Math.abs(mW[0].ybcTable[0].feedY_mm - mX[0].ybcTable[0].feedY_mm) <= 1e-6);
  assert.ok(Math.abs(mW[0].ybcTable[0].bendC_deg - mX[0].ybcTable[0].bendC_deg) <= 1e-6);
  assert.deepEqual(mW[1].ybcTable, [], 'DEC-SC-004 violation: CutWeldMember T2 must have empty ybcTable');

  // Negative 1a: Disjoint parallel tubes -> ERR_TUBES_DO_NOT_INTERSECT, and overlapping parallel tubes -> ERR_PARALLEL_TUBES
  const disjointParRes = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'ParallelTube3',
          params: {
            startPoint: pv.vec3(0.0, 500.0, 0.0),
            endPoint: pv.vec3(300.0, 500.0, 0.0),
            outerDiameterMm: pv.len(38.0),
            wallThicknessMm: pv.len(2.5),
          },
        },
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'ParallelTube4',
          params: {
            startPoint: pv.vec3(0.0, 620.0, 0.0),
            endPoint: pv.vec3(300.0, 620.0, 0.0),
            outerDiameterMm: pv.len(38.0),
            wallThicknessMm: pv.len(2.5),
          },
        },
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.notch',
          name: 'BadDisjointNotch',
          params: {
            branchId: pv.int(4),
            headerId: pv.int(3),
            notchType: pv.str('Cope'),
            wallMode: pv.str('InnerDiameter'),
          },
        },
      ],
    },
  });
  assert.ok(disjointParRes.json.error && disjointParRes.json.error.code === -32000);
  assert.match(disjointParRes.json.error.message, /ERR_TUBES_DO_NOT_INTERSECT|Centerline distance exceeds/i);

  const parRes = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'ParallelTube3B',
          params: {
            startPoint: pv.vec3(0.0, 500.0, 0.0),
            endPoint: pv.vec3(300.0, 500.0, 0.0),
            outerDiameterMm: pv.len(38.0),
            wallThicknessMm: pv.len(2.5),
          },
        },
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'ParallelTube4B',
          params: {
            startPoint: pv.vec3(0.0, 520.0, 0.0),
            endPoint: pv.vec3(300.0, 520.0, 0.0),
            outerDiameterMm: pv.len(38.0),
            wallThicknessMm: pv.len(2.5),
          },
        },
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.notch',
          name: 'BadParallelNotch',
          params: {
            branchId: pv.int(4),
            headerId: pv.int(3),
            notchType: pv.str('Cope'),
            wallMode: pv.str('InnerDiameter'),
          },
        },
      ],
    },
  });
  assert.ok(parRes.json.error && parRes.json.error.code === -32000);
  assert.match(parRes.json.error.message, /ERR_PARALLEL_TUBES|too shallow/i);

  // Negative 1b: BentTube straight clamp leg < minClampLengthMm -> TcmsFlags::HasClampViolation (bit 6) & DFM violation
  await wasm.call('workspace.load', {});
  const clampRes = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    returnSceneTcms: true,
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.bent_member',
          name: 'ShortClampTube',
          params: {
            role: pv.str('MainHoop'),
            // clr=145 at 90deg consumes 145mm tangent; leg length 180 -> straight grip = 35mm < minClamp 75mm!
            piPoints: pv.vec3List([
              [0.0, 0.0, 0.0],
              [180.0, 0.0, 0.0],
              [180.0, 0.0, 320.0],
            ]),
            outerDiameterMm: pv.len(48.3),
            wallThicknessMm: pv.len(3.0),
            clrMm: pv.len(145.0),
            minClampLengthMm: pv.len(75.0),
          },
        },
      ],
    },
  });
  assert.ok(!clampRes.json.error);
  const clampTcms = decodeTcmsPacket(clampRes.binaryBuffer);
  assert.notEqual(clampTcms.flags & (1 << 6), 0, 'Expected TcmsFlags::HasClampViolation bit6 set');
  assert.ok(clampRes.json.result.verifyReport.dfmSummary.bentTubeViolationCount >= 1);
  assert.equal(clampRes.json.result.verifyReport.dfmAllClear, false);

  // Boundary Grazing Angles (10.1°, 10.5° above 10° limit vs 9.9° below 10° limit) on 8-sector non-periodic cutter
  let maxShallowVolRelErr = 0.0;
  for (const deg of [10.1, 10.5, 9.9]) {
    await resetBothWorkspaces(wasm, x64);
    const rad = (deg * Math.PI) / 180.0;
    const len = 320.0;
    const txShallow = {
      actor: 'UserCard',
      ops: [
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'ShallowHeader',
          params: {
            startPoint: pv.vec3(-300, 0, 0),
            endPoint: pv.vec3(500, 0, 0),
            outerDiameterMm: pv.len(48.3),
            wallThicknessMm: pv.len(3.0),
          },
        },
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'ShallowBranch',
          params: {
            startPoint: pv.vec3(100, 0, 0),
            endPoint: pv.vec3(100 + len * Math.cos(rad), len * Math.sin(rad), 0),
            outerDiameterMm: pv.len(33.7),
            wallThicknessMm: pv.len(2.3),
          },
        },
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.notch',
          name: 'ShallowCope',
          params: { branchId: pv.int(2), headerId: pv.int(1), notchType: pv.str('Cope'), wallMode: pv.str('InnerDiameter') },
        },
      ],
    };
    const [sw, sx] = await Promise.all([
      wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txShallow }),
      x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txShallow }),
    ]);
    if (deg < 10.0) {
      assert.ok(sw.json.error && sx.json.error, 'Expected < 10 deg notch rejected on both Wasm and x64');
      assert.match(sw.json.error.message, /too shallow/i);
    } else {
      assert.ok(!sw.json.error && !sx.json.error, `Shallow ${deg} deg notch failed`);
      assert.equal(sw.json.result.verifyReport.dfmSummary.maxLaserInnerPenetrationMm, 0.0);
      assert.equal(sw.json.result.verifyReport.dfmAllClear, sx.json.result.verifyReport.dfmAllClear);
      const sRel = relDiff(sw.json.result.verifyReport.totalVolumeMm3, sx.json.result.verifyReport.totalVolumeMm3);
      assert.ok(sRel <= 1e-6, `Shallow ${deg} deg volume relErr ${sRel} > 1e-6`);
      maxShallowVolRelErr = Math.max(maxShallowVolRelErr, sRel);
    }
  }

  // Partial-overlap grazing cusps (hitCount < 128): wider branch (50.8 -> 38.1 @ 60° & 45°) & offset branch (+8 mm @ 90°)
  let maxPartialOverlapVolRelErr = 0.0;
  for (const partialCase of [
    {
      label: 'WiderBranch_50.8_on_38.1_60deg',
      hdrOd: 38.1, hdrWall: 3.0,
      brStart: [100.0, 0.0, 0.0],
      brEnd: [100.0 + 260.0 * Math.cos(Math.PI / 3), 0.0, 260.0 * Math.sin(Math.PI / 3)],
      brOd: 50.8, brWall: 2.5,
    },
    {
      label: 'WiderBranch_50.8_on_38.1_45deg',
      hdrOd: 38.1, hdrWall: 3.0,
      brStart: [100.0, 0.0, 0.0],
      brEnd: [100.0 + 260.0 * Math.cos(Math.PI / 4), 0.0, 260.0 * Math.sin(Math.PI / 4)],
      brOd: 50.8, brWall: 2.5,
    },
    {
      label: 'OffsetBranch_Y8mm_42.4_on_42.4_90deg',
      hdrOd: 42.4, hdrWall: 2.6,
      brStart: [100.0, 8.0, 0.0],
      brEnd: [100.0, 8.0, 260.0],
      brOd: 42.4, brWall: 2.6,
    },
  ]) {
    await resetBothWorkspaces(wasm, x64);
    const txPartial = {
      actor: 'UserCard',
      ops: [
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'PartialHdr',
          params: {
            startPoint: pv.vec3(-200, 0, 0),
            endPoint: pv.vec3(400, 0, 0),
            outerDiameterMm: pv.len(partialCase.hdrOd),
            wallThicknessMm: pv.len(partialCase.hdrWall),
          },
        },
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'PartialBr',
          params: {
            startPoint: pv.vec3(...partialCase.brStart),
            endPoint: pv.vec3(...partialCase.brEnd),
            outerDiameterMm: pv.len(partialCase.brOd),
            wallThicknessMm: pv.len(partialCase.brWall),
          },
        },
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.notch',
          name: 'PartialCope',
          params: { branchId: pv.int(2), headerId: pv.int(1), notchType: pv.str('Cope'), wallMode: pv.str('InnerDiameter') },
        },
      ],
    };
    const [pw, px] = await Promise.all([
      wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txPartial }),
      x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txPartial }),
    ]);
    assert.ok(!pw.json.error && !px.json.error, `${partialCase.label} failed: ${JSON.stringify(pw.json.error || px.json.error)}`);
    assert.equal(pw.json.result.verifyReport.geometryValid, true, `${partialCase.label} Wasm geometryValid=false`);
    assert.equal(px.json.result.verifyReport.geometryValid, true, `${partialCase.label} x64 geometryValid=false`);
    assert.equal(pw.json.result.verifyReport.danglingEdgeLengthMm, 0.0);
    assert.equal(pw.json.result.verifyReport.selfIntersectionRatioPct, 0.0);
    assert.equal(pw.json.result.verifyReport.dfmSummary.maxLaserInnerPenetrationMm, 0.0);
    const pRel = relDiff(pw.json.result.verifyReport.totalVolumeMm3, px.json.result.verifyReport.totalVolumeMm3);
    assert.ok(pRel <= 1e-6, `${partialCase.label} Wasm<->x64 volume relErr ${pRel} > 1e-6`);
    assert.equal(typeof pw.json.result.stateHashAfter, 'string');
    assert.ok(pw.json.result.stateHashAfter.length >= 16);
    assert.equal(pw.json.result.stateHashAfter, px.json.result.stateHashAfter, `${partialCase.label} stateHashAfter mismatch!`);
    maxPartialOverlapVolRelErr = Math.max(maxPartialOverlapVolRelErr, pRel);
  }

  console.log(`  [PASS W1-T3] penMm=0.000, tubeVolRelErr=${tubeVolRelErr.toExponential(3)}, shallow10.1RelErr=${maxShallowVolRelErr.toExponential(3)}, partialOverlapRelErr=${maxPartialOverlapVolRelErr.toExponential(3)}, devLen=${mW[0].totalDevelopedLengthMm.toFixed(3)} mm`);
  return { maxLaserInnerPenetrationMm: 0.0, tubeVolRelErr, maxShallowVolRelErr, maxPartialOverlapVolRelErr, developedLengthMm: mW[0].totalDevelopedLengthMm };
}

// ============================================================================
// W1-T4: Real OCCT Standard_Failure (-fwasm-exceptions) & C ABI Overflow Guards
// ============================================================================
async function runW1_T4(wasm) {
  console.log('\n=== [W1-T4] Hardware -fwasm-exceptions OCCT Standard_Failure & C ABI Boundary Overflow Guards ===');
  await wasm.call('workspace.load', {});

  // 1. Hardware exception guard (gp_Dir(0,0,0) -> gp_VectorWithNullMagnitude with RTTI)
  const ehGuardRc = wasm.mod._tc_verify_wasm_eh_guard(wasm.inst);
  assert.equal(ehGuardRc, 1, 'tc_verify_wasm_eh_guard(inst) must return 1 (proving NO -DNo_Exception and working -fwasm-exceptions)');

  // 2a. Degenerate self-intersecting bowtie profile (figure-8 crossing lines) -> Worker survives without crash
  const bowtieVerify = await wasm.call('sandbox.verify_candidate', {
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'CreateSketchOp',
          sketchId: -400,
          name: 'SelfIntersectingBowtieSk',
          supportKind: 'Plane',
          plane: pv.plane([0, 0, 0], [0, 0, 1], [1, 0, 0]),
          initialSnapshot: {
            points: [
              { id: 1, x: 0.0, y: 0.0, c: false },
              { id: 2, x: 40.0, y: 40.0, c: false },
              { id: 3, x: 40.0, y: 0.0, c: false },
              { id: 4, x: 0.0, y: 40.0, c: false },
            ],
            lines: [
              { id: 5, s: 1, e: 2, c: false },
              { id: 6, s: 2, e: 3, c: false },
              { id: 7, s: 3, e: 4, c: false },
              { id: 8, s: 4, e: 1, c: false },
            ],
            circles: [],
            arcs: [],
            constraints: [],
            dimensions: [],
            nextEntityId: 9,
            nextConstraintId: 1,
            nextDimensionId: 1,
          },
        },
        {
          op: 'CreateFeatureOp',
          featureId: -499,
          typeId: 'solid.extrude',
          name: 'BowtieExtrude',
          params: { sketchId: pv.objRef(-400), depthMm: pv.len(15.0) },
        },
      ],
    },
  });
  assert.ok(!bowtieVerify.json.error, 'Bowtie verify_candidate must not crash Wasm worker');

  // 2b. Unphysical 500mm Shell on 20mm cube + null/boundary C ABI calls -> Worker survives cleanly
  assert.equal(wasm.mod._tc_rpc_invoke(0, 0, 0) >>> 0, 0);
  assert.equal(wasm.mod._tc_rpc_invoke(wasm.inst, 0, 0) >>> 0 > 0, true);
  assert.equal(wasm.mod._tc_rpc_push_binary(0, 0, 0) >>> 0, 0);
  assert.equal(wasm.mod._tc_last_json_ptr(0) >>> 0, 0);
  assert.equal(wasm.mod._tc_last_json_len(0) >>> 0, 0);
  assert.equal(wasm.mod._tc_take_binary_frame_ptr(0) >>> 0, 0);
  assert.equal(wasm.mod._tc_take_binary_frame_len(0) >>> 0, 0);
  wasm.mod._tc_clear_binary_frame(0);
  wasm.mod._tc_kernel_destroy(0);
  const boxCommit = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'CreateSketchOp',
          sketchId: -401,
          name: 'Cube20Sketch',
          supportKind: 'Plane',
          plane: pv.plane([0, 0, 0], [0, 0, 1], [1, 0, 0]),
          initialSnapshot: buildConstrainedRectPlateSnapshot(20.0, 20.0, 0.0),
        },
        {
          op: 'CreateFeatureOp',
          featureId: -402,
          typeId: 'solid.extrude',
          name: 'Cube20',
          params: { sketchId: pv.objRef(-401), depthMm: pv.len(20.0) },
        },
      ],
    },
  });
  assert.ok(!boxCommit.json.error);

  const badShellVerify = await wasm.call('sandbox.verify_candidate', {
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'CreateFeatureOp',
          featureId: -403,
          typeId: 'solid.shell',
          params: {
            openFaceRefs: pv.topoList(['B1.F1']),
            wallThicknessMm: pv.len(500.0),
          },
        },
      ],
    },
  });
  assert.equal(badShellVerify.json.result.geometryValid, false);

  // 3. Malformed JSON -> -32700 & Notification without "id" -> 0 bytes
  const badJsonOut = wasm.invokeRawBytes(Buffer.from('{malformed_json!!!', 'utf8'));
  assert.equal(badJsonOut.json.error.code, -32700);

  const notifOut = wasm.invokeRawBytes(Buffer.from(JSON.stringify({ jsonrpc: '2.0', method: 'ping' }), 'utf8'));
  assert.equal(notifOut.respLen, 0, 'JSON-RPC Notification without id must return 0 bytes');

  // 4. tc_alloc(0), tc_alloc(0x80000000), tc_free(0), tc_stl_stream_push(chunkByteLen = 0xFFFFFFF0)
  assert.equal(wasm.mod._tc_alloc(0) >>> 0, 0);
  assert.equal(wasm.mod._tc_alloc(0x80000000) >>> 0, 0);
  wasm.mod._tc_free(0);

  const tinyScratch = wasm.mod._tc_alloc(64) >>> 0;
  assert.ok(tinyScratch !== 0);
  try {
    const wrapLen = wasm.mod._tc_stl_stream_push(wasm.inst, 1, 888, 0, tinyScratch, 0xfffffff0) >>> 0;
    const wrapJson = JSON.parse(
      Buffer.from(wasm.mod.HEAPU8.buffer, wasm.mod._tc_last_json_ptr(wasm.inst) >>> 0, wrapLen).toString('utf8')
    );
    assert.equal(wrapJson.error.code, -32602);
    assert.equal(wrapJson.error.data.errorCode, 'ERR_STL_CHUNK_TOO_LARGE');
  } finally {
    wasm.mod._tc_free(tinyScratch);
  }

  // 4b. Pointer + length 32-bit wraparound & Wasm linear memory out-of-bounds guards (0 RuntimeError trap!)
  const oobStlLen = wasm.mod._tc_stl_stream_push(wasm.inst, 1, 889, 0, 0xfffffff0, 64) >>> 0;
  const oobStlJson = JSON.parse(
    Buffer.from(wasm.mod.HEAPU8.buffer, wasm.mod._tc_last_json_ptr(wasm.inst) >>> 0, oobStlLen).toString('utf8')
  );
  assert.equal(oobStlJson.error.data.errorCode, 'ERR_STL_MEM_OUT_OF_BOUNDS');

  const oobRpcLen = wasm.mod._tc_rpc_invoke(wasm.inst, 0xfffffff0, 64) >>> 0;
  const oobRpcJson = JSON.parse(
    Buffer.from(wasm.mod.HEAPU8.buffer, wasm.mod._tc_last_json_ptr(wasm.inst) >>> 0, oobRpcLen).toString('utf8')
  );
  assert.equal(oobRpcJson.error.data.errorCode, 'ERR_RPC_MEM_OUT_OF_BOUNDS');

  const nearHeapEnd = wasm.heapByteLength - 8;
  const oobBinLen = wasm.mod._tc_rpc_push_binary(wasm.inst, nearHeapEnd, 64) >>> 0;
  const oobBinJson = JSON.parse(
    Buffer.from(wasm.mod.HEAPU8.buffer, wasm.mod._tc_last_json_ptr(wasm.inst) >>> 0, oobBinLen).toString('utf8')
  );
  assert.equal(oobBinJson.error.data.errorCode, 'ERR_TCSB_MEM_OUT_OF_BOUNDS');

  // 4c. Runtime verification of tubecad_kernel.d.ts contract symbols & 100x create/commit/destroy lifecycle leak check
  for (const [fnName, arity] of [
    ['_malloc', 1], ['_free', 1], ['_tc_abi_version', 0], ['_tc_kernel_create', 0], ['_tc_kernel_destroy', 1],
    ['_tc_alloc', 1], ['_tc_free', 1], ['_tc_rpc_invoke', 3], ['_tc_rpc_push_binary', 3], ['_tc_stl_stream_push', 6],
    ['_tc_last_json_ptr', 1], ['_tc_last_json_len', 1], ['_tc_take_binary_frame_ptr', 1], ['_tc_take_binary_frame_len', 1],
    ['_tc_clear_binary_frame', 1], ['_tc_verify_wasm_eh_guard', 1], ['_tc_verify_slvs_fatal_recovery', 1],
  ]) {
    assert.equal(typeof wasm.mod[fnName], 'function', `Missing exported Wasm symbol ${fnName}`);
    assert.equal(wasm.mod[fnName].length, arity, `Arity mismatch on ${fnName}`);
  }
  for (const fsFn of ['mkdir', 'mkdirTree', 'rmdir', 'readdir', 'unlink', 'rename', 'mount', 'unmount', 'syncfs', 'stat', 'analyzePath', 'isDir', 'isFile', 'readFile', 'writeFile']) {
    assert.equal(typeof wasm.mod.FS[fsFn], 'function', `Missing Module.FS.${fsFn} declared in tubecad_kernel.d.ts`);
  }

  let heapAfterWarm = 0;
  for (let iter = 0; iter < 100; iter++) {
    const tmpInst = wasm.mod._tc_kernel_create() >>> 0;
    assert.ok(tmpInst !== 0);
    const tmpClient = new WasmKernelClient(wasm.mod, tmpInst);
    try {
      const r = await tmpClient.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        returnSceneTcms: true,
        transaction: {
          actor: 'UserCard',
          ops: [
            {
              op: 'CreateSketchOp',
              sketchId: -101,
              name: 'LeakProbeSk',
              supportKind: 'Plane',
              plane: pv.plane([0, 0, 0], [0, 0, 1], [1, 0, 0]),
              initialSnapshot: buildConstrainedRectPlateSnapshot(30.0, 20.0, 4.0),
            },
            {
              op: 'CreateFeatureOp',
              featureId: -102,
              typeId: 'solid.extrude',
              name: 'LeakProbeExt',
              params: { sketchId: pv.objRef(-101), depthMm: pv.len(8.0) },
            },
          ],
        },
      });
      assert.ok(!r.json.error);
    } finally {
      tmpClient.dispose();
    }
    if (iter === 5) heapAfterWarm = wasm.heapByteLength;
  }
  assert.equal(wasm.heapByteLength, heapAfterWarm, 'Linear memory grew across 100x create/commit/destroy cycles!');

  // 5. Truncated TCSB (< 24B) & Bad Magic FourCC
  const truncOut = wasm.pushRawBinaryFrame(Buffer.from('TCSB_SHORT', 'ascii'));
  assert.equal(truncOut.json.error.data.errorCode, 'ERR_TCSB_TRUNCATED');

  const badMagicBuf = Buffer.alloc(24, 0);
  badMagicBuf.write('XXXX', 0, 'ascii');
  const badMagicOut = wasm.pushRawBinaryFrame(badMagicBuf);
  assert.equal(badMagicOut.json.error.data.errorCode, 'ERR_TCSB_BAD_MAGIC');

  // 6. Confirm SAME instance is 100% healthy and emits "GPRE" GhostPreview
  const ghostRes = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'GhostPreview',
    returnSceneTcms: true,
    transaction: {
      actor: 'AiCoPilot',
      ops: [
        {
          op: 'WorkspaceDomainOp',
          domainTypeId: 'tube.cut_weld_member',
          name: 'GhostStrutAfterAdversarial',
          params: {
            startPoint: pv.vec3(60.0, 0.0, 0.0),
            endPoint: pv.vec3(60.0, 180.0, 0.0),
            outerDiameterMm: pv.len(33.7),
            wallThicknessMm: pv.len(2.3),
          },
        },
      ],
    },
  });
  assert.ok(!ghostRes.json.error && ghostRes.json.result.staged === true);
  const ghostTcms = decodeTcmsPacket(ghostRes.binaryBuffer);
  assert.ok(ghostTcms.sections.has('GPRE') && ghostTcms.gpre.brep.triangleCount > 0, 'Expected non-empty GPRE section');

  console.log('  [PASS W1-T4] ehGuard=1, C ABI wraparound/truncation/bad-magic blocked, GhostPreview GPRE alive');
  return { ehGuardRc, ghostTriangles: ghostTcms.gpre.brep.triangleCount };
}

// ============================================================================
// W1-T5: In-RAM .tcproj v3, TCMS v1, STEP, DXF, CpuOrthoIdShader PNG & stateHash Parity
// ============================================================================
async function runW1_T5(wasm, x64) {
  console.log('\n=== [W1-T5] In-RAM Exports (.tcproj, TCMS v1, STEP, DXF, Ortho PNG) & 100% stateHash Symmetry ===');

  // First verify Box 0-diagonals & Closed Cylinder 0-seam invariants in Wasm TCMS v1
  await wasm.call('workspace.load', {});
  const boxCheck = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    returnSceneTcms: true,
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'CreateSketchOp',
          sketchId: -501,
          name: 'BoxSk',
          supportKind: 'Plane',
          plane: pv.plane([0, 0, 0], [0, 0, 1], [1, 0, 0]),
          initialSnapshot: buildConstrainedRectPlateSnapshot(80.0, 50.0, 0.0),
        },
        {
          op: 'CreateFeatureOp',
          featureId: -502,
          typeId: 'solid.extrude',
          name: 'BoxSolid',
          params: { sketchId: pv.objRef(-501), depthMm: pv.len(20.0) },
        },
      ],
    },
  });
  const boxTcms = decodeTcmsPacket(boxCheck.binaryBuffer);
  assert.equal(boxTcms.brep.faceSlotCount, 6);
  assert.equal(boxTcms.brep.triangleCount, 12);
  assert.equal(boxTcms.bedg.edgeSlotCount, 12);
  assert.equal(boxTcms.bedg.segmentCount, 12, 'Box BEDG must have 12 segments (0 triangle diagonals)');

  await wasm.call('workspace.load', {});
  const cylCheck = await wasm.call('workspace.stage_or_commit', {
    stageMode: 'CommitUndoable',
    returnSceneTcms: true,
    transaction: {
      actor: 'UserCard',
      ops: [
        {
          op: 'CreateSketchOp',
          sketchId: -503,
          name: 'CylSk',
          supportKind: 'Plane',
          plane: pv.plane([0, 0, 0], [0, 0, 1], [1, 0, 0]),
          initialSnapshot: {
            points: [{ id: 1, x: 0.0, y: 0.0, c: false }],
            lines: [],
            circles: [{ id: 2, center: 1, r: 20.0, c: false }],
            arcs: [],
            constraints: [
              { id: 1, type: ConstraintType.Fixed, e1: 1, e2: -1, val: 0.0 },
              { id: 2, type: ConstraintType.Radius, e1: 2, e2: -1, val: 20.0 },
            ],
            dimensions: [],
            nextEntityId: 3,
            nextConstraintId: 3,
            nextDimensionId: 1,
          },
        },
        {
          op: 'CreateFeatureOp',
          featureId: -504,
          typeId: 'solid.extrude',
          name: 'ClosedCyl',
          params: { sketchId: pv.objRef(-503), depthMm: pv.len(70.0) },
        },
      ],
    },
  });
  const cylTcms = decodeTcmsPacket(cylCheck.binaryBuffer);
  assert.equal(cylTcms.brep.faceSlotCount, 3);
  assert.equal(cylTcms.bedg.edgeSlotCount, 2, 'Closed cylinder must emit 2 circular edges and 0 longitudinal seam');

  // Now build composite mixed design identically on BOTH Wasm and x64:
  // B1 (Filleted 3D bracket w/ bolt hole) + B2 (Flat laser plate 100x60x6mm w/ Ø12 hole) + T1 (BentTube) + T2 (Notched branch) + 37° Sketch
  await resetBothWorkspaces(wasm, x64);
  const obPlane = make37DegObliquePlane([-140.0, 0.0, 30.0]);

  const txComposite = {
    actor: 'UserCard',
    intentSummary: 'Composite mixed CAD/Tube scene for W1-T5 symmetry',
    ops: [
      {
        op: 'CreateSketchOp',
        sketchId: -510,
        name: 'ObliqueRefSketch',
        supportKind: 'Plane',
        plane: pv.plane(obPlane.origin, obPlane.normal, obPlane.xAxis),
        initialSnapshot: buildOblique37ConstrainedSketchSnapshot({ includeConflict: false }),
      },
      {
        op: 'CreateSketchOp',
        sketchId: -511,
        name: 'BracketBaseSk',
        supportKind: 'Plane',
        plane: pv.plane([0, 0, 0], [0, 0, 1], [1, 0, 0]),
        initialSnapshot: buildConstrainedRectPlateSnapshot(90.0, 60.0, 7.0),
      },
      {
        op: 'CreateFeatureOp',
        featureId: -512,
        typeId: 'solid.extrude',
        name: 'BracketB1',
        params: { sketchId: pv.objRef(-511), depthMm: pv.len(24.0) },
      },
      {
        op: 'CreateSketchOp',
        sketchId: -513,
        name: 'LaserPlateSk',
        supportKind: 'Plane',
        plane: pv.plane([150.0, 0.0, 0.0], [0, 0, 1], [1, 0, 0]),
        initialSnapshot: buildConstrainedRectPlateSnapshot(100.0, 60.0, 6.0),
      },
      {
        op: 'CreateFeatureOp',
        featureId: -514,
        typeId: 'solid.extrude',
        name: 'FlatPlateB2',
        params: { sketchId: pv.objRef(-513), depthMm: pv.len(6.0) },
      },
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.bent_member',
        name: 'HeaderT1',
        params: {
          role: pv.str('MainHoop'),
          piPoints: pv.vec3List([
            [0.0, 220.0, 0.0],
            [360.0, 220.0, 0.0],
            [360.0, 220.0, 300.0],
          ]),
          outerDiameterMm: pv.len(42.4),
          wallThicknessMm: pv.len(2.6),
          clrMm: pv.len(95.0),
          minClampLengthMm: pv.len(65.0),
        },
      },
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.cut_weld_member',
        name: 'BranchT2',
        params: {
          role: pv.str('CrossBar'),
          startPoint: pv.vec3(140.0, 220.0, 0.0),
          endPoint: pv.vec3(140.0, 400.0, 0.0),
          outerDiameterMm: pv.len(33.7),
          wallThicknessMm: pv.len(2.3),
        },
      },
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.notch',
        name: 'NotchT2ToT1',
        params: {
          branchId: pv.int(2),
          headerId: pv.int(1),
          notchType: pv.str('Cope'),
          wallMode: pv.str('InnerDiameter'),
        },
      },
    ],
  };

  const [mcW, mcX] = await Promise.all([
    wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txComposite }),
    x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txComposite }),
  ]);
  assert.ok(!mcW.json.error && !mcX.json.error);

  // Add R4.0 Fillet on B1 so B1 is a 3D filleted bracket (non-flat plate) while B2 stays a pure 6mm flat laser plate
  const b1LineEdge = mcW.json.result.brepWingedGraph.B1.edges.find(
    (e) => e.curve === 'Line' && e.convexity === 'Convex' && e.lenMm >= 55.0
  );
  const txFilletB1 = {
    actor: 'UserCard',
    ops: [
      {
        op: 'CreateFeatureOp',
        featureId: -515,
        typeId: 'solid.fillet',
        name: 'FilletB1',
        params: { radiusMm: pv.len(4.0), tangentPropagation: pv.bool(false), edgeRefs: pv.topoList([b1LineEdge.id]) },
      },
    ],
  };
  const [filW, filX] = await Promise.all([
    wasm.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txFilletB1 }),
    x64.call('workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: txFilletB1 }),
  ]);
  assert.ok(!filW.json.error && !filX.json.error);
  const filletedBracketFeatId = filW.json.result.createdFeatureIds[0];

  // 1. Exact .tcproj v3 stateHash symmetry & bidirectional cross-load!
  const [serW, serX] = await Promise.all([
    wasm.call('workspace.serialize', { schemaVersion: 3 }),
    x64.call('workspace.serialize', { schemaVersion: 3 }),
  ]);
  const wasmHash = serW.json.result.stateHash;
  const x64Hash = serX.json.result.stateHash;
  assert.equal(wasmHash, x64Hash, `stateHash mismatch: Wasm=${wasmHash} vs x64=${x64Hash}`);

  const [loadWasmIntoX64, loadX64IntoWasm] = await Promise.all([
    x64.call('workspace.load', { projectJson: serW.json.result.projectJson }),
    wasm.call('workspace.load', { projectJson: serX.json.result.projectJson }),
  ]);
  assert.equal(loadWasmIntoX64.json.result.stateHash, wasmHash, 'Cross-load Wasm -> x64 changed stateHash');
  assert.equal(loadX64IntoWasm.json.result.stateHash, x64Hash, 'Cross-load x64 -> Wasm changed stateHash');

  // 2. TCMS v1 workspaceStateHash64 parity
  const [tessW, tessX] = await Promise.all([
    wasm.call('workspace.tessellate_scene', {}),
    x64.call('workspace.tessellate_scene', {}),
  ]);
  const tcmsW = decodeTcmsPacket(tessW.binaryBuffer);
  const tcmsX = decodeTcmsPacket(tessX.binaryBuffer);
  assert.equal(tcmsW.workspaceStateHash64, tcmsX.workspaceStateHash64);
  assert.equal(tcmsW.rpcRequestId, tessW.id);

  // 3. In-memory STEP AP214 (TCEX v1 formatEnum == 1)
  const [stepW, stepX] = await Promise.all([
    wasm.call('workspace.export_step_bytes', { includeTubeMembers: true, encoding: 'binary' }),
    x64.call('workspace.export_step_bytes', { includeTubeMembers: true, encoding: 'binary' }),
  ]);
  assert.equal(stepW.json.result.exportedBodyCount, 4); // B1, B2, T1, T2
  assert.equal(stepW.json.result.exportedBodyCount, stepX.json.result.exportedBodyCount);
  assert.ok(relDiff(stepW.json.result.totalVolumeMm3, stepX.json.result.totalVolumeMm3) <= 1e-6);

  const tcexStep = decodeTcexPacket(stepW.binaryBuffer);
  assert.equal(tcexStep.version, 1);
  assert.equal(tcexStep.formatEnum, 1);
  assert.equal(tcexStep.rpcRequestId, stepW.id);
  const stepAscii = Buffer.from(tcexStep.payloadBytes).toString('latin1');
  assert.ok(stepAscii.includes('ISO-10303-21;') && stepAscii.includes('END-ISO-10303-21;') && stepAscii.includes('MILLI'));

  // 4. In-memory Flat DXF R12 1:1 on B2 (bodyId = 2, TCEX v1 formatEnum == 2)
  const [dxfW, dxfX] = await Promise.all([
    wasm.call('workspace.export_dxf_bytes', { bodyId: 2, encoding: 'binary' }),
    x64.call('workspace.export_dxf_bytes', { bodyId: 2, encoding: 'binary' }),
  ]);
  assert.ok(!dxfW.json.error && !dxfX.json.error);
  assert.ok(Math.abs(dxfW.json.result.thicknessMm - 6.0) <= 1e-5);
  assert.equal(dxfW.json.result.outerEntityCount, dxfX.json.result.outerEntityCount);
  assert.equal(dxfW.json.result.holeLoopCount, dxfX.json.result.holeLoopCount);
  const tcexDxf = decodeTcexPacket(dxfW.binaryBuffer);
  assert.equal(tcexDxf.formatEnum, 2);
  assert.equal(tcexDxf.rpcRequestId, dxfW.id);
  const dxfAscii = Buffer.from(tcexDxf.payloadBytes).toString('latin1');
  assert.ok(dxfAscii.includes('AC1009') && dxfAscii.includes('$INSUNITS'));

  // 5. CpuOrthoIdShader pure CPU + SIMD128 in Wasm (1024x1024 PNG + Set-of-Mark handles, 0 disk I/O)
  const orthoRes = await wasm.call('workspace.capture_snapshot', {
    detailLevel: 'Standard',
    includeOrthoQuadPngBase64: true,
  });
  const vis = orthoRes.json.result.visualSensors;
  const pngBuf = Buffer.from(vis.orthoQuadSheetPngBase64, 'base64');
  assert.deepEqual([...pngBuf.subarray(0, 8)], [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
  const pngW = pngBuf.readUInt32BE(16);
  const pngH = pngBuf.readUInt32BE(20);
  assert.equal(pngW, 1024);
  assert.equal(pngH, 1024);
  assert.ok(Array.isArray(vis.placedSomHandles) && vis.placedSomHandles.length > 0);

  // Negative 1: Non-flat filleted 3D bracket (FilletB1) -> ERR_NOT_A_FLAT_PLATE
  const badDxf = await wasm.call('workspace.export_dxf_bytes', { featureIdFilter: filletedBracketFeatId });
  assert.ok(badDxf.json.error && badDxf.json.error.message.includes('ERR_NOT_A_FLAT_PLATE'));

  // Negative 2: Host-FS escape paths blocked with ERR_WS_HOST_FS_DISABLED
  for (const forbiddenPath of ['C:/Windows/win.ini', '/etc/passwd', '../outside.tcproj', '/workspace_escape/evil.tcproj']) {
    const fsRej = await wasm.call('workspace.load', { projectPath: forbiddenPath });
    assert.ok(
      fsRej.json.error && fsRej.json.error.message.includes('ERR_WS_HOST_FS_DISABLED'),
      `Expected ERR_WS_HOST_FS_DISABLED for '${forbiddenPath}', got ${JSON.stringify(fsRej.json)}`
    );
  }

  // 6. Browser Dedicated Web Worker ESM VM (0 Node globals, 'module' bare specifier forbidden) + Brotli .wasm.br + IDBFS /workspace syncfs round-trip!
  const workerIdbfsScript = path.join(import.meta.dirname, 'wasm_browser_worker_idbfs_check.mjs');
  const workerRun = spawnSync(process.execPath, ['--no-warnings', '--experimental-vm-modules', workerIdbfsScript], {
    encoding: 'utf8',
    timeout: 30000,
  });
  assert.equal(
    workerRun.status,
    0,
    `Browser Worker ESM + IDBFS check failed (exit ${workerRun.status}):\nSTDOUT: ${workerRun.stdout}\nSTDERR: ${workerRun.stderr}`
  );
  const workerReport = JSON.parse(workerRun.stdout.trim());
  assert.equal(workerReport.ok, true);
  assert.equal(workerReport.browserWorkerEsmVerified, true);
  assert.equal(workerReport.brotliWasmInstantiated, true);
  assert.ok(workerReport.idbfsPersistedEntries >= 1);

  console.log(`  [PASS W1-T5] stateHash=${wasmHash} (100% match), STEP=${tcexStep.payloadBytes.byteLength}B, DXF=${tcexDxf.payloadBytes.byteLength}B, PNG=1024x1024 (${vis.placedSomHandles.length} SoM), BrowserWorker+IDBFS=OK`);
  return {
    stateHash: wasmHash,
    stepBytes: tcexStep.payloadBytes.byteLength,
    dxfBytes: tcexDxf.payloadBytes.byteLength,
    somLabelCount: vis.placedSomHandles.length,
    browserWorkerIdbfsVerified: true,
  };
}

// ============================================================================
// W1-T6: Real PG1_aligned.stl (366.4 MB / 7.33M Tris) Streaming Within wasm32 Ceiling
// ============================================================================
async function runW1_T6(wasm, x64) {
  console.log('\n=== [W1-T6] Real PG1_aligned.stl (366.4 MB / 7,328,641 Tris) Streaming & Budget/EOF/Trailing Guards ===');
  await resetBothWorkspaces(wasm, x64);

  // Negative 1: Fake 512-byte Binary STL probe claiming 60,000,000 triangles -> ERR_STL_BUDGET_EXCEEDED with 0 heap growth!
  const fake60MHeader = Buffer.alloc(512, 0);
  fake60MHeader.write('fake_60m_tris', 0, 'ascii');
  fake60MHeader.writeUInt32LE(60000000, 80);
  const fakeTotalBytes = 84 + 50 * 60000000;

  const begBudget = await wasm.call('scan.stream_begin', {
    totalFileBytes: fakeTotalBytes,
    fileName: 'too_big_60m.stl',
  });
  const budgetSid = begBudget.json.result.streamId >>> 0;
  const scratchSmall = wasm.mod._tc_alloc(24 + 512) >>> 0;
  const heapBeforeBudget = wasm.heapByteLength;
  try {
    wasm.mod.HEAPU8.set(fake60MHeader, scratchSmall + 24);
    const rLen = wasm.mod._tc_stl_stream_push(wasm.inst, budgetSid, 9001, 0, scratchSmall, 512) >>> 0;
    const ack = JSON.parse(
      Buffer.from(wasm.mod.HEAPU8.buffer, wasm.mod._tc_last_json_ptr(wasm.inst) >>> 0, rLen).toString('utf8')
    );
    assert.ok(ack.error && ack.error.data.errorCode === 'ERR_STL_BUDGET_EXCEEDED');
    assert.equal(wasm.heapByteLength, heapBeforeBudget, 'ERR_STL_BUDGET_EXCEEDED must allocate 0 vertex bytes');
  } finally {
    wasm.mod._tc_free(scratchSmall);
  }

  // Negative 2: Truncated stream -> ERR_STL_UNEXPECTED_EOF
  const miniValid = buildWavyBinaryStlBuffer(2, 2); // 8 triangles = 484 bytes
  const begEof = await wasm.call('scan.stream_begin', { totalFileBytes: miniValid.byteLength, fileName: 'trunc.stl' });
  const eofSid = begEof.json.result.streamId >>> 0;
  await wasm.call('scan.stream_chunk', {
    streamId: eofSid,
    chunkIndex: 0,
    dataBase64: miniValid.subarray(0, 200).toString('base64'),
  });
  const finEof = await wasm.call('scan.stream_finish', { streamId: eofSid });
  assert.ok(finEof.json.error && finEof.json.error.message.includes('ERR_STL_UNEXPECTED_EOF'));

  // Negative 3: Trailing bytes beyond totalFileBytes -> ERR_STL_TRAILING_BYTES
  const begTrail = await wasm.call('scan.stream_begin', { totalFileBytes: miniValid.byteLength, fileName: 'trail.stl' });
  const trailSid = begTrail.json.result.streamId >>> 0;
  const overChunk = Buffer.concat([miniValid, Buffer.alloc(16, 0xaa)]);
  const pushTrail = await wasm.call('scan.stream_chunk', {
    streamId: trailSid,
    chunkIndex: 0,
    dataBase64: overChunk.toString('base64'),
  });
  assert.ok(pushTrail.json.error && pushTrail.json.error.message.includes('ERR_STL_TRAILING_BYTES'));

  // Negative 4: Concurrent/abandoned scan.stream_begin eviction (> kMaxConcurrentStlStreams = 4) without leak or crash
  const openedSids = [];
  for (let s = 0; s < 6; s++) {
    const b = await wasm.call('scan.stream_begin', { totalFileBytes: miniValid.byteLength, fileName: `abandoned_${s}.stl` });
    assert.ok(!b.json.error);
    openedSids.push(b.json.result.streamId >>> 0);
    if (s < 5) {
      await wasm.call('scan.stream_chunk', {
        streamId: openedSids[s],
        chunkIndex: 0,
        dataBase64: miniValid.subarray(0, 128).toString('base64'),
      });
    }
  }
  const evictedRes = await wasm.call('scan.stream_finish', { streamId: openedSids[0] });
  assert.ok(evictedRes.json.error && evictedRes.json.error.message.includes('ERR_STL_STREAM_NOT_FOUND'));
  await wasm.call('scan.stream_chunk', {
    streamId: openedSids[5],
    chunkIndex: 0,
    dataBase64: miniValid.toString('base64'),
  });
  const latestFin = await wasm.call('scan.stream_finish', { streamId: openedSids[5], buildBvh: false, returnStlLodTcms: false });
  assert.ok(!latestFin.json.error && latestFin.json.result.triangleCount === 8);

  // Negative 5: Aborted PG1_aligned.stl streams (chunk 0 reserves 251.6 MiB) + workspace.load({}) x4 must clear m_stlStreams!
  assert.ok(fs.existsSync(pg1StlPath), `Missing PG1_aligned.stl at ${pg1StlPath}`);
  const pg1TotalBytes = fs.statSync(pg1StlPath).size;
  const firstChunkBuf = Buffer.allocUnsafe(64 * 1024);
  const pg1Fd = fs.openSync(pg1StlPath, 'r');
  try {
    fs.readSync(pg1Fd, firstChunkBuf, 0, firstChunkBuf.byteLength, 0);
  } finally {
    fs.closeSync(pg1Fd);
  }
  const abortScratch = wasm.mod._tc_alloc(24 + firstChunkBuf.byteLength) >>> 0;
  assert.ok(abortScratch !== 0);
  try {
    wasm.mod.HEAPU8.set(firstChunkBuf, abortScratch + 24);
    for (let cyc = 0; cyc < 4; cyc++) {
      const abBeg = await wasm.call('scan.stream_begin', { totalFileBytes: pg1TotalBytes, fileName: `aborted_pg1_${cyc}.stl` });
      const abSid = abBeg.json.result.streamId >>> 0;
      const abLen = wasm.mod._tc_stl_stream_push(wasm.inst, abSid, 9100 + cyc, 0, abortScratch, firstChunkBuf.byteLength) >>> 0;
      const abAck = JSON.parse(Buffer.from(wasm.mod.HEAPU8.buffer, wasm.mod._tc_last_json_ptr(wasm.inst) >>> 0, abLen).toString('utf8'));
      assert.ok(!abAck.error, `Aborted PG1 chunk0 push failed: ${JSON.stringify(abAck.error)}`);
      await wasm.call('workspace.load', {});
      assert.ok(
        wasm.heapByteLength <= 1288490188,
        `workspace.load({}) leaked aborted StlStreamIngestor buffer on cycle ${cyc}: heap=${wasm.heapByteLength} B`
      );
    }
  } finally {
    wasm.mod._tc_free(abortScratch);
  }

  // Positive: Stream real PG1_aligned.stl (366,432,134 bytes) in 16 MiB chunks!
  assert.ok(fs.existsSync(pg1StlPath), `Missing PG1_aligned.stl at ${pg1StlPath}`);
  const t0 = performance.now();
  const pg1Wasm = await wasm.streamStlFile(pg1StlPath, 16 * 1024 * 1024);
  const wasmIngestBvhMs = Math.round(performance.now() - t0);

  assert.ok(!pg1Wasm.finishOut.json.error, `PG1 Wasm finish failed: ${JSON.stringify(pg1Wasm.finishOut.json.error)}`);
  const wFin = pg1Wasm.finishOut.json.result;
  assert.equal(pg1Wasm.chunkCount, 22, 'Expected 22 chunks of 16 MiB for 366,432,134-byte PG1_aligned.stl');
  assert.equal(wFin.triangleCount, 7328641);
  assert.equal(wFin.contentDigest64, 'c9a5efa46480b016');
  assert.equal(wFin.vertexReallocCount, 0, 'Expected 0 std::vector<float> reallocations');
  assert.equal(wFin.bvhBuilt, true);
  assert.ok(
    pg1Wasm.peakHeapBytes <= 1288490188,
    `Peak Wasm linear memory ${pg1Wasm.peakHeapBytes} exceeded 1.20 GiB ceiling (1,288,490,188 B)!`
  );

  const pg1Tcms = decodeTcmsPacket(pg1Wasm.finishOut.binaryBuffer);
  assert.ok(pg1Tcms.slod, 'Expected SLOD section in TCMS v1');
  assert.equal(pg1Tcms.slod.sourceTriangleCount, 7328641);
  assert.equal(pg1Tcms.slod.contentDigest64, 'c9a5efa46480b016');
  assert.ok(pg1Tcms.slod.lodTriangleCount > 0 && pg1Tcms.slod.lodTriangleCount <= 250000);

  // Query bounding box via snapshot so raycast & live_section target the exact center of PG1_aligned.stl!
  const pg1SnapW = await wasm.call('workspace.capture_snapshot', { detailLevel: 'Compact' });
  const bbMin = pg1SnapW.json.result.globalAndScan.worldBBoxMm.min;
  const bbMax = pg1SnapW.json.result.globalAndScan.worldBBoxMm.max;
  const cx = 0.5 * (bbMin[0] + bbMax[0]);
  const cy = 0.5 * (bbMin[1] + bbMax[1]);
  const cz = 0.5 * (bbMin[2] + bbMax[2]);

  const rayQuery = {
    queryType: 'raycast',
    seedPointWorld: [cx, cy, bbMax[2] + 100.0],
    directionWorld: [0.0, 0.0, -1.0],
  };
  const sliceQuery = {
    queryType: 'live_section',
    seedPointWorld: [cx, cy, cz],
    directionWorld: [0.0, 0.0, 1.0],
    rdpTolMm: 0.25,
  };

  const wRay = await wasm.call('scan.query_analytic', rayQuery);
  const wSlice = await wasm.call('scan.query_analytic', sliceQuery);
  assert.ok(!wRay.json.error && !wSlice.json.error);
  assert.equal(wSlice.json.result.valid, true);
  assert.ok(wSlice.json.result.polylines2D.length > 0, 'Expected non-empty live_section polylines on PG1_aligned.stl');

  // Stream PG1_aligned.stl into x64 worker and assert symmetry on digest, raycast & live_section!
  const pg1X64 = await x64.streamStlFile(pg1StlPath, 16 * 1024 * 1024);
  assert.equal(pg1X64.finishOut.json.result.triangleCount, 7328641);
  assert.equal(pg1X64.finishOut.json.result.contentDigest64, 'c9a5efa46480b016');

  const [xRay, xSlice] = await Promise.all([
    x64.call('scan.query_analytic', rayQuery),
    x64.call('scan.query_analytic', sliceQuery),
  ]);
  assert.equal(wRay.json.result.valid, xRay.json.result.valid);
  assert.equal(wRay.json.result.hit, xRay.json.result.hit);
  if (wRay.json.result.hit) {
    assert.equal(wRay.json.result.triangleIndex, xRay.json.result.triangleIndex);
    for (let k = 0; k < 3; k++) {
      assert.ok(Math.abs(wRay.json.result.originOrPointMm[k] - xRay.json.result.originOrPointMm[k]) <= 1e-4);
    }
  }
  assert.equal(wSlice.json.result.polylines2D.length, xSlice.json.result.polylines2D.length);

  // Positive 2: Direct replacement of active PG1_aligned.stl + ScanBvh WITHOUT workspace.load({}) must stay <= 1.20 GiB!
  const pg1ReloadWasm = await wasm.streamStlFile(pg1StlPath, 16 * 1024 * 1024);
  assert.ok(!pg1ReloadWasm.finishOut.json.error, `Direct PG1 reload failed: ${JSON.stringify(pg1ReloadWasm.finishOut.json.error)}`);
  assert.equal(pg1ReloadWasm.finishOut.json.result.triangleCount, 7328641);
  assert.equal(pg1ReloadWasm.finishOut.json.result.bvhBuilt, true);
  assert.ok(
    pg1ReloadWasm.peakHeapBytes <= 1288490188,
    `Direct PG1 reload peak heap ${pg1ReloadWasm.peakHeapBytes} exceeded 1.20 GiB ceiling (1,288,490,188 B)!`
  );

  const maxPeakBytes = Math.max(pg1Wasm.peakHeapBytes, pg1ReloadWasm.peakHeapBytes);
  const peakMiB = Number((maxPeakBytes / (1024 * 1024)).toFixed(2));
  const reloadPeakMiB = Number((pg1ReloadWasm.peakHeapBytes / (1024 * 1024)).toFixed(2));
  console.log(
    `  [PASS W1-T6] PG1 tris=7,328,641, digest=0xc9a5efa46480b016, reallocs=0, peakHeap=${peakMiB} MiB (reload=${reloadPeakMiB} MiB <= 1228.8 MiB), SLOD=${pg1Tcms.slod.lodTriangleCount} tris, time=${wasmIngestBvhMs} ms`
  );
  return {
    triangleCount: wFin.triangleCount,
    contentDigest64: wFin.contentDigest64,
    vertexReallocCount: wFin.vertexReallocCount,
    peakHeapBytes: maxPeakBytes,
    peakHeapMiB: peakMiB,
    reloadPeakHeapMiB: reloadPeakMiB,
    slodTriangles: pg1Tcms.slod.lodTriangleCount,
    wasmIngestAndBvhMs: wasmIngestBvhMs,
    liveSectionLoops: wSlice.json.result.polylines2D.length,
  };
}

async function main() {
  const suiteStart = performance.now();
  console.log('=== TubeCAD Web-P1 Wasm <-> Windows x64 Symmetry Suite (W1-T1 .. W1-T6) ===');
  const wasm = await WasmKernelClient.create(wasmMjsPath);
  const x64 = await WsReferenceWorkerClient.spawnAndConnect(workerExePath);

  const results = {};
  try {
    results['W1-T1'] = await runW1_T1(wasm, x64);
    results['W1-T2'] = await runW1_T2(wasm, x64);
    results['W1-T3'] = await runW1_T3(wasm, x64);
    results['W1-T4'] = await runW1_T4(wasm);
    results['W1-T5'] = await runW1_T5(wasm, x64);
    results['W1-T6'] = await runW1_T6(wasm, x64);
  } finally {
    wasm.dispose();
    await x64.shutdown();
  }

  const totalSec = Number(((performance.now() - suiteStart) / 1000).toFixed(2));
  const summary = {
    suite: 'SPEC-WEB-P1-v1.0 Symmetry Acceptance Suite',
    completedUtc: new Date().toISOString(),
    nodeVersion: process.version,
    allPassed: true,
    elapsedSeconds: totalSec,
    tests: results,
  };
  fs.mkdirSync(reportDir, { recursive: true });
  fs.writeFileSync(reportJsonPath, JSON.stringify(summary, null, 2), 'utf8');
  console.log(`\n=== ALL W1-T1..W1-T6 SYMMETRY GATES PASSED in ${totalSec}s ===`);
  console.log(`Report saved to: ${reportJsonPath}`);
}

main().catch((err) => {
  console.error('\n[FATAL SYMMETRY SUITE FAILURE]', err);
  process.exit(1);
});
