// apps/web-lite/src/copilot/TubeScriptSketchDsl.ts
// SketchBuilder (11 methods + 14 ConstraintTypes) emitting canonical CreateSketchOp JSON (<= 450 lines).

import type { UnitDomain } from '../protocol/ParamExpressionEvaluator';
import {
  asSequence,
  bindMethodArgs,
  CONSTRAINT_ORDINALS,
  makeTsTuple,
  parseQuantity,
  pyTruthyValue,
  requireInt,
  requireStr,
  type TsCallableTarget,
  type TsValue,
} from './TubeScriptCodecs';
import { TubeScriptCompileError } from './TubeScriptLexer';

export * from './TubeScriptCodecs';

function parsePt2(xy: TsValue): readonly [number, number] {
  const seq = asSequence(xy, '2D point (u, v)');
  if (seq.length !== 2) throw new TubeScriptCompileError(`Expected 2D point (u, v), got length ${seq.length}.`);
  return [parseQuantity(seq[0]!, 'mm')[0], parseQuantity(seq[1]!, 'mm')[0]];
}

export const SKETCH_WHITELIST = new Set<string>([
  'point', 'line', 'circle', 'arc', 'constrain',
  'center_rect', 'corner_rect', 'slot', 'polygon',
  'closed_polyline', 'open_polyline',
]);

export class SketchBuilder implements TsCallableTarget {
  readonly __tsKind = 'sketch' as const;
  readonly points: Record<string, unknown>[] = [];
  readonly lines: Record<string, unknown>[] = [];
  readonly circles: Record<string, unknown>[] = [];
  readonly arcs: Record<string, unknown>[] = [];
  readonly constraints: Record<string, unknown>[] = [];
  readonly dimensions: Record<string, unknown>[] = [];
  private nextEnt = 1;
  private nextCon = 1;
  private readonly nextDim = 1;

  constructor(
    public readonly symbolicId: number,
    public readonly name: string,
    public readonly supportKind: string,
    public readonly planePv: Record<string, unknown>,
    public readonly refPlaneId = 0,
    public readonly refPlaneName = '',
    public readonly hostFaceHandle = '',
    public readonly flipNormal = false
  ) {}

  point(xy: TsValue, fixed = false, construction = false): number {
    const [x, y] = parsePt2(xy);
    const pid = this.nextEnt++;
    this.points.push({ id: pid, x, y, c: Boolean(construction) });
    if (fixed) this.constrain('Fixed', pid);
    return pid;
  }

  line(p1: TsValue, p2: TsValue, construction = false, fixEndpoints = false): number {
    const sId = typeof p1 === 'number' ? Math.trunc(p1) : this.point(p1, fixEndpoints, construction);
    const eId = typeof p2 === 'number' ? Math.trunc(p2) : this.point(p2, fixEndpoints, construction);
    const lid = this.nextEnt++;
    this.lines.push({ id: lid, s: sId, e: eId, c: Boolean(construction) });
    return lid;
  }

  circle(center: TsValue, dia: TsValue, radius: TsValue, diameter: TsValue, fixedCenter = true, construction = false): number {
    const diaEff = dia !== null ? dia : diameter;
    let rMm: number;
    if (diaEff !== null) rMm = 0.5 * parseQuantity(diaEff, 'mm')[0];
    else if (radius !== null) rMm = parseQuantity(radius, 'mm')[0];
    else throw new TubeScriptCompileError('sk.circle requires either dia=... or radius=...');
    if (rMm <= 1e-4) throw new TubeScriptCompileError('Circle radius must be > 0.');
    const cidPt = typeof center === 'number' ? Math.trunc(center) : this.point(center, fixedCenter, true);
    const cirId = this.nextEnt++;
    this.circles.push({ id: cirId, center: cidPt, r: rMm, c: Boolean(construction) });
    if (fixedCenter && !construction) this.constrain('Radius', cirId, -1, rMm);
    return cirId;
  }

  arc(center: TsValue, start: TsValue, end: TsValue, construction = false, fixPoints = true): number {
    const cId = typeof center === 'number' ? Math.trunc(center) : this.point(center, fixPoints, true);
    const sId = typeof start === 'number' ? Math.trunc(start) : this.point(start, fixPoints, construction);
    const eId = typeof end === 'number' ? Math.trunc(end) : this.point(end, fixPoints, construction);
    const aid = this.nextEnt++;
    this.arcs.push({ id: aid, center: cId, s: sId, e: eId, c: Boolean(construction) });
    return aid;
  }

  constrain(kind: string, e1: number, e2 = -1, value: TsValue = 0.0): number {
    const ord = CONSTRAINT_ORDINALS[kind];
    if (ord === undefined) throw new TubeScriptCompileError(`Unknown sketch constraint '${kind}'.`);
    const unit: UnitDomain = kind === 'Angle' ? 'deg' : 'mm';
    const vNum = value !== null ? parseQuantity(value, unit)[0] : 0.0;
    const cid = this.nextCon++;
    this.constraints.push({ id: cid, type: ord, e1: Math.trunc(e1), e2: Math.trunc(e2), val: vNum });
    return cid;
  }

  centerRect(center: TsValue, w: TsValue, h: TsValue, filletR: TsValue, mouseHoleR: TsValue, width: TsValue, height: TsValue): number[] {
    const wEff = w !== null ? w : width;
    const hEff = h !== null ? h : height;
    if (wEff === null || hEff === null) throw new TubeScriptCompileError('sk.center_rect requires w=... and h=...');
    const [cx, cy] = parsePt2(center);
    const [rectW] = parseQuantity(wEff, 'mm');
    const [rectH] = parseQuantity(hEff, 'mm');
    const fr = pyTruthyValue(filletR) ? parseQuantity(filletR, 'mm')[0] : 0.0;
    const mr = pyTruthyValue(mouseHoleR) ? parseQuantity(mouseHoleR, 'mm')[0] : 0.0;
    if (rectW <= 1e-3 || rectH <= 1e-3) throw new TubeScriptCompileError('Rectangle width and height must be > 0.');
    const x0 = cx - 0.5 * rectW; const x1 = cx + 0.5 * rectW;
    const y0 = cy - 0.5 * rectH; const y1 = cy + 0.5 * rectH;

    if (fr > 1e-4) {
      if (2.0 * fr >= Math.min(rectW, rectH)) throw new TubeScriptCompileError('Rectangle fillet_r too large.');
      const pb0 = this.point(makeTsTuple([x0 + fr, y0]), true);
      const pb1 = this.point(makeTsTuple([x1 - fr, y0]), true);
      const pr0 = this.point(makeTsTuple([x1, y0 + fr]), true);
      const pr1 = this.point(makeTsTuple([x1, y1 - fr]), true);
      const pt0 = this.point(makeTsTuple([x1 - fr, y1]), true);
      const pt1 = this.point(makeTsTuple([x0 + fr, y1]), true);
      const pl0 = this.point(makeTsTuple([x0, y1 - fr]), true);
      const pl1 = this.point(makeTsTuple([x0, y0 + fr]), true);
      return [
        this.line(pb0, pb1), this.arc(makeTsTuple([x1 - fr, y0 + fr]), pb1, pr0),
        this.line(pr0, pr1), this.arc(makeTsTuple([x1 - fr, y1 - fr]), pr1, pt0),
        this.line(pt0, pt1), this.arc(makeTsTuple([x0 + fr, y1 - fr]), pt1, pl0),
        this.line(pl0, pl1), this.arc(makeTsTuple([x0 + fr, y0 + fr]), pl1, pb0),
      ];
    }
    if (mr > 1e-4) {
      if (2.2 * mr >= Math.min(rectW, rectH)) throw new TubeScriptCompileError('mouse_hole_r too large.');
      const pMBot = this.point(makeTsTuple([x0 + mr, y0]), true);
      const pBr = this.point(makeTsTuple([x1, y0]), true);
      const pTr = this.point(makeTsTuple([x1, y1]), true);
      const pTl = this.point(makeTsTuple([x0, y1]), true);
      const pMLft = this.point(makeTsTuple([x0, y0 + mr]), true);
      return [
        this.line(pMBot, pBr), this.line(pBr, pTr), this.line(pTr, pTl),
        this.line(pTl, pMLft), this.arc(makeTsTuple([x0, y0]), pMBot, pMLft),
      ];
    }
    const p0 = this.point(makeTsTuple([x0, y0]), true);
    const p1 = this.point(makeTsTuple([x1, y0]));
    const p2 = this.point(makeTsTuple([x1, y1]));
    const p3 = this.point(makeTsTuple([x0, y1]));
    const l0 = this.line(p0, p1); const l1 = this.line(p1, p2);
    const l2 = this.line(p2, p3); const l3 = this.line(p3, p0);
    this.constrain('Horizontal', l0); this.constrain('Vertical', l1);
    this.constrain('Horizontal', l2); this.constrain('Vertical', l3);
    this.constrain('Distance', p0, p1, rectW); this.constrain('Distance', p1, p2, rectH);
    return [l0, l1, l2, l3];
  }

  cornerRect(pMin: TsValue, pMax: TsValue): number[] {
    const [x0, y0] = parsePt2(pMin);
    const [x1, y1] = parsePt2(pMax);
    return this.centerRect(makeTsTuple([0.5 * (x0 + x1), 0.5 * (y0 + y1)]), Math.abs(x1 - x0), Math.abs(y1 - y0), 0, 0, null, null);
  }

  slot(p1: TsValue, p2: TsValue, width: TsValue): number[] {
    const [x1, y1] = parsePt2(p1);
    const [x2, y2] = parsePt2(p2);
    const [w] = parseQuantity(width, 'mm');
    const r = 0.5 * w;
    const dx = x2 - x1; const dy = y2 - y1;
    const segLen = Math.hypot(dx, dy);
    if (segLen <= 1e-4 || r <= 1e-4) throw new TubeScriptCompileError('Slot length and width must be > 0.');
    const nx = -dy / segLen; const ny = dx / segLen;
    const paBot = this.point(makeTsTuple([x1 - nx * r, y1 - ny * r]), true);
    const pbBot = this.point(makeTsTuple([x2 - nx * r, y2 - ny * r]), true);
    const pbTop = this.point(makeTsTuple([x2 + nx * r, y2 + ny * r]), true);
    const paTop = this.point(makeTsTuple([x1 + nx * r, y1 + ny * r]), true);
    return [
      this.line(paBot, pbBot), this.arc(makeTsTuple([x2, y2]), pbBot, pbTop),
      this.line(pbTop, paTop), this.arc(makeTsTuple([x1, y1]), paTop, paBot),
    ];
  }

  polygon(center: TsValue, sides: TsValue, acrossFlats: TsValue, radius: TsValue, angleDeg: TsValue): number[] {
    const n = requireInt(sides, 'sides');
    if (n < 3 || n > 64) throw new TubeScriptCompileError('Polygon sides must be in [3, 64].');
    const [cx, cy] = parsePt2(center);
    const ang0 = (parseQuantity(angleDeg, 'deg')[0] * Math.PI) / 180.0;
    let circumR: number;
    if (acrossFlats !== null) circumR = (0.5 * parseQuantity(acrossFlats, 'mm')[0]) / Math.cos(Math.PI / n);
    else if (radius !== null) circumR = parseQuantity(radius, 'mm')[0];
    else throw new TubeScriptCompileError('sk.polygon requires across_flats=... or radius=...');
    const pts: number[] = [];
    for (let i = 0; i < n; i++) {
      const th = ang0 + (2.0 * Math.PI * i) / n;
      pts.push(this.point(makeTsTuple([cx + circumR * Math.cos(th), cy + circumR * Math.sin(th)]), true));
    }
    return pts.map((p, idx) => this.line(p, pts[(idx + 1) % n]!));
  }

  closedPolyline(vertices: TsValue): number[] {
    const seq = asSequence(vertices, 'closed_polyline vertices');
    if (seq.length < 3) throw new TubeScriptCompileError('closed_polyline requires >= 3 vertices.');
    const pts = seq.map((v) => this.point(v, true));
    return pts.map((p, idx) => this.line(p, pts[(idx + 1) % pts.length]!));
  }

  openPolyline(vertices: TsValue): number[] {
    const seq = asSequence(vertices, 'open_polyline vertices');
    if (seq.length < 2) throw new TubeScriptCompileError('open_polyline requires >= 2 vertices.');
    const pts = seq.map((v) => this.point(v, true));
    const lines: number[] = [];
    for (let i = 0; i < pts.length - 1; i++) lines.push(this.line(pts[i]!, pts[i + 1]!));
    return lines;
  }

  invokeWhitelisted(method: string, args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): TsValue {
    const pt0 = makeTsTuple([0, 0]);
    if (method === 'point') {
      const b = bindMethodArgs('point', [{ name: 'xy' }, { name: 'fixed', hasDefault: true, defaultVal: false }, { name: 'construction', hasDefault: true, defaultVal: false }], args, kwargs);
      return this.point(b.get('xy')!, pyTruthyValue(b.get('fixed')!), pyTruthyValue(b.get('construction')!));
    }
    if (method === 'line') {
      const b = bindMethodArgs('line', [{ name: 'p1' }, { name: 'p2' }, { name: 'construction', hasDefault: true, defaultVal: false }, { name: 'fix_endpoints', hasDefault: true, defaultVal: false }], args, kwargs);
      return this.line(b.get('p1')!, b.get('p2')!, pyTruthyValue(b.get('construction')!), pyTruthyValue(b.get('fix_endpoints')!));
    }
    if (method === 'circle') {
      const b = bindMethodArgs('circle', [{ name: 'center', hasDefault: true, defaultVal: pt0 }, { name: 'dia', hasDefault: true, defaultVal: null }, { name: 'radius', hasDefault: true, defaultVal: null }, { name: 'diameter', hasDefault: true, defaultVal: null }, { name: 'fixed_center', hasDefault: true, defaultVal: true }, { name: 'construction', hasDefault: true, defaultVal: false }], args, kwargs);
      return this.circle(b.get('center')!, b.get('dia')!, b.get('radius')!, b.get('diameter')!, pyTruthyValue(b.get('fixed_center')!), pyTruthyValue(b.get('construction')!));
    }
    if (method === 'arc') {
      const b = bindMethodArgs('arc', [{ name: 'center' }, { name: 'start' }, { name: 'end' }, { name: 'construction', hasDefault: true, defaultVal: false }, { name: 'fix_points', hasDefault: true, defaultVal: true }], args, kwargs);
      return this.arc(b.get('center')!, b.get('start')!, b.get('end')!, pyTruthyValue(b.get('construction')!), pyTruthyValue(b.get('fix_points')!));
    }
    if (method === 'constrain') {
      const b = bindMethodArgs('constrain', [{ name: 'kind' }, { name: 'e1' }, { name: 'e2', hasDefault: true, defaultVal: -1 }, { name: 'value', hasDefault: true, defaultVal: 0 }], args, kwargs);
      return this.constrain(requireStr(b.get('kind')!, 'kind'), requireInt(b.get('e1')!, 'e1'), requireInt(b.get('e2')!, 'e2'), b.get('value')!);
    }
    if (method === 'center_rect') {
      const b = bindMethodArgs('center_rect', [{ name: 'center', hasDefault: true, defaultVal: pt0 }, { name: 'w', hasDefault: true, defaultVal: null }, { name: 'h', hasDefault: true, defaultVal: null }, { name: 'fillet_r', hasDefault: true, defaultVal: 0 }, { name: 'mouse_hole_r', hasDefault: true, defaultVal: 0 }, { name: 'width', hasDefault: true, defaultVal: null }, { name: 'height', hasDefault: true, defaultVal: null }], args, kwargs);
      return this.centerRect(b.get('center')!, b.get('w')!, b.get('h')!, b.get('fillet_r')!, b.get('mouse_hole_r')!, b.get('width')!, b.get('height')!);
    }
    if (method === 'corner_rect') {
      const b = bindMethodArgs('corner_rect', [{ name: 'p_min' }, { name: 'p_max' }], args, kwargs);
      return this.cornerRect(b.get('p_min')!, b.get('p_max')!);
    }
    if (method === 'slot') {
      const b = bindMethodArgs('slot', [{ name: 'p1' }, { name: 'p2' }, { name: 'width' }], args, kwargs);
      return this.slot(b.get('p1')!, b.get('p2')!, b.get('width')!);
    }
    if (method === 'polygon') {
      const b = bindMethodArgs('polygon', [{ name: 'center', hasDefault: true, defaultVal: pt0 }, { name: 'sides', hasDefault: true, defaultVal: 6 }, { name: 'across_flats', hasDefault: true, defaultVal: null }, { name: 'radius', hasDefault: true, defaultVal: null }, { name: 'angle_deg', hasDefault: true, defaultVal: 0 }], args, kwargs);
      return this.polygon(b.get('center')!, b.get('sides')!, b.get('across_flats')!, b.get('radius')!, b.get('angle_deg')!);
    }
    if (method === 'closed_polyline') {
      return this.closedPolyline(bindMethodArgs('closed_polyline', [{ name: 'vertices' }], args, kwargs).get('vertices')!);
    }
    return this.openPolyline(bindMethodArgs('open_polyline', [{ name: 'vertices' }], args, kwargs).get('vertices')!);
  }

  toOpJson(): Record<string, unknown> {
    const op: Record<string, unknown> = {
      op: 'CreateSketchOp', sketchId: this.symbolicId, name: this.name,
      supportKind: this.supportKind, plane: this.planePv,
      referencePlaneId: this.refPlaneId, referencePlaneName: this.refPlaneName,
      hostFeatureId: -1, flipNormal: this.flipNormal,
      initialSnapshot: {
        points: this.points, lines: this.lines, circles: this.circles, arcs: this.arcs,
        constraints: this.constraints, dimensions: this.dimensions,
        nextEntityId: this.nextEnt, nextConstraintId: this.nextCon, nextDimensionId: this.nextDim,
      },
    };
    if (this.hostFaceHandle) op.hostFaceHandle = this.hostFaceHandle;
    return op;
  }
}
