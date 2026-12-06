// apps/web-lite/src/protocol/ParamExpressionEvaluator.ts
// Zero-eval Recursive-Descent Parametric Expression Evaluator matching C++ ParamExpression::evaluateInUnit 100%.

export type UnitDomain = 'mm' | 'deg';

export interface ExpressionEvalResult {
  readonly ok: boolean;
  readonly value: number;
  readonly preservedExpr: string;
  readonly error?: string;
}

interface TermVal {
  val: number;
  hasUnit: boolean;
}

const KPI = Math.PI;
const MAX_PAREN_DEPTH = 64;

class ExprParser {
  private pos = 0;
  private errorReason = '';

  constructor(
    private readonly src: string,
    private readonly domain: UnitDomain
  ) {}

  get lastError(): string {
    return this.errorReason || 'Invalid numeric expression.';
  }

  parseFull(): number | null {
    const res = this.parseAddSub(0);
    this.skipWs();
    if (!res) return null;
    if (this.pos !== this.src.length) {
      this.fail(`Unexpected token at '${this.src.slice(this.pos)}'`);
      return null;
    }
    if (!Number.isFinite(res.val)) {
      this.fail('Expression evaluated to non-finite value (NaN/Infinity).');
      return null;
    }
    return res.val;
  }

  private fail(msg: string): void {
    if (!this.errorReason) this.errorReason = msg;
  }

  private skipWs(): void {
    while (this.pos < this.src.length && /\s/.test(this.src[this.pos]!)) {
      this.pos++;
    }
  }

  private parseAddSub(depth: number): TermVal | null {
    if (depth > MAX_PAREN_DEPTH) {
      this.fail('Parenthesis nesting exceeds safety limit.');
      return null;
    }
    const lhs = this.parseMulDiv(depth);
    if (!lhs) return null;
    while (true) {
      this.skipWs();
      if (this.pos >= this.src.length) break;
      const ch = this.src[this.pos];
      if (ch !== '+' && ch !== '-') break;
      this.pos++;
      const rhs = this.parseMulDiv(depth);
      if (!rhs) return null;
      lhs.val = ch === '+' ? lhs.val + rhs.val : lhs.val - rhs.val;
      lhs.hasUnit = lhs.hasUnit || rhs.hasUnit;
    }
    return lhs;
  }

  private parseMulDiv(depth: number): TermVal | null {
    let lhs = this.parseUnary(depth, true);
    if (!lhs) return null;
    while (true) {
      this.skipWs();
      if (this.pos >= this.src.length) break;
      const ch = this.src[this.pos];
      if (ch !== '*' && ch !== '/') break;
      this.pos++;
      if (ch === '/') {
        const rhs = this.parseUnary(depth, false);
        if (!rhs) return null;
        if (rhs.hasUnit) {
          this.fail('Cannot divide by a dimensional unit in scalar field.');
          return null;
        }
        if (Math.abs(rhs.val) <= 1e-15) {
          this.fail('Division by zero.');
          return null;
        }
        lhs.val /= rhs.val;
        const suffixed = this.parseOptionalSuffix(lhs);
        if (!suffixed) return null;
        lhs = suffixed;
      } else {
        const rhs = this.parseUnary(depth, true);
        if (!rhs) return null;
        if (lhs.hasUnit && rhs.hasUnit) {
          this.fail('Cannot multiply two dimensional units in linear/angle field.');
          return null;
        }
        lhs.val *= rhs.val;
        lhs.hasUnit = lhs.hasUnit || rhs.hasUnit;
      }
    }
    return lhs;
  }

  private parseUnary(depth: number, allowSuffix: boolean): TermVal | null {
    if (depth > MAX_PAREN_DEPTH) {
      this.fail('Expression nesting exceeds safety limit.');
      return null;
    }
    this.skipWs();
    if (this.pos >= this.src.length) {
      this.fail('Unexpected end of expression.');
      return null;
    }
    const ch = this.src[this.pos];
    if (ch === '+') {
      this.pos++;
      return this.parseUnary(depth + 1, allowSuffix);
    }
    if (ch === '-') {
      this.pos++;
      const inner = this.parseUnary(depth + 1, allowSuffix);
      if (!inner) return null;
      inner.val = -inner.val;
      return inner;
    }
    return this.parsePrimary(depth, allowSuffix);
  }

  private parsePrimary(depth: number, allowSuffix: boolean): TermVal | null {
    this.skipWs();
    if (this.pos >= this.src.length) {
      this.fail('Expected number or sub-expression.');
      return null;
    }
    if (this.src[this.pos] === '(') {
      this.pos++;
      const inner = this.parseAddSub(depth + 1);
      this.skipWs();
      if (!inner || this.pos >= this.src.length || this.src[this.pos] !== ')') {
        this.fail('Mismatched parentheses.');
        return null;
      }
      this.pos++;
      return allowSuffix ? this.parseOptionalSuffix(inner) : inner;
    }

    if (/[a-zA-Z_]/.test(this.src[this.pos]!)) {
      const idStart = this.pos;
      while (this.pos < this.src.length && /[a-zA-Z0-9_]/.test(this.src[this.pos]!)) {
        this.pos++;
      }
      const ident = this.src.slice(idStart, this.pos);
      if (ident.toLowerCase() !== 'pi') {
        this.fail(`Unknown identifier '${ident}' (only 'pi' is allowed).`);
        return null;
      }
      const tv: TermVal = { val: KPI, hasUnit: false };
      return allowSuffix ? this.parseOptionalSuffix(tv) : tv;
    }

    const start = this.pos;
    let hasDigit = false;
    let dotCount = 0;
    while (this.pos < this.src.length) {
      const c = this.src[this.pos]!;
      if (c >= '0' && c <= '9') {
        hasDigit = true;
        this.pos++;
      } else if (c === '.') {
        dotCount++;
        if (dotCount > 1) {
          this.fail('Malformed decimal number.');
          return null;
        }
        this.pos++;
      } else {
        break;
      }
    }

    if (hasDigit && this.pos < this.src.length && (this.src[this.pos] === 'e' || this.src[this.pos] === 'E')) {
      const expPos = this.pos;
      this.pos++;
      if (this.pos < this.src.length && (this.src[this.pos] === '+' || this.src[this.pos] === '-')) {
        this.pos++;
      }
      let expDigits = 0;
      while (this.pos < this.src.length && this.src[this.pos]! >= '0' && this.src[this.pos]! <= '9') {
        this.pos++;
        expDigits++;
      }
      if (expDigits === 0) {
        this.pos = expPos;
      }
    }

    if (!hasDigit) {
      this.fail(`Expected numeric value near '${this.src.slice(this.pos)}'`);
      return null;
    }

    const raw = Number(this.src.slice(start, this.pos));
    if (!Number.isFinite(raw)) {
      this.fail('Numeric literal overflow.');
      return null;
    }
    const tv: TermVal = { val: raw, hasUnit: false };
    return allowSuffix ? this.parseOptionalSuffix(tv) : tv;
  }

  private parseOptionalSuffix(tv: TermVal): TermVal | null {
    this.skipWs();
    const uStart = this.pos;
    while (
      this.pos < this.src.length &&
      (/[a-zA-Z]/.test(this.src[this.pos]!) || this.src[this.pos] === '\u00B0' || this.src[this.pos] === '"')
    ) {
      this.pos++;
    }
    if (this.pos === uStart) return tv;
    if (tv.hasUnit) {
      this.fail('Duplicate unit suffix on term.');
      return null;
    }
    const unitToken = this.src.slice(uStart, this.pos);
    const scaled = this.applyUnitScale(tv.val, unitToken);
    if (scaled === null) return null;
    return { val: scaled, hasUnit: true };
  }

  private applyUnitScale(raw: number, unitToken: string): number | null {
    const u = unitToken.toLowerCase();
    if (this.domain === 'deg') {
      if (u === 'deg' || u === '\u00b0') return raw;
      if (u === 'rad') return raw * (180.0 / KPI);
      this.fail(`Unit '${unitToken}' is not valid for angle (deg/rad).`);
      return null;
    }
    if (u === 'mm') return raw;
    if (u === 'cm') return raw * 10.0;
    if (u === 'm') return raw * 1000.0;
    if (u === 'um') return raw * 0.001;
    if (u === 'in' || u === 'inch' || u === '"') return raw * 25.4;
    if (u === 'ft') return raw * 304.8;
    this.fail(`Unit '${unitToken}' is not valid for length (mm/cm/m/um/in/ft).`);
    return null;
  }
}

export function evaluateParamExpression(expr: string, domain: UnitDomain): ExpressionEvalResult {
  const trimmed = expr.trim();
  if (!trimmed) {
    return { ok: false, value: NaN, preservedExpr: '', error: 'Expression is empty.' };
  }
  const parser = new ExprParser(trimmed, domain);
  const val = parser.parseFull();
  if (val === null) {
    return { ok: false, value: NaN, preservedExpr: trimmed, error: parser.lastError };
  }
  return { ok: true, value: val, preservedExpr: trimmed };
}
