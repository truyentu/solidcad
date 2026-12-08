// apps/web-lite/src/viewport/ThreeSceneManager.ts
// On-Demand WebGL2 Renderer (0 Draw Calls When Idle, DPR <= 1.5), 3-Point Studio Rig & GPU Diagnostics (<= 450 lines).

import * as THREE from 'three';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { CadCameraController } from './CadCameraController';
import { SelectionArbitrator, type PickQueryContext } from './SelectionArbitrator';
import { SurfaceInspectionShaders } from './SurfaceInspectionShaders';
import { TcmsMeshBuilder } from './TcmsMeshBuilder';

export interface WebGlHardwareInfo {
  readonly webgl2: boolean;
  readonly vendor: string;
  readonly renderer: string;
  readonly renderCalls: number;
  readonly geometries: number;
  readonly textures: number;
}

export class ThreeSceneManager {
  readonly renderer: THREE.WebGLRenderer;
  readonly scene = new THREE.Scene();
  readonly meshBuilder = new TcmsMeshBuilder();
  readonly surfaceShaders = new SurfaceInspectionShaders();
  readonly cameraCtrl: CadCameraController;
  readonly arbitrator = new SelectionArbitrator();

  private readonly keyLight = new THREE.DirectionalLight(0xffffff, 1.45);
  private readonly fillLight = new THREE.DirectionalLight(0xdbeafe, 0.65);
  private readonly rimLight = new THREE.DirectionalLight(0xfef3c7, 0.48);
  private readonly ambientLight = new THREE.HemisphereLight(0xf8fafc, 0x64748b, 0.72);
  private readonly gridHelper = new THREE.GridHelper(400, 20, 0x94a3b8, 0xcbd5e1);

  private cadSectionClip: THREE.Plane | null = null;
  private rafPending = false;
  private disposed = false;
  private hasAutoFittedOnce = false;
  private resizeObserver: ResizeObserver | null = null;
  private readonly beforeRenderCallbacks: ((cam: THREE.Camera) => void)[] = [];
  private readonly afterRenderCallbacks: (() => void)[] = [];

  constructor(
    public readonly container: HTMLElement,
    public readonly store: WorkspaceStore
  ) {
    this.renderer = new THREE.WebGLRenderer({
      antialias: true,
      alpha: true,
      powerPreference: 'high-performance',
      logarithmicDepthBuffer: false,
      stencil: false,
    });
    this.renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 1.5));
    this.renderer.localClippingEnabled = true;
    this.renderer.info.autoReset = false;
    this.renderer.domElement.className = 'tc-webgl-canvas';
    this.renderer.domElement.setAttribute('data-testid', 'viewport-canvas');
    container.appendChild(this.renderer.domElement);

    this.cameraCtrl = new CadCameraController(() => this.requestRender());

    // Assemble Studio Lighting + 6 TCMS Groups + Overlay Group
    this.gridHelper.position.y = -0.02;
    (this.gridHelper.material as THREE.Material).transparent = true;
    (this.gridHelper.material as THREE.Material).opacity = 0.35;

    this.scene.add(
      this.ambientLight,
      this.keyLight,
      this.fillLight,
      this.rimLight,
      this.gridHelper,
      this.meshBuilder.scanGroup,
      this.meshBuilder.datumGroup,
      this.meshBuilder.brepGroup,
      this.meshBuilder.bedgGroup,
      this.meshBuilder.ghostGroup,
      this.meshBuilder.sketchGroup,
      this.meshBuilder.highlightGroup
    );

    this.syncViewportSize();
    this.resizeObserver = new ResizeObserver(() => {
      this.syncViewportSize();
      this.requestRender();
    });
    this.resizeObserver.observe(container);

    // Subscribe reactive store -> On-Demand Render!
    store.theme.subscribe((th) => {
      this.meshBuilder.setThemeColors(th === 'dark-sky');
      this.requestRender();
    }, true);

    store.navPreset.subscribe((p) => this.cameraCtrl.setNavPreset(p), true);
    store.orthoProjection.subscribe((ortho) => this.cameraCtrl.setOrthographic(ortho), true);

    store.stlOpacity.subscribe((op) => {
      this.meshBuilder.setStlOpacity(op);
      this.requestRender();
    }, true);

    store.hiddenHandles.subscribe((hidden) => {
      this.meshBuilder.applyVisibilityMask(hidden);
      this.requestRender();
    });

    store.latestTcms.subscribe((pkt) => {
      if (!pkt) return;
      const isSk2dDragOnly = (pkt.flags & ~8) === 0; // TcmsFlags.HasSk2d === 8
      const clearSlod = !isSk2dDragOnly && store.retainedSlod.value === null;
      this.meshBuilder.applyPacket(pkt, store.hiddenHandles.value, clearSlod);
      if (!isSk2dDragOnly) {
        this.updateForegroundSketchClip();
        if (!this.hasAutoFittedOnce && pkt.hasValidSceneBounds && (pkt.slod || (pkt.brep && pkt.brep.triangleCount > 0))) {
          this.hasAutoFittedOnce = true;
          this.cameraCtrl.fitBounds(pkt.sceneBBoxMinMm, pkt.sceneBBoxMaxMm, true);
        }
      }
      this.requestRender();
    });

    store.activeSketch.subscribe(() => {
      this.updateForegroundSketchClip();
      this.requestRender();
    });

    store.autoClipForeground.subscribe(() => {
      this.updateForegroundSketchClip();
      this.requestRender();
    });

    const syncHighlight = () => {
      const hov = store.hoveredEntity.value;
      const sel = store.selectedEntity.value;
      this.meshBuilder.updateHoverAndSelectionHighlight(
        hov?.faceSlotIndex ?? null,
        sel?.faceSlotIndex ?? null,
        hov?.edgeSlotIndex ?? null,
        sel?.edgeSlotIndex ?? null
      );
      this.requestRender();
    };
    store.hoveredEntity.subscribe(syncHighlight);
    store.selectedEntity.subscribe(syncHighlight);
  }

  setCadSectionClipPlane(plane: THREE.Plane | null): void {
    this.cadSectionClip = plane;
    this.updateForegroundSketchClip();
    this.requestRender();
  }

  private updateForegroundSketchClip(): void {
    const sk = this.store.activeSketch.value;
    let stlClip: THREE.Plane | null = null;
    if (sk && this.store.fsm.mode.value === 'SketchEdit2D' && this.store.autoClipForeground.value) {
      const o = new THREE.Vector3(...sk.plane.origin);
      const n = new THREE.Vector3(...sk.plane.normal).normalize();
      const camPos = this.cameraCtrl.activeCamera.position;
      // Keep the half-space behind the sketch plane relative to camera (0ms GPU fragment clip!)
      const awayFromCam = o.clone().sub(camPos).dot(n) >= 0 ? n : n.clone().negate();
      stlClip = new THREE.Plane().setFromNormalAndCoplanarPoint(awayFromCam, o);
    }
    this.meshBuilder.setSectionClipPlanes(this.cadSectionClip, stlClip);
    this.surfaceShaders.setClippingPlanes(this.cadSectionClip ? [this.cadSectionClip] : []);
  }

  syncViewportSize(): void {
    const rect = this.container.getBoundingClientRect();
    const w = Math.max(1, Math.floor(rect.width || 1280));
    const h = Math.max(1, Math.floor(rect.height || 720));
    this.renderer.setSize(w, h, false);
    this.cameraCtrl.setViewportSize(w, h);
    this.meshBuilder.updateResolution(w, h);
  }

  /**
   * On-Demand Dirty-Flag Render Loop:
   * Schedules at most 1 animation frame; drops strictly to 0 draw calls/sec when idle!
   */
  requestRender(): void {
    if (this.rafPending || this.disposed) return;
    this.rafPending = true;
    requestAnimationFrame((nowMs) => {
      this.rafPending = false;
      if (this.disposed) return;
      this.renderImmediate(nowMs);
    });
  }

  onBeforeRender(cb: (cam: THREE.Camera) => void): void {
    this.beforeRenderCallbacks.push(cb);
  }

  onAfterRender(cb: () => void): void {
    this.afterRenderCallbacks.push(cb);
  }

  renderImmediate(nowMs = performance.now()): void {
    const keepAnimating = this.cameraCtrl.stepAnimation(nowMs);
    const cam = this.cameraCtrl.activeCamera;

    // Studio 3-point rig tracks camera orientation for consistent metallic B-Rep specularity
    const right = new THREE.Vector3(1, 0, 0).applyQuaternion(cam.quaternion);
    const up = new THREE.Vector3(0, 1, 0).applyQuaternion(cam.quaternion);
    const fwd = new THREE.Vector3(0, 0, 1).applyQuaternion(cam.quaternion);
    this.keyLight.position.copy(right).multiplyScalar(1.2).addScaledVector(up, 1.6).addScaledVector(fwd, 1.4).multiplyScalar(500);
    this.fillLight.position.copy(right).multiplyScalar(-1.5).addScaledVector(up, 0.5).addScaledVector(fwd, 1.1).multiplyScalar(500);
    this.rimLight.position.copy(up).multiplyScalar(1.2).addScaledVector(fwd, -1.6).multiplyScalar(500);

    for (const cb of this.beforeRenderCallbacks) cb(cam);
    this.renderer.render(this.scene, cam);
    for (const cb of this.afterRenderCallbacks) cb();
    if (keepAnimating) {
      this.requestRender();
    }
  }

  buildPickContext(
    clientX: number,
    clientY: number,
    gizmoPicker?: PickQueryContext['gizmoPicker'],
    cagePicker?: PickQueryContext['cagePicker']
  ): PickQueryContext {
    const rect = this.renderer.domElement.getBoundingClientRect();
    return {
      screenX: clientX - rect.left,
      screenY: clientY - rect.top,
      viewportWidth: Math.max(1, rect.width),
      viewportHeight: Math.max(1, rect.height),
      camera: this.cameraCtrl.activeCamera,
      meshBuilder: this.meshBuilder,
      mask: this.store.fsm.selectionMask.value,
      lockStl: this.store.lockStl.value,
      hiddenHandles: this.store.hiddenHandles.value,
      gizmoPicker,
      cagePicker,
    };
  }

  fitAllScene(immediate = false): void {
    const pkt = this.store.latestTcms.value;
    if (pkt?.hasValidSceneBounds) {
      this.cameraCtrl.fitBounds(pkt.sceneBBoxMinMm, pkt.sceneBBoxMaxMm, immediate);
    } else {
      this.cameraCtrl.fitBounds([-100, -100, -100], [100, 100, 100], immediate);
    }
  }

  getHardwareInfo(): WebGlHardwareInfo {
    const gl = this.renderer.getContext();
    const dbg = gl.getExtension('WEBGL_debug_renderer_info');
    const vendor = dbg ? String(gl.getParameter(dbg.UNMASKED_VENDOR_WEBGL)) : String(gl.getParameter(gl.VENDOR));
    const renderer = dbg ? String(gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL)) : String(gl.getParameter(gl.RENDERER));
    return {
      webgl2: this.renderer.capabilities.isWebGL2,
      vendor,
      renderer,
      renderCalls: this.renderer.info.render.calls,
      geometries: this.renderer.info.memory.geometries,
      textures: this.renderer.info.memory.textures,
    };
  }

  dispose(): void {
    this.disposed = true;
    this.resizeObserver?.disconnect();
    this.surfaceShaders.dispose();
    this.meshBuilder.disposeAll();
    this.renderer.dispose();
  }
}
