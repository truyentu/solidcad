// apps/web-lite/src/tools/IWebInteractiveTool.ts
// 4-Beat Interactive Tool Contract (Activate -> Pick & Live Preview -> Validate -> Commit/Cancel, <= 450 lines).

import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import type { ViewportGizmos } from '../viewport/ViewportGizmos';

export interface ToolRuntimeContext {
  readonly store: WorkspaceStore;
  readonly sceneMgr: ThreeSceneManager;
  readonly gizmos: ViewportGizmos;
}

export interface IWebInteractiveTool {
  readonly id: string;
  readonly label: string;
  readonly selectionMask: number;

  onActivate(ctx: ToolRuntimeContext): void | Promise<void>;
  onScenePick?(ctx: ToolRuntimeContext, entity: PickedSceneEntity, ev: PointerEvent): void | Promise<void>;
  onConfirm?(ctx: ToolRuntimeContext): Promise<boolean>;
  onCancel(ctx: ToolRuntimeContext): void | Promise<void>;
}
