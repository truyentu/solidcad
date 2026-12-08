// apps/web-lite/src/copilot/TubeScriptBuiltins.ts
// Python-Semantic Helpers (P1..P6), Slice Math & Whitelisted Math/Sequence Builtins (<= 450 lines).

import { MAX_LOOP_ITERS, TubeScriptCompileError, TubeScriptSecurityError } from './TubeScriptLexer';
import {
  isObjectRef,
  isTsDict,
  isTsTuple,
  makeTsTuple,
  pyTruthyValue,
  type TsTuple,
  type TsValue,
} from './TubeScriptCodecs';

export function pyFloorDiv(a: number, b: number): number {
  if (b === 0) throw new TubeScriptCompileError('ERR_TUBESCRIPT_ARITH: integer division or modulo by zero.');
  return Math.floor(a / b);
}

export function pyMod(a: number, b: number): number {
  if (b === 0) throw new TubeScriptCompileError('ERR_TUBESCRIPT_ARITH: integer division or modulo by zero.');
  return a - Math.floor(a / b) * b;
}

export function pyDeepEquals(a: TsValue, b: TsValue): boolean {
  if (a === b) return true;
  if (typeof a === 'number' && typeof b === 'number') return a === b;
  if (Array.isArray(a) && Array.isArray(b)) {
    return a.length === b.length && a.every((v, i) => pyDeepEquals(v, b[i]!));
  }
  if (isTsTuple(a) && isTsTuple(b)) {
    return a.items.length === b.items.length && a.items.every((v, i) => pyDeepEquals(v, b.items[i]!));
  }
  if (isTsDict(a) && isTsDict(b)) {
    if (a.entries.size !== b.entries.size) return false;
    for (const [k, v] of a.entries.entries()) {
      if (!b.entries.has(k) || !pyDeepEquals(v, b.entries.get(k)!)) return false;
    }
    return true;
  }
  if (isObjectRef(a) && isObjectRef(b)) return a.kind === b.kind && a.symbolicId === b.symbolicId;
  return false;
}

export function pyCompareOrder(a: TsValue, b: TsValue): number {
  if (typeof a === 'number' && typeof b === 'number') return a - b;
  if (typeof a === 'string' && typeof b === 'string') return a < b ? -1 : a > b ? 1 : 0;
  if (Array.isArray(a) && Array.isArray(b)) {
    const n = Math.min(a.length, b.length);
    for (let i = 0; i < n; i++) {
      const c = pyCompareOrder(a[i]!, b[i]!);
      if (c !== 0) return c;
    }
    return a.length - b.length;
  }
  if (isTsTuple(a) && isTsTuple(b)) {
    const n = Math.min(a.items.length, b.items.length);
    for (let i = 0; i < n; i++) {
      const c = pyCompareOrder(a.items[i]!, b.items[i]!);
      if (c !== 0) return c;
    }
    return a.items.length - b.items.length;
  }
  throw new TubeScriptCompileError('ERR_TUBESCRIPT_ARITH: Incompatible types for ordering comparison.');
}

export function pyIn(needle: TsValue, haystack: TsValue): boolean {
  if (typeof haystack === 'string') {
    if (typeof needle !== 'string') throw new TubeScriptCompileError("ERR_TUBESCRIPT_ARITH: 'in <string>' requires string.");
    return haystack.includes(needle);
  }
  if (isTsDict(haystack)) {
    const k = typeof needle === 'string' ? needle : (typeof needle === 'number' && Number.isInteger(needle) ? String(needle) : null);
    return k !== null && haystack.entries.has(k);
  }
  if (Array.isArray(haystack)) return haystack.some((x) => pyDeepEquals(needle, x));
  if (isTsTuple(haystack)) return haystack.items.some((x) => pyDeepEquals(needle, x));
  throw new TubeScriptCompileError("ERR_TUBESCRIPT_ARITH: Right operand of 'in' is not iterable.");
}

export function toIterableArray(v: TsValue): TsValue[] {
  if (Array.isArray(v)) return [...v];
  if (isTsTuple(v)) return [...v.items];
  if (typeof v === 'string') return Array.from(v);
  if (isTsDict(v)) return Array.from(v.entries.keys());
  throw new TubeScriptCompileError('ERR_TUBESCRIPT_RUNTIME: Value is not iterable.');
}

export function computeSliceIndices(
  len: number,
  lo: number | null,
  hi: number | null,
  st: number | null
): readonly [number, number, number] {
  const step = st === null ? 1 : Math.trunc(st);
  if (step === 0) throw new TubeScriptCompileError('ERR_TUBESCRIPT_SUBSCRIPT: Slice step cannot be zero.');
  let start = lo === null ? (step > 0 ? 0 : len - 1) : Math.trunc(lo);
  let stop = hi === null ? (step > 0 ? len : -len - 1) : Math.trunc(hi);
  if (start < 0) start += len;
  if (stop < 0 && hi !== null) stop += len;
  if (step > 0) {
    start = Math.max(0, Math.min(len, start));
    stop = Math.max(0, Math.min(len, stop));
  } else {
    if (start < 0) start = -1;
    if (start >= len) start = len - 1;
    if (hi === null) stop = -1;
    else {
      if (stop < -1) stop = -1;
      if (stop >= len) stop = len - 1;
    }
  }
  return [start, stop, step];
}

export function requireNum(v: TsValue, ctx: string): number {
  if (typeof v === 'number' && Number.isFinite(v)) return v;
  throw new TubeScriptCompileError(`ERR_TUBESCRIPT_MATH: ${ctx} expects finite number.`);
}

export function callTubeScriptBuiltin(
  name: string,
  args: readonly TsValue[],
  kwargs: ReadonlyMap<string, TsValue>
): TsValue {
  const num1 = () => {
    if (args.length !== 1) throw new TubeScriptCompileError(`ERR_TUBESCRIPT_CALL: ${name}() expects 1 argument.`);
    return requireNum(args[0]!, name);
  };
  switch (name) {
    case 'sin': return Math.sin(num1());
    case 'cos': return Math.cos(num1());
    case 'tan': return Math.tan(num1());
    case 'asin': return Math.asin(num1());
    case 'acos': return Math.acos(num1());
    case 'sqrt': return Math.sqrt(num1());
    case 'abs': return Math.abs(num1());
    case 'radians': return (num1() * Math.PI) / 180.0;
    case 'degrees': return (num1() * 180.0) / Math.PI;
    case 'atan2':
      if (args.length !== 2) throw new TubeScriptCompileError('ERR_TUBESCRIPT_CALL: atan2() expects 2 arguments.');
      return Math.atan2(requireNum(args[0]!, 'atan2'), requireNum(args[1]!, 'atan2'));
    case 'hypot':
      return Math.hypot(...args.map((a) => requireNum(a, 'hypot')));
    case 'round': {
      const x = requireNum(args[0]!, 'round');
      const nd = args.length >= 2
        ? Math.trunc(requireNum(args[1]!, 'round ndigits'))
        : kwargs.has('ndigits') ? Math.trunc(requireNum(kwargs.get('ndigits')!, 'ndigits')) : 0;
      const f = Math.pow(10, nd);
      return Math.round(x * f) / f;
    }
    case 'min':
    case 'max': {
      const first = args[0];
      const vals = args.length === 1 && first !== undefined && (Array.isArray(first) || isTsTuple(first))
        ? toIterableArray(first)
        : [...args];
      if (vals.length === 0) throw new TubeScriptCompileError(`ERR_TUBESCRIPT_CALL: ${name}() arg is empty.`);
      let best = vals[0]!;
      for (let i = 1; i < vals.length; i++) {
        const cmp = pyCompareOrder(vals[i]!, best);
        if ((name === 'min' && cmp < 0) || (name === 'max' && cmp > 0)) best = vals[i]!;
      }
      return best;
    }
    case 'int': {
      const v = args[0] ?? 0;
      if (typeof v === 'number') return Math.trunc(v);
      if (typeof v === 'boolean') return v ? 1 : 0;
      if (typeof v === 'string' && /^-?\d+$/.test(v.trim())) return parseInt(v.trim(), 10);
      throw new TubeScriptCompileError('ERR_TUBESCRIPT_CALL: invalid int() argument.');
    }
    case 'float': {
      const v = args[0] ?? 0;
      if (typeof v === 'number') return v;
      if (typeof v === 'boolean') return v ? 1.0 : 0.0;
      if (typeof v === 'string') { const n = Number(v.trim()); if (Number.isFinite(n)) return n; }
      throw new TubeScriptCompileError('ERR_TUBESCRIPT_CALL: invalid float() argument.');
    }
    case 'bool': return args.length === 0 ? false : pyTruthyValue(args[0]!);
    case 'len': {
      const v = args[0]!;
      if (typeof v === 'string' || Array.isArray(v)) return v.length;
      if (isTsTuple(v)) return v.items.length;
      if (isTsDict(v)) return v.entries.size;
      throw new TubeScriptCompileError('ERR_TUBESCRIPT_CALL: len() requires sequence or dict.');
    }
    case 'range': {
      if (args.length < 1 || args.length > 3) throw new TubeScriptCompileError('ERR_TUBESCRIPT_CALL: range() expects 1..3 args.');
      const start = args.length === 1 ? 0 : Math.trunc(requireNum(args[0]!, 'range'));
      const stop = Math.trunc(requireNum(args.length === 1 ? args[0]! : args[1]!, 'range'));
      const step = args.length === 3 ? Math.trunc(requireNum(args[2]!, 'range')) : 1;
      if (step === 0) throw new TubeScriptCompileError('ERR_TUBESCRIPT_CALL: range() arg 3 must not be zero.');
      const out: number[] = [];
      for (let k = start; step > 0 ? k < stop : k > stop; k += step) {
        if (out.length >= MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: range() exceeds ${MAX_LOOP_ITERS}.`);
        out.push(k);
      }
      return out;
    }
    case 'enumerate': {
      if (args.length < 1 || args.length > 2) throw new TubeScriptCompileError('ERR_TUBESCRIPT_CALL: enumerate() expects 1 or 2 args.');
      const seq = toIterableArray(args[0]!);
      if (seq.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: enumerate() exceeds ${MAX_LOOP_ITERS}.`);
      const start = args.length === 2 ? Math.trunc(requireNum(args[1]!, 'start')) : (kwargs.has('start') ? Math.trunc(requireNum(kwargs.get('start')!, 'start')) : 0);
      return seq.map((v, i) => makeTsTuple([start + i, v]));
    }
    case 'zip': {
      const seqs = args.map((a) => toIterableArray(a));
      if (seqs.some((s) => s.length > MAX_LOOP_ITERS)) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: zip() exceeds ${MAX_LOOP_ITERS}.`);
      if (seqs.length === 0) return [];
      const minLen = Math.min(...seqs.map((s) => s.length));
      const out: TsTuple[] = [];
      for (let i = 0; i < minLen; i++) out.push(makeTsTuple(seqs.map((s) => s[i]!)));
      return out;
    }
    case 'sum': {
      const seq = toIterableArray(args[0]!);
      let acc =
        args.length >= 2
          ? requireNum(args[1]!, 'sum start')
          : kwargs.has('start')
            ? requireNum(kwargs.get('start')!, 'sum start')
            : 0;
      for (const item of seq) acc += requireNum(item, 'sum');
      return acc;
    }
    case 'list': {
      const arr = args.length === 0 ? [] : toIterableArray(args[0]!);
      if (arr.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: list() exceeds ${MAX_LOOP_ITERS}.`);
      return arr;
    }
    case 'tuple': {
      const arr = args.length === 0 ? [] : toIterableArray(args[0]!);
      if (arr.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: tuple() exceeds ${MAX_LOOP_ITERS}.`);
      return makeTsTuple(arr);
    }
    case 'reversed': {
      const arr = toIterableArray(args[0]!).reverse();
      if (arr.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: reversed() exceeds ${MAX_LOOP_ITERS}.`);
      return arr;
    }
    case 'sorted': {
      const arr = toIterableArray(args[0]!);
      if (arr.length > MAX_LOOP_ITERS) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_LOOP_LIMIT: sorted() exceeds ${MAX_LOOP_ITERS}.`);
      const rev = kwargs.has('reverse') ? pyTruthyValue(kwargs.get('reverse')!) : false;
      arr.sort((a, b) => (rev ? -pyCompareOrder(a, b) : pyCompareOrder(a, b)));
      return arr;
    }
    default:
      throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Disallowed call '${name}'.`);
  }
}
