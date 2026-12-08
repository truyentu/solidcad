// apps/web-lite/src/state/InteractionStateMachine.ts
// 5-Beat CAD Interaction State Machine (Idle3D / ToolActive / SketchEdit2D / SubDEditMode / CamInspect, <= 450 lines).

import type { Vec3Tuple } from '../protocol/KernelTypes';
import { Signal } from './Signals';

export type WorkflowTabId =
  | 'ScanPrep'
  | 'DatumSlice'
  | 'Solid3D'
  | 'TubeFrame'
  | 'SheetMetal'
  | 'SurfaceSubD'
  | 'InspectExport';

export type InteractionMode = 'Idle3D' | 'ToolActive' | 'SketchEdit2D' | 'SubDEditMode' | 'CamInspect';

export const SelectionCategoryMask = {
  None: 0,
  Gizmo: 1 << 0,
  VertexOrDatumPt: 1 << 1,
  SolidEdge: 1 << 2,
  SketchEntity: 1 << 3,
  SketchProfile: 1 << 4,
  PlanarFace: 1 << 5,
  AnyFace: 1 << 6,
  SolidBody: 1 << 7,
  TubeMember: 1 << 8,
  DatumPlane: 1 << 9,
  DatumAxis: 1 << 10,
  StlSurface: 1 << 11,
  AllIdle:
    (1 << 0) |
    (1 << 1) |
    (1 << 2) |
    (1 << 3) |
    (1 << 4) |
    (1 << 5) |
    (1 << 6) |
    (1 << 7) |
    (1 << 8) |
    (1 << 9) |
    (1 << 10) |
    (1 << 11),
} as const;

export interface PickedSceneEntity {
  readonly tier: 1 | 2 | 3 | 4 | 5;
  readonly category:
    | 'Gizmo'
    | 'SketchPoint'
    | 'DatumPoint'
    | 'SubDCageVertex'
    | 'SubDCageEdge'
    | 'SubDCageFace'
    | 'SolidEdge'
    | 'SketchCurve'
    | 'DatumAxis'
    | 'SketchProfile'
    | 'SolidBody'
    | 'SolidFace'
    | 'TubeFace'
    | 'DatumPlane'
    | 'StlSurface';
  readonly handle: string;          // e.g. "B1.F3", "B1.E5", "T1.F1", "DatumPlane_-1", "Sketch_1:Profile_0"
  readonly ownerHandle?: string;    // e.g. "B1", "T1"
  readonly objectId?: number;
  readonly subId?: number;
  readonly edgePair?: readonly [number, number];
  readonly label: string;
  readonly pointWorld: Vec3Tuple;
  readonly normalWorld?: Vec3Tuple;
  readonly screenDistPx: number;
  readonly rayDepthMm: number;
  readonly faceSlotIndex?: number;
  readonly edgeSlotIndex?: number;
}

export class InteractionStateMachine {
  readonly activeTab = new Signal<WorkflowTabId>('ScanPrep');
  readonly mode = new Signal<InteractionMode>('Idle3D');
  readonly activeToolId = new Signal<string | null>(null);
  readonly activeSketchToolId = new Signal<string>('sketch.select');
  readonly selectionMask = new Signal<number>(SelectionCategoryMask.AllIdle);
  readonly guidedPrompt = new Signal<string>('Ready — Import an STL Scan, choose a Reference Plane, or press [S] for commands.');

  setTab(tab: WorkflowTabId): void {
    if (this.mode.value === 'SketchEdit2D') return;
    if (this.mode.value === 'ToolActive') {
      this.cancelActiveTool();
    } else if (this.mode.value === 'SubDEditMode' && tab !== 'SurfaceSubD') {
      this.exitSubDEditMode();
    }
    this.activeTab.value = tab;
  }

  activateTool(toolId: string, mask: number, promptText: string): void {
    this.activeToolId.value = toolId;
    this.mode.value = toolId.startsWith('inspect.') ? 'CamInspect' : 'ToolActive';
    this.selectionMask.value = mask;
    this.guidedPrompt.value = promptText;
  }

  enterSketchMode(sketchName: string): void {
    this.activeToolId.value = null;
    this.mode.value = 'SketchEdit2D';
    this.activeSketchToolId.value = 'sketch.select';
    this.selectionMask.value =
      SelectionCategoryMask.VertexOrDatumPt |
      SelectionCategoryMask.SketchEntity |
      SelectionCategoryMask.SketchProfile |
      SelectionCategoryMask.SolidEdge;
    this.guidedPrompt.value = `Editing ${sketchName} — Draw Line/Rect/Circle/Arc, drag points at 60 FPS, or click Finish Sketch.`;
  }

  exitSketchMode(): void {
    this.mode.value = 'Idle3D';
    this.activeToolId.value = null;
    this.activeSketchToolId.value = 'sketch.select';
    this.selectionMask.value = SelectionCategoryMask.AllIdle;
    this.guidedPrompt.value = 'Sketch finished — Select a Closed Profile to Extrude / Revolve.';
  }

  enterSubDEditMode(targetName: string): void {
    this.activeToolId.value = 'surface.edit_cage';
    this.mode.value = 'SubDEditMode';
    this.selectionMask.value = SelectionCategoryMask.AllIdle;
    this.guidedPrompt.value = `Editing Sub-D Cage (${targetName}) — Select Vertices/Edges/Faces, drag Triad, or press Esc to finish.`;
  }

  exitSubDEditMode(): void {
    this.activeToolId.value = null;
    this.mode.value = 'Idle3D';
    this.selectionMask.value = SelectionCategoryMask.AllIdle;
    this.guidedPrompt.value = 'Exited Sub-D Edit Cage mode.';
  }

  returnToIdle(): void {
    this.cancelActiveTool();
  }

  cancelActiveTool(): void {
    if (this.mode.value === 'SketchEdit2D') {
      this.activeSketchToolId.value = 'sketch.select';
      this.guidedPrompt.value = 'Sketch Select / Drag active — Drag points or choose a drawing/constraint tool.';
      return;
    }
    this.activeToolId.value = null;
    this.mode.value = 'Idle3D';
    this.selectionMask.value = SelectionCategoryMask.AllIdle;
    this.guidedPrompt.value = 'Ready — Click any Face/Edge/Plane for quick actions or press [S] to search.';
  }
}
