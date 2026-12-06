// apps/web-lite/tests/unit/ParamExpressionAndCardSchema.test.ts
import { describe, expect, it } from 'vitest';
import type { FeatureDefSchema, FeatureParamSchema, SketchStateSnapshotJson } from '../../src/protocol/KernelTypes';
import { evaluateParamExpression } from '../../src/protocol/ParamExpressionEvaluator';
import { SelectionCategoryMask } from '../../src/state/InteractionStateMachine';
import { projectJsonHasScan } from '../../src/state/WorkspaceRecoveryAndLoad';
import {
  buildCenterRectangleSnapshot,
  SketchDimensionType,
  SolveSpaceConstraintType,
  tryTrimLineSubsegmentInSnapshot,
} from '../../src/tools/SketchGeometryOps2D';
import {
  allowedTargetsToSelectionMask,
  applyScenePickToSchemaValues,
  buildCanonicalParamBag,
  clearOrRemoveSchemaPickItem,
  evaluateFeatureFieldVisibility,
  isSchemaPickSatisfied,
} from '../../src/tools/SolidFeatureTools';

const EXTRUDE_SCHEMA_FIXTURE: FeatureDefSchema = {
  typeId: 'solid.extrude',
  modelTypeName: 'ExtrudeFeature',
  displayName: 'Extrude',
  iconName: 'extrude',
  schemaVersion: 1,
  isCutFeature: false,
  parameters: [
    { key: 'sketchId', displayLabel: 'Profile Sketch', kind: 'ObjectIdRef', default: { kind: 'ObjectIdRef', val: -1 }, editableInCard: false, allowedTargets: ['Sketch'], minPickCount: 1, maxPickCount: 1 },
    { key: 'directionMode', displayLabel: 'Extent Mode', kind: 'EnumChoice', default: { kind: 'EnumChoice', val: 'Normal', idx: 0 }, editableInCard: true, enumOptions: ['Normal', 'TwoSides', 'Symmetric', 'UpToStl', 'UpToBody'] },
    { key: 'depthMm', displayLabel: 'Depth', kind: 'LengthMm', default: { kind: 'LengthMm', val: 25 }, editableInCard: true, unit: 'mm', min: 0.1 },
    { key: 'weldOffsetGapMm', displayLabel: 'Weld Offset Gap', kind: 'LengthMm', default: { kind: 'LengthMm', val: 1.5 }, editableInCard: true, unit: 'mm', min: 0 },
    { key: 'targetBodyId', displayLabel: 'Target Body', kind: 'ObjectIdRef', default: { kind: 'ObjectIdRef', val: -1 }, editableInCard: false, allowedTargets: ['SolidBody'] },
    { key: 'upToBodyBrepZ', displayLabel: 'Internal BRepZ', kind: 'String', default: { kind: 'String', val: '' }, editableInCard: false },
  ],
};

describe('W2-T1: Safe Unit-Aware Expression Parser & Schema-Driven Card Rules', () => {
  it('evaluates length & angle formulas with 100% parity against C++ ParamExpression::evaluateInUnit', () => {
    const r1 = evaluateParamExpression('48.3 / 2 + 1.5 mm', 'mm');
    expect(r1.ok && r1.value).toBeCloseTo(25.65, 9);

    const r2 = evaluateParamExpression('2 in - 0.8 mm', 'mm');
    expect(r2.ok && r2.value).toBeCloseTo(50.0, 9);

    const r3 = evaluateParamExpression('500 um', 'mm');
    expect(r3.ok && r3.value).toBeCloseTo(0.5, 9);

    const r4 = evaluateParamExpression('(90 - 37) deg', 'deg');
    expect(r4.ok && r4.value).toBeCloseTo(53.0, 9);

    const r5 = evaluateParamExpression('pi / 4 rad', 'deg');
    expect(r5.ok && r5.value).toBeCloseTo(45.0, 9);
  });

  it('rejects /0, mismatched parens, cross-domain units, dimensional area products & code injection', () => {
    expect(evaluateParamExpression('10 / 0', 'mm').ok).toBe(false);
    expect(evaluateParamExpression('10 + (5 * 2', 'mm').ok).toBe(false);
    expect(evaluateParamExpression('10 deg', 'mm').ok).toBe(false);
    expect(evaluateParamExpression('5 mm', 'deg').ok).toBe(false);
    expect(evaluateParamExpression('2 in * 3 in', 'mm').ok).toBe(false);
    expect(evaluateParamExpression('10 kg', 'mm').ok).toBe(false);
    expect(evaluateParamExpression('alert(1)', 'mm').ok).toBe(false);
    expect(evaluateParamExpression('', 'mm').ok).toBe(false);
  });

  it('enforces Create vs Edit editableInCard visibility and packs SolidBody handles as string ObjectIdRef', () => {
    const createFields = evaluateFeatureFieldVisibility(EXTRUDE_SCHEMA_FIXTURE, 'Create', {
      directionMode: 'UpToStl',
    });
    const skCreate = createFields.find((f) => f.schema.key === 'sketchId')!;
    expect(skCreate.visible).toBe(true);
    expect(skCreate.readOnly).toBe(false);

    // Internal upToBodyBrepZ is ALWAYS hidden; depthMm hidden in UpToStl while weldOffsetGapMm is visible!
    expect(createFields.find((f) => f.schema.key === 'upToBodyBrepZ')!.visible).toBe(false);
    expect(createFields.find((f) => f.schema.key === 'depthMm')!.visible).toBe(false);
    expect(createFields.find((f) => f.schema.key === 'weldOffsetGapMm')!.visible).toBe(true);

    // In Edit mode, sketchId (editableInCard=false) is readOnly while weldOffsetGapMm stays editable
    const editFields = evaluateFeatureFieldVisibility(EXTRUDE_SCHEMA_FIXTURE, 'Edit', {
      directionMode: 'UpToStl',
    });
    expect(editFields.find((f) => f.schema.key === 'sketchId')!.readOnly).toBe(true);
    expect(editFields.find((f) => f.schema.key === 'weldOffsetGapMm')!.readOnly).toBe(false);

    // Pack ParamBag: sketchId numeric, targetBodyId string handle "B1", formula preserved in expr!
    const bag = buildCanonicalParamBag(
      EXTRUDE_SCHEMA_FIXTURE,
      {
        sketchId: 2,
        directionMode: 'UpToStl',
        weldOffsetGapMm: 25.65,
        targetBodyId: 'B1',
      },
      {
        weldOffsetGapMm: '48.3 / 2 + 1.5 mm',
      }
    );
    expect(bag.sketchId).toEqual({ kind: 'ObjectIdRef', val: 2 });
    expect(bag.targetBodyId).toEqual({ kind: 'ObjectIdRef', val: 'B1' });
    expect(bag.weldOffsetGapMm).toEqual({
      kind: 'LengthMm',
      val: 25.65,
      expr: '48.3 / 2 + 1.5 mm',
    });
  });

  it('distinguishes 0-based selectedProfileIndices (subId===0) from Loft sectionSketchIds & supports × clear/remove', () => {
    const selectedContoursSpec: FeatureParamSchema = {
      key: 'selectedProfileIndices',
      displayLabel: 'Selected Contours',
      kind: 'ObjectIdList',
      default: { kind: 'ObjectIdList', val: [] },
      editableInCard: false,
      minPickCount: 0,
      maxPickCount: 64,
    };
    const loftSectionsSpec: FeatureParamSchema = {
      key: 'sectionSketchIds',
      displayLabel: 'Section Sketches',
      kind: 'ObjectIdList',
      default: { kind: 'ObjectIdList', val: [] },
      editableInCard: true,
      allowedTargets: ['Sketch'],
      minPickCount: 2,
      maxPickCount: 32,
    };
    const splitPlaneSpec: FeatureParamSchema = {
      key: 'splitPlane',
      displayLabel: 'Split Plane',
      kind: 'Plane3D',
      default: { kind: 'Plane3D', val: { origin: [0, 0, 0], normal: [1, 0, 0] } },
      editableInCard: false,
    };

    expect(allowedTargetsToSelectionMask(undefined, 'ObjectIdList', 'selectedProfileIndices')).toBe(
      SelectionCategoryMask.SketchProfile
    );
    expect(allowedTargetsToSelectionMask(['Sketch'], 'ObjectIdList', 'sectionSketchIds')).toBe(
      SelectionCategoryMask.SketchProfile | SelectionCategoryMask.SketchEntity
    );

    const extrudeVals: Record<string, unknown> = { sketchId: -1, selectedProfileIndices: [] };
    // subId === 0 MUST be accepted for selectedProfileIndices!
    applyScenePickToSchemaValues(
      selectedContoursSpec,
      {
        tier: 4,
        category: 'SketchProfile',
        handle: 'Sketch_3:Profile_0',
        objectId: 3,
        subId: 0,
        label: 'Profile #1',
        pointWorld: [10, 10, 0],
        screenDistPx: 0,
        rayDepthMm: 100,
      },
      extrudeVals
    );
    expect(extrudeVals.selectedProfileIndices).toEqual([0]);
    expect(extrudeVals.sketchId).toBe(3);

    applyScenePickToSchemaValues(
      selectedContoursSpec,
      {
        tier: 4,
        category: 'SketchProfile',
        handle: 'Sketch_3:Profile_1',
        objectId: 3,
        subId: 1,
        label: 'Profile #2',
        pointWorld: [20, 20, 0],
        screenDistPx: 0,
        rayDepthMm: 100,
      },
      extrudeVals
    );
    expect(extrudeVals.selectedProfileIndices).toEqual([0, 1]);

    // Remove item index 0 via × button helper -> leaves [1]
    clearOrRemoveSchemaPickItem(selectedContoursSpec, extrudeVals, 0);
    expect(extrudeVals.selectedProfileIndices).toEqual([1]);

    // Loft sectionSketchIds accepts BOTH SketchProfile (sketchId=1) AND SketchCurve (sketchId=2)
    const loftVals: Record<string, unknown> = { sectionSketchIds: [] };
    const adv1 = applyScenePickToSchemaValues(
      loftSectionsSpec,
      {
        tier: 4,
        category: 'SketchProfile',
        handle: 'Sketch_1:Profile_0',
        objectId: 1,
        subId: 0,
        label: 'Sketch 1 Profile',
        pointWorld: [0, 0, 0],
        screenDistPx: 0,
        rayDepthMm: 80,
      },
      loftVals
    );
    expect(adv1).toBe(false); // Multi-pick stays active
    applyScenePickToSchemaValues(
      loftSectionsSpec,
      {
        tier: 3,
        category: 'SketchCurve',
        handle: 'Sketch_2:Entity_5',
        objectId: 2,
        subId: 5,
        label: 'Sketch 2 Wire',
        pointWorld: [0, 0, 30],
        screenDistPx: 2,
        rayDepthMm: 90,
      },
      loftVals
    );
    expect(loftVals.sectionSketchIds).toEqual([1, 2]);
    expect(isSchemaPickSatisfied(loftSectionsSpec, loftVals.sectionSketchIds, 2)).toBe(true);

    // Clearing Plane3D via × sets null and invalidates required pick until re-picked
    const splitVals: Record<string, unknown> = { splitPlane: { origin: [0, 0, 0], normal: [1, 0, 0] } };
    expect(isSchemaPickSatisfied(splitPlaneSpec, splitVals.splitPlane, 1)).toBe(true);
    clearOrRemoveSchemaPickItem(splitPlaneSpec, splitVals);
    expect(splitVals.splitPlane).toBeNull();
    expect(isSchemaPickSatisfied(splitPlaneSpec, splitVals.splitPlane, 1)).toBe(false);
  });

  it('builds Center Rectangle with construction diagonals + midpoint & trims intersecting line sub-segments', () => {
    const emptySnap: SketchStateSnapshotJson = {
      points: [],
      lines: [],
      circles: [],
      arcs: [],
      constraints: [],
      dimensions: [],
      nextEntityId: 1,
      nextConstraintId: 1,
      nextDimensionId: 1,
    };
    const cRect = buildCenterRectangleSnapshot(emptySnap, 0, 0, 25, 15, false, true)!;
    expect(cRect).not.toBeNull();
    expect(cRect.lines.filter((l) => !l.c)).toHaveLength(4);
    expect(cRect.lines.filter((l) => l.c)).toHaveLength(2); // 2 construction diagonals
    expect(cRect.constraints.some((c) => c.type === SolveSpaceConstraintType.PointOnLine && c.val === 0.5)).toBe(true);
    expect(cRect.constraints.some((c) => c.type === SolveSpaceConstraintType.Fixed)).toBe(true);

    // Horizontal line (-20,0)->(40,0) crossed by vertical line (10,-20)->(10,20): trim right overhang at (30,0)
    const crossSnap: SketchStateSnapshotJson = {
      points: [
        { id: 1, x: -20, y: 0, c: false },
        { id: 2, x: 40, y: 0, c: false },
        { id: 3, x: 10, y: -20, c: false },
        { id: 4, x: 10, y: 20, c: false },
      ],
      lines: [
        { id: 5, s: 1, e: 2, c: false },
        { id: 6, s: 3, e: 4, c: false },
      ],
      circles: [],
      arcs: [],
      constraints: [],
      dimensions: [],
      nextEntityId: 7,
      nextConstraintId: 1,
      nextDimensionId: 1,
    };
    const trimmed = tryTrimLineSubsegmentInSnapshot(crossSnap, 5, 30, 0)!;
    expect(trimmed).not.toBeNull();
    const ln5 = trimmed.lines.find((l) => l.id === 5)!;
    const newEnd = trimmed.points.find((p) => p.id === ln5.e)!;
    expect(newEnd.x).toBeCloseTo(10, 5);
    expect(newEnd.y).toBeCloseTo(0, 5);

    // Line × Circle chord trim + cleanup of DimensionInfo & endpoint Distance constraint on trimmed line
    const lineCircleSnap: SketchStateSnapshotJson = {
      points: [
        { id: 1, x: -30, y: 0, c: false },
        { id: 2, x: 30, y: 0, c: false },
        { id: 3, x: 0, y: 0, c: false },
      ],
      lines: [{ id: 4, s: 1, e: 2, c: false }],
      circles: [{ id: 5, center: 3, r: 10, c: false }],
      arcs: [],
      constraints: [{ id: 1, type: SolveSpaceConstraintType.Distance, e1: 1, e2: 2, val: 60 }],
      dimensions: [{ id: 1, cid: 1, type: SketchDimensionType.Length, e1: 4, e2: -1, val: 60, dx: 0, dy: 8 }],
      nextEntityId: 6,
      nextConstraintId: 2,
      nextDimensionId: 2,
    };
    const trimmedAtCircle = tryTrimLineSubsegmentInSnapshot(lineCircleSnap, 4, 22, 0)!;
    expect(trimmedAtCircle).not.toBeNull();
    expect(trimmedAtCircle.dimensions).toHaveLength(0);
    expect(trimmedAtCircle.constraints).toHaveLength(0);
    const ln4After = trimmedAtCircle.lines.find((l) => l.id === 4)!;
    const endAfter = trimmedAtCircle.points.find((p) => p.id === ln4After.e)!;
    expect(endAfter.x).toBeCloseTo(10, 5);
  });

  it('enforces C++ SketchDimensionType (0..4) parity, scanRef detection & strict TopoRef/Boolean pick guards', () => {
    expect(SketchDimensionType).toEqual({
      Length: 0,
      Distance: 1,
      Radius: 2,
      Diameter: 3,
      Angle: 4,
    });

    // projectJsonHasScan detects C++ ProjectSerializerV2 `scanRef` even when scanState.hasState === false
    expect(projectJsonHasScan({ schemaVersion: 3, scanRef: { filePath: '', originalTriangles: 0 } })).toBe(false);
    expect(projectJsonHasScan({ schemaVersion: 3, scanRef: { filePath: 'chassis.stl', originalTriangles: 3200 } })).toBe(true);
    expect(projectJsonHasScan({ schemaVersion: 3, features: [{ canonicalParams: { directionMode: { val: 'UpToStl' } } }] })).toBe(true);

    // Whole-body SolidBody row ("B1") must NOT pollute openFaceRefs (requires "B*.F*"), and Boolean rejects duplicate body
    const openFaceSpec: FeatureParamSchema = {
      key: 'openFaceRefs',
      displayLabel: 'Open Faces',
      kind: 'TopoRefList',
      default: { kind: 'TopoRefList', val: [] },
      editableInCard: false,
      allowedTargets: ['AnyFace'],
    };
    const vals: Record<string, unknown> = { openFaceRefs: [], firstShapeId: 'B1', secondShapeId: '' };
    applyScenePickToSchemaValues(
      openFaceSpec,
      { tier: 4, category: 'SolidBody', handle: 'B1', ownerHandle: 'B1', label: 'Solid B1', pointWorld: [0, 0, 0], screenDistPx: 0, rayDepthMm: 0 },
      vals
    );
    expect(vals.openFaceRefs).toEqual([]);

    const secondBodySpec: FeatureParamSchema = {
      key: 'secondShapeId',
      displayLabel: 'Tool Body',
      kind: 'ObjectIdRef',
      default: { kind: 'ObjectIdRef', val: -1 },
      editableInCard: false,
      allowedTargets: ['SolidBody'],
    };
    applyScenePickToSchemaValues(
      secondBodySpec,
      { tier: 4, category: 'SolidBody', handle: 'B1', ownerHandle: 'B1', label: 'Solid B1', pointWorld: [0, 0, 0], screenDistPx: 0, rayDepthMm: 0 },
      vals
    );
    expect(vals.secondShapeId).toBe(''); // Duplicate B1 rejected!
    applyScenePickToSchemaValues(
      secondBodySpec,
      { tier: 4, category: 'SolidBody', handle: 'B2', ownerHandle: 'B2', label: 'Solid B2', pointWorld: [0, 0, 0], screenDistPx: 0, rayDepthMm: 0 },
      vals
    );
    expect(vals.secondShapeId).toBe('B2');
  });
});
