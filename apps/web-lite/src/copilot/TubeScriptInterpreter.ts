// apps/web-lite/src/copilot/TubeScriptInterpreter.ts
// Zero-eval Bounded TubeScript AST Evaluator enforcing P1..P7 Python semantics & loop/seq/pow limits (<= 450 lines).

import type { AstBinOp, AstExpr, AstSlice, AstStmt } from './TubeScriptAst';
import {
  callTubeScriptBuiltin,
  computeSliceIndices,
  pyCompareOrder,
  pyDeepEquals,
  pyFloorDiv,
  pyIn,
  pyMod,
  requireNum,
  toIterableArray,
} from './TubeScriptBuiltins';
import {
  isCallableTarget,
  isTsDict,
  isTsTuple,
  makeTsDict,
  makeTsTuple,
  pyTruthyValue,
  type ObjectRefHandle,
  type TsCallableTarget,
  type TsValue,
} from './TubeScriptCodecs';
import {
  MAX_CUMULATIVE_LOOP_STEPS,
  MAX_LOOP_ITERS,
  MAX_POW_EXP,
  TubeScriptCompileError,
  TubeScriptSecurityError,
} from './TubeScriptLexer';
import { SKETCH_WHITELIST, type SketchBuilder } from './TubeScriptSketchDsl';

export { pyDeepEquals } from './TubeScriptBuiltins';

export interface IWorkspaceDslHost extends TsCallableTarget {
  readonly __tsKind: 'workspace';
  readonly ops: Record<string, unknown>[];
  readonly whitelistedMethods: ReadonlySet<string>;
  createSketchBuilderFromArgs(
    args: readonly TsValue[],
    kwargs: ReadonlyMap<string, TsValue>
  ): readonly [SketchBuilder, ObjectRefHandle];
}

export class TubeScriptInterpreter {
  private env = new Map<string, TsValue>();
  private totalLoopSteps = 0;

  constructor(private readonly ws: IWorkspaceDslHost) {
    this.env.set('ws', ws);
    this.env.set('pi', Math.PI);
  }

  executeModule(stmts: readonly AstStmt[]): void {
    for (const st of stmts) this.execStmt(st);
  }

  private bumpLoopStep(): void {
    if (++this.totalLoopSteps > MAX_CUMULATIVE_LOOP_STEPS) {
      throw new TubeScriptSecurityError('ERR_TUBESCRIPT_LOOP_LIMIT: Cumulative loop budget exceeded.');
    }
  }

  private execStmt(stmt: AstStmt): void {
    switch (stmt.type) {
      case 'Pass':
        return;
      case 'Expr':
        if (stmt.value.type === 'Constant' && typeof stmt.value.value === 'string') return;
        this.evalExpr(stmt.value);
        return;
      case 'Assign': {
        const val = this.evalExpr(stmt.value);
        for (const tgt of stmt.targets) this.assignTarget(tgt, val);
        return;
      }
      case 'AnnAssign':
        if (stmt.value !== null) this.assignTarget(stmt.target, this.evalExpr(stmt.value));
        return;
      case 'AugAssign': {
        if (stmt.target.type !== 'Name') throw new TubeScriptCompileError('Unsupported augmented assignment target.');
        const varId = stmt.target.id;
        if (varId === 'ws') throw new TubeScriptCompileError("Cannot overwrite reserved 'ws' handle.");
        if (!this.env.has(varId)) throw new TubeScriptCompileError(`Undefined variable '${varId}' in augmented assignment.`);
        this.env.set(varId, this.applyBinOp(stmt.op, this.env.get(varId)!, this.evalExpr(stmt.value)));
        return;
      }
      case 'If': {
        const branch = pyTruthyValue(this.evalExpr(stmt.test)) ? stmt.body : stmt.orelse;
        for (const s of branch) this.execStmt(s);
        return;
      }
      case 'For': {
        const items = toIterableArray(this.evalExpr(stmt.iter));
        if (items.length > MAX_LOOP_ITERS) {
          throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: Loop length ${items.length} exceeds ${MAX_LOOP_ITERS}.`);
        }
        for (const it of items) {
          this.bumpLoopStep();
          this.assignTarget(stmt.target, it);
          for (const s of stmt.body) this.execStmt(s);
        }
        return;
      }
      case 'With': {
        const ctx = stmt.contextExpr;
        if (ctx.type !== 'Call' || ctx.func.type !== 'Attribute' || ctx.func.attr !== 'sketch') {
          throw new TubeScriptCompileError("Only 'with ws.sketch(...) as sk:' is supported in with-blocks.");
        }
        if (this.evalExpr(ctx.func.value) !== this.ws) {
          throw new TubeScriptCompileError("'sketch(...)' must be invoked on 'ws'.");
        }
        const args = ctx.args.map((a) => this.evalExpr(a));
        const kwargs = new Map<string, TsValue>();
        for (const kw of ctx.keywords) kwargs.set(kw.name, this.evalExpr(kw.value));
        const [skBuilder, skHandle] = this.ws.createSketchBuilderFromArgs(args, kwargs);
        if (stmt.asVar) {
          if (stmt.asVar === 'ws') throw new TubeScriptCompileError("Cannot overwrite reserved 'ws' handle.");
          this.env.set(stmt.asVar, skBuilder);
        }
        for (const s of stmt.body) this.execStmt(s);
        this.ws.ops.push(skBuilder.toOpJson());
        // P5: Rebind 'sk' from SketchBuilder to ObjectRefHandle('sketch', sid)
        if (stmt.asVar) this.env.set(stmt.asVar, skHandle);
        return;
      }
    }
  }

  private assignTarget(target: AstExpr, val: TsValue): void {
    if (target.type === 'Name') {
      if (target.id === 'ws') throw new TubeScriptCompileError("Cannot overwrite reserved 'ws' handle.");
      this.env.set(target.id, val);
      return;
    }
    if (target.type === 'Tuple' || target.type === 'List') {
      const vals = toIterableArray(val);
      if (vals.length !== target.elts.length) throw new TubeScriptCompileError('Tuple unpacking length mismatch.');
      for (let i = 0; i < target.elts.length; i++) this.assignTarget(target.elts[i]!, vals[i]!);
      return;
    }
    throw new TubeScriptCompileError('Unsupported assignment target.');
  }

  private evalExpr(node: AstExpr): TsValue {
    switch (node.type) {
      case 'Constant': return node.value;
      case 'Name':
        if (this.env.has(node.id)) return this.env.get(node.id)!;
        throw new TubeScriptCompileError(`Undefined variable '${node.id}'.`);
      case 'Tuple': return makeTsTuple(node.elts.map((e) => this.evalExpr(e)));
      case 'List': return node.elts.map((e) => this.evalExpr(e));
      case 'Dict': {
        const m = new Map<string, TsValue>();
        for (const entry of node.entries) {
          const k = this.evalExpr(entry.key);
          if (typeof k === 'string') m.set(k, this.evalExpr(entry.val));
          else if (typeof k === 'number' && Number.isInteger(k)) m.set(String(k), this.evalExpr(entry.val));
          else throw new TubeScriptCompileError('Dict keys must be strings or integers.');
        }
        return makeTsDict(m);
      }
      case 'ListComp': return this.evalListComp(node);
      case 'UnaryOp': {
        const v = this.evalExpr(node.operand);
        if (node.op === 'not') return !pyTruthyValue(v);
        if (typeof v !== 'number') throw new TubeScriptCompileError(`ERR_TUBESCRIPT_UNARY: Unary '${node.op}' requires number.`);
        return node.op === '+' ? +v : -v;
      }
      case 'BinOp': return this.applyBinOp(node.op, this.evalExpr(node.left), this.evalExpr(node.right));
      case 'IfExp': return pyTruthyValue(this.evalExpr(node.test)) ? this.evalExpr(node.body) : this.evalExpr(node.orelse);
      case 'BoolOp': {
        if (node.op === 'and') {
          let res: TsValue = true;
          for (const v of node.values) { res = this.evalExpr(v); if (!pyTruthyValue(res)) return res; }
          return res;
        }
        let res: TsValue = false;
        for (const v of node.values) { res = this.evalExpr(v); if (pyTruthyValue(res)) return res; }
        return res;
      }
      case 'Compare': {
        let cur = this.evalExpr(node.left);
        for (let i = 0; i < node.ops.length; i++) {
          const nxt = this.evalExpr(node.comparators[i]!);
          const op = node.ops[i]!;
          const ok =
            op === '==' ? pyDeepEquals(cur, nxt) :
            op === '!=' ? !pyDeepEquals(cur, nxt) :
            op === '<' ? pyCompareOrder(cur, nxt) < 0 :
            op === '<=' ? pyCompareOrder(cur, nxt) <= 0 :
            op === '>' ? pyCompareOrder(cur, nxt) > 0 :
            op === '>=' ? pyCompareOrder(cur, nxt) >= 0 :
            op === 'in' ? pyIn(cur, nxt) : !pyIn(cur, nxt);
          if (!ok) return false;
          cur = nxt;
        }
        return true;
      }
      case 'Subscript': return this.evalSubscript(this.evalExpr(node.value), node.index);
      case 'Attribute': throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Direct attribute access '.${node.attr}' is disallowed.`);
      case 'Call': return this.evalCall(node);
    }
  }

  private evalSubscript(tgt: TsValue, idxNode: AstExpr | AstSlice): TsValue {
    if (idxNode.type === 'Slice') {
      const loV = idxNode.lower ? this.evalExpr(idxNode.lower) : null;
      const hiV = idxNode.upper ? this.evalExpr(idxNode.upper) : null;
      const stV = idxNode.step ? this.evalExpr(idxNode.step) : null;
      const lo = loV === null ? null : requireNum(loV, 'slice lower');
      const hi = hiV === null ? null : requireNum(hiV, 'slice upper');
      const st = stV === null ? null : requireNum(stV, 'slice step');
      if (typeof tgt === 'string') {
        const [start, stop, step] = computeSliceIndices(tgt.length, lo, hi, st);
        let out = '';
        for (let k = start; step > 0 ? k < stop : k > stop; k += step) out += tgt[k]!;
        return out;
      }
      const items = Array.isArray(tgt) ? tgt : isTsTuple(tgt) ? tgt.items : null;
      if (!items) throw new TubeScriptCompileError('ERR_TUBESCRIPT_SUBSCRIPT: Object is not sliceable.');
      const [start, stop, step] = computeSliceIndices(items.length, lo, hi, st);
      const out: TsValue[] = [];
      for (let k = start; step > 0 ? k < stop : k > stop; k += step) out.push(items[k]!);
      return isTsTuple(tgt) ? makeTsTuple(out) : out;
    }

    const idx = this.evalExpr(idxNode);
    if (isTsDict(tgt)) {
      const kStr = typeof idx === 'string'
        ? idx
        : (typeof idx === 'number' && Number.isInteger(idx) ? String(idx) : null);
      if (kStr === null || !tgt.entries.has(kStr)) {
        throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SUBSCRIPT: KeyError '${String(idx)}'.`);
      }
      return tgt.entries.get(kStr)!;
    }
    if (typeof idx !== 'number') throw new TubeScriptCompileError('ERR_TUBESCRIPT_SUBSCRIPT: Index must be integer.');
    const i0 = Math.trunc(idx);
    if (typeof tgt === 'string') {
      const p = i0 < 0 ? tgt.length + i0 : i0;
      if (p < 0 || p >= tgt.length) throw new TubeScriptCompileError('ERR_TUBESCRIPT_SUBSCRIPT: String index out of range.');
      return tgt[p]!;
    }
    const items = Array.isArray(tgt) ? tgt : isTsTuple(tgt) ? tgt.items : null;
    if (!items) throw new TubeScriptCompileError('ERR_TUBESCRIPT_SUBSCRIPT: Object is not subscriptable.');
    const p = i0 < 0 ? items.length + i0 : i0;
    if (p < 0 || p >= items.length) throw new TubeScriptCompileError('ERR_TUBESCRIPT_SUBSCRIPT: Sequence index out of range.');
    return items[p]!;
  }

  private applyBinOp(op: AstBinOp, a: TsValue, b: TsValue): TsValue {
    if (op === '+') {
      if (typeof a === 'number' && typeof b === 'number') return a + b;
      if (typeof a === 'string' && typeof b === 'string') return a + b;
      if (Array.isArray(a) && Array.isArray(b)) {
        if (a.length + b.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError('ERR_TUBESCRIPT_SEQ_LIMIT: List concat limit.');
        return [...a, ...b];
      }
      if (isTsTuple(a) && isTsTuple(b)) {
        if (a.items.length + b.items.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError('ERR_TUBESCRIPT_SEQ_LIMIT: Tuple concat limit.');
        return makeTsTuple([...a.items, ...b.items]);
      }
      throw new TubeScriptCompileError('ERR_TUBESCRIPT_ARITH: Incompatible operand types for +.');
    }
    if (op === '*') {
      if (typeof a === 'number' && typeof b === 'number') return a * b;
      const isSeqA = typeof a === 'string' || Array.isArray(a) || isTsTuple(a);
      const isSeqB = typeof b === 'string' || Array.isArray(b) || isTsTuple(b);
      if (isSeqA && typeof b === 'number' && Number.isInteger(b)) return this.repeatSeq(a, b);
      if (isSeqB && typeof a === 'number' && Number.isInteger(a)) return this.repeatSeq(b, a);
      throw new TubeScriptCompileError('ERR_TUBESCRIPT_ARITH: Incompatible operand types for *.');
    }
    if (typeof a !== 'number' || typeof b !== 'number') {
      throw new TubeScriptCompileError(`ERR_TUBESCRIPT_ARITH: Operator '${op}' requires numeric operands.`);
    }
    if (op === '-') return a - b;
    if (op === '/') { if (b === 0) throw new TubeScriptCompileError('ERR_TUBESCRIPT_ARITH: division by zero.'); return a / b; }
    if (op === '//') return pyFloorDiv(a, b);
    if (op === '%') return pyMod(a, b);
    if (Math.abs(b) > MAX_POW_EXP) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_POW_LIMIT: Exponent magnitude exceeds ${MAX_POW_EXP}.`);
    const res = Math.pow(a, b);
    if (!Number.isFinite(res)) throw new TubeScriptCompileError('ERR_TUBESCRIPT_ARITH: Power overflow.');
    return res;
  }

  private repeatSeq(seq: TsValue, count: number): TsValue {
    const n = Math.max(0, Math.trunc(count));
    const len = typeof seq === 'string' ? seq.length : Array.isArray(seq) ? seq.length : isTsTuple(seq) ? seq.items.length : 0;
    if (n > MAX_LOOP_ITERS || len * n > MAX_LOOP_ITERS) {
      throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SEQ_LIMIT: Sequence repetition exceeds ${MAX_LOOP_ITERS}.`);
    }
    if (typeof seq === 'string') return seq.repeat(n);
    const items = Array.isArray(seq) ? seq : (seq as { items: readonly TsValue[] }).items;
    if (items.length === 0 || n === 0) return isTsTuple(seq) ? makeTsTuple([]) : [];
    const out: TsValue[] = [];
    for (let i = 0; i < n; i++) out.push(...items);
    return isTsTuple(seq) ? makeTsTuple(out) : out;
  }

  private evalListComp(node: Extract<AstExpr, { type: 'ListComp' }>): TsValue[] {
    const savedEnv = new Map(this.env);
    const results: TsValue[] = [];
    const runGen = (idx: number): void => {
      if (idx >= node.generators.length) {
        if (results.length >= MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: ListComp exceeds ${MAX_LOOP_ITERS} items.`);
        results.push(this.evalExpr(node.elt));
        return;
      }
      const comp = node.generators[idx]!;
      const iter = toIterableArray(this.evalExpr(comp.iter));
      if (iter.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: ListComp generator exceeds ${MAX_LOOP_ITERS}.`);
      for (const item of iter) {
        this.bumpLoopStep();
        this.assignTarget(comp.target, item);
        if (comp.ifs.every((cond) => pyTruthyValue(this.evalExpr(cond)))) runGen(idx + 1);
      }
    };
    try { runGen(0); } finally { this.env = savedEnv; }
    return results;
  }

  private evalCall(node: Extract<AstExpr, { type: 'Call' }>): TsValue {
    const args = node.args.map((a) => this.evalExpr(a));
    const kwargs = new Map<string, TsValue>();
    for (const kw of node.keywords) kwargs.set(kw.name, this.evalExpr(kw.value));

    if (node.func.type === 'Name') return callTubeScriptBuiltin(node.func.id, args, kwargs);
    if (node.func.type === 'Attribute') {
      const receiver = this.evalExpr(node.func.value);
      const attr = node.func.attr;
      if (Array.isArray(receiver) && (attr === 'append' || attr === 'extend')) {
        if (args.length !== 1 || kwargs.size > 0) throw new TubeScriptCompileError(`ERR_TUBESCRIPT_CALL: list.${attr}() expects 1 positional argument.`);
        if (attr === 'append') {
          if (receiver.length + 1 > MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SEQ_LIMIT: list exceeds ${MAX_LOOP_ITERS}.`);
          receiver.push(args[0]!);
          return null;
        }
        const ext = toIterableArray(args[0]!);
        if (receiver.length + ext.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SEQ_LIMIT: list exceeds ${MAX_LOOP_ITERS}.`);
        receiver.push(...ext);
        return null;
      }
      if (isCallableTarget(receiver)) {
        if (receiver.__tsKind === 'sketch' && SKETCH_WHITELIST.has(attr)) return receiver.invokeWhitelisted(attr, args, kwargs);
        if (receiver.__tsKind === 'workspace' && this.ws.whitelistedMethods.has(attr)) return receiver.invokeWhitelisted(attr, args, kwargs);
      }
      throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Disallowed method '${attr}'.`);
    }
    throw new TubeScriptSecurityError('ERR_TUBESCRIPT_SECURITY: Disallowed dynamic call target.');
  }
}
