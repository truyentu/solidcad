// apps/web-lite/src/copilot/TubeScriptParser.ts
// Zero-eval Whitelist Recursive-Descent Parser for TubeScript AST (MAX_AST_NODES=4096, MAX_PARSE_DEPTH=64, <= 450 lines).

import type { AstBinOp, AstCmpOp, AstComprehension, AstExpr, AstKeywordArg, AstSlice, AstStmt } from './TubeScriptAst';
import {
  FORBIDDEN_ATTRS,
  MAX_AST_NODES,
  MAX_PARSE_DEPTH,
  tokenizeTubeScript,
  TubeScriptCompileError,
  TubeScriptSecurityError,
  type Token,
} from './TubeScriptLexer';

export type { AstBinOp, AstCmpOp, AstComprehension, AstExpr, AstKeywordArg, AstSlice, AstStmt };

const AUG_OP_MAP: Record<string, AstBinOp> = {
  '+=': '+', '-=': '-', '*=': '*', '/=': '/', '//=': '//', '%=': '%', '**=': '**',
};

class TubeScriptParserImpl {
  private pos = 0;
  private nodeCount = 0;

  constructor(private readonly tokens: readonly Token[]) {}

  private bump<T>(node: T): T {
    if (++this.nodeCount > MAX_AST_NODES) {
      throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_AST_LIMIT: Exceeded ${MAX_AST_NODES} AST nodes.`);
    }
    return node;
  }

  private guardDepth(depth: number): void {
    if (depth > MAX_PARSE_DEPTH) {
      throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_AST_LIMIT: Nesting depth exceeds ${MAX_PARSE_DEPTH}.`);
    }
  }

  private peek(offset = 0): Token {
    return this.tokens[Math.min(this.pos + offset, this.tokens.length - 1)]!;
  }

  private next(): Token {
    const tok = this.peek();
    if (this.pos < this.tokens.length - 1) this.pos++;
    return tok;
  }

  private matchOp(op: string): boolean {
    const t = this.peek();
    if (t.kind === 'OP' && t.value === op) { this.pos++; return true; }
    return false;
  }

  private matchKw(kw: string): boolean {
    const t = this.peek();
    if (t.kind === 'KEYWORD' && t.value === kw) { this.pos++; return true; }
    return false;
  }

  private expectOp(op: string): void {
    if (!this.matchOp(op)) {
      const t = this.peek();
      throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Expected '${op}' at line ${t.line}, got '${t.value || t.kind}'.`);
    }
  }

  private expectKind(kind: Token['kind']): Token {
    const t = this.peek();
    if (t.kind !== kind) {
      throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Expected ${kind} at line ${t.line}, got '${t.value || t.kind}'.`);
    }
    return this.next();
  }

  parseModule(): AstStmt[] {
    const body: AstStmt[] = [];
    while (this.peek().kind !== 'EOF') {
      if (this.peek().kind === 'NEWLINE') { this.next(); continue; }
      body.push(...this.parseStmt(0));
    }
    return body;
  }

  private parseSuite(depth: number): AstStmt[] {
    this.guardDepth(depth);
    this.expectOp(':');
    if (this.peek().kind !== 'NEWLINE') return this.parseSimpleStmts(depth + 1);
    this.next();
    while (this.peek().kind === 'NEWLINE') this.next();
    this.expectKind('INDENT');
    const stmts: AstStmt[] = [];
    while (this.peek().kind !== 'DEDENT' && this.peek().kind !== 'EOF') {
      if (this.peek().kind === 'NEWLINE') { this.next(); continue; }
      stmts.push(...this.parseStmt(depth + 1));
    }
    this.expectKind('DEDENT');
    return stmts;
  }

  private parseStmt(depth: number): AstStmt[] {
    this.guardDepth(depth);
    const t = this.peek();
    if (t.kind === 'KEYWORD') {
      if (t.value === 'if') return [this.parseIf(depth + 1)];
      if (t.value === 'for') return [this.parseFor(depth + 1)];
      if (t.value === 'with') return [this.parseWith(depth + 1)];
    }
    return this.parseSimpleStmts(depth + 1);
  }

  private parseIf(depth: number): AstStmt {
    this.matchKw('if') || this.matchKw('elif');
    const test = this.parseExpr(depth + 1);
    const body = this.parseSuite(depth + 1);
    let orelse: AstStmt[] = [];
    if (this.peek().kind === 'KEYWORD' && this.peek().value === 'elif') orelse = [this.parseIf(depth + 1)];
    else if (this.matchKw('else')) orelse = this.parseSuite(depth + 1);
    return this.bump<AstStmt>({ type: 'If', test, body, orelse });
  }

  private parseFor(depth: number): AstStmt {
    this.next();
    const target = this.parseTargetList(depth + 1);
    if (!this.matchKw('in')) {
      throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Expected 'in' in for-loop at line ${this.peek().line}.`);
    }
    const iter = this.parseExprOrTuple(depth + 1);
    const body = this.parseSuite(depth + 1);
    if (this.matchKw('else')) {
      throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: for-else is unsupported at line ${this.peek().line}.`);
    }
    return this.bump<AstStmt>({ type: 'For', target, iter, body });
  }

  private parseWith(depth: number): AstStmt {
    this.next();
    const contextExpr = this.parseExpr(depth + 1);
    const asVar = this.matchKw('as') ? this.expectKind('IDENT').value : null;
    if (this.peek().kind === 'OP' && this.peek().value === ',') {
      throw new TubeScriptCompileError("Only single 'with ws.sketch(...) as sk:' context is supported.");
    }
    return this.bump<AstStmt>({ type: 'With', contextExpr, asVar, body: this.parseSuite(depth + 1) });
  }

  private parseSimpleStmts(depth: number): AstStmt[] {
    const out: AstStmt[] = [];
    while (this.peek().kind !== 'NEWLINE' && this.peek().kind !== 'EOF') {
      out.push(this.parseOneSimpleStmt(depth + 1));
      if (!this.matchOp(';')) break;
    }
    if (this.peek().kind === 'NEWLINE') this.next();
    return out;
  }

  private parseOneSimpleStmt(depth: number): AstStmt {
    if (this.matchKw('pass')) return this.bump<AstStmt>({ type: 'Pass' });
    const first = this.parseExprOrTuple(depth + 1);
    const tok = this.peek();

    if (tok.kind === 'OP' && tok.value === ':') {
      this.next();
      this.parseExpr(depth + 1);
      const value = this.matchOp('=') ? this.parseExprOrTuple(depth + 1) : null;
      return this.bump<AstStmt>({ type: 'AnnAssign', target: first, value });
    }
    if (tok.kind === 'OP' && tok.value in AUG_OP_MAP) {
      this.next();
      return this.bump<AstStmt>({ type: 'AugAssign', target: first, op: AUG_OP_MAP[tok.value]!, value: this.parseExprOrTuple(depth + 1) });
    }
    if (this.matchOp('=')) {
      const targets: AstExpr[] = [first];
      let rhs = this.parseExprOrTuple(depth + 1);
      while (this.matchOp('=')) { targets.push(rhs); rhs = this.parseExprOrTuple(depth + 1); }
      return this.bump<AstStmt>({ type: 'Assign', targets, value: rhs });
    }
    return this.bump<AstStmt>({ type: 'Expr', value: first });
  }

  private parseTargetList(depth: number): AstExpr {
    const first = this.parseTargetAtom(depth + 1);
    if (!this.matchOp(',')) return first;
    const elts: AstExpr[] = [first];
    while (
      this.peek().kind === 'IDENT' ||
      (this.peek().kind === 'OP' && (this.peek().value === '(' || this.peek().value === '['))
    ) {
      elts.push(this.parseTargetAtom(depth + 1));
      if (!this.matchOp(',')) break;
    }
    return this.bump<AstExpr>({ type: 'Tuple', elts });
  }

  private parseTargetAtom(depth: number): AstExpr {
    if (this.matchOp('(')) { const inner = this.parseTargetList(depth + 1); this.expectOp(')'); return inner; }
    if (this.matchOp('[')) { const inner = this.parseTargetList(depth + 1); this.expectOp(']'); return inner; }
    return this.bump<AstExpr>({ type: 'Name', id: this.expectKind('IDENT').value });
  }

  private parseExprOrTuple(depth: number): AstExpr {
    const first = this.parseExpr(depth + 1);
    if (!this.matchOp(',')) return first;
    const elts: AstExpr[] = [first];
    const stopOps = new Set([':', '=', ';', ')', ']']);
    while (this.peek().kind !== 'NEWLINE' && this.peek().kind !== 'EOF' && !(this.peek().kind === 'OP' && stopOps.has(this.peek().value))) {
      elts.push(this.parseExpr(depth + 1));
      if (!this.matchOp(',')) break;
    }
    return this.bump<AstExpr>({ type: 'Tuple', elts });
  }

  private parseExpr(depth: number): AstExpr {
    this.guardDepth(depth);
    const body = this.parseOr(depth + 1);
    if (this.matchKw('if')) {
      const test = this.parseOr(depth + 1);
      if (!this.matchKw('else')) {
        throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Expected 'else' in conditional at line ${this.peek().line}.`);
      }
      return this.bump<AstExpr>({ type: 'IfExp', test, body, orelse: this.parseExpr(depth + 1) });
    }
    return body;
  }

  private parseOr(depth: number): AstExpr {
    const first = this.parseAnd(depth + 1);
    if (!(this.peek().kind === 'KEYWORD' && this.peek().value === 'or')) return first;
    const values: AstExpr[] = [first];
    while (this.matchKw('or')) values.push(this.parseAnd(depth + 1));
    return this.bump<AstExpr>({ type: 'BoolOp', op: 'or', values });
  }

  private parseAnd(depth: number): AstExpr {
    const first = this.parseNot(depth + 1);
    if (!(this.peek().kind === 'KEYWORD' && this.peek().value === 'and')) return first;
    const values: AstExpr[] = [first];
    while (this.matchKw('and')) values.push(this.parseNot(depth + 1));
    return this.bump<AstExpr>({ type: 'BoolOp', op: 'and', values });
  }

  private parseNot(depth: number): AstExpr {
    if (this.matchKw('not')) return this.bump<AstExpr>({ type: 'UnaryOp', op: 'not', operand: this.parseNot(depth + 1) });
    return this.parseCompare(depth + 1);
  }

  private parseCompare(depth: number): AstExpr {
    const left = this.parseAddSub(depth + 1);
    const ops: AstCmpOp[] = [];
    const comparators: AstExpr[] = [];
    const cmpSet = new Set(['==', '!=', '<', '<=', '>', '>=']);
    while (true) {
      const t = this.peek();
      if (t.kind === 'OP' && cmpSet.has(t.value)) {
        this.next();
        ops.push(t.value as AstCmpOp);
        comparators.push(this.parseAddSub(depth + 1));
      } else if (t.kind === 'KEYWORD' && t.value === 'in') {
        this.next();
        ops.push('in');
        comparators.push(this.parseAddSub(depth + 1));
      } else if (t.kind === 'KEYWORD' && t.value === 'not' && this.peek(1).kind === 'KEYWORD' && this.peek(1).value === 'in') {
        this.next();
        this.next();
        ops.push('not in');
        comparators.push(this.parseAddSub(depth + 1));
      } else break;
    }
    return ops.length === 0 ? left : this.bump<AstExpr>({ type: 'Compare', left, ops, comparators });
  }

  private parseAddSub(depth: number): AstExpr {
    let left = this.parseMulDiv(depth + 1);
    while (this.peek().kind === 'OP' && (this.peek().value === '+' || this.peek().value === '-')) {
      const op = this.next().value as '+' | '-';
      left = this.bump<AstExpr>({ type: 'BinOp', op, left, right: this.parseMulDiv(depth + 1) });
    }
    return left;
  }

  private parseMulDiv(depth: number): AstExpr {
    let left = this.parseUnary(depth + 1);
    const ops = new Set(['*', '/', '//', '%']);
    while (this.peek().kind === 'OP' && ops.has(this.peek().value)) {
      const op = this.next().value as '*' | '/' | '//' | '%';
      left = this.bump<AstExpr>({ type: 'BinOp', op, left, right: this.parseUnary(depth + 1) });
    }
    return left;
  }

  private parseUnary(depth: number): AstExpr {
    if (this.peek().kind === 'OP' && (this.peek().value === '+' || this.peek().value === '-')) {
      return this.bump<AstExpr>({ type: 'UnaryOp', op: this.next().value as '+' | '-', operand: this.parseUnary(depth + 1) });
    }
    return this.parsePower(depth + 1);
  }

  private parsePower(depth: number): AstExpr {
    const left = this.parsePostfix(depth + 1);
    return this.matchOp('**') ? this.bump<AstExpr>({ type: 'BinOp', op: '**', left, right: this.parseUnary(depth + 1) }) : left;
  }

  private parsePostfix(depth: number): AstExpr {
    let expr = this.parsePrimary(depth + 1);
    while (true) {
      if (this.matchOp('.')) {
        const tok = this.peek();
        if (tok.kind !== 'IDENT' && tok.kind !== 'KEYWORD') {
          throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Expected attribute name at line ${tok.line}.`);
        }
        this.next();
        if (tok.value.startsWith('_') || FORBIDDEN_ATTRS.has(tok.value)) {
          throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Private/dunder attribute '${tok.value}' is forbidden.`);
        }
        expr = this.bump<AstExpr>({ type: 'Attribute', value: expr, attr: tok.value });
      } else if (this.matchOp('(')) {
        const args: AstExpr[] = [];
        const keywords: AstKeywordArg[] = [];
        while (!(this.peek().kind === 'OP' && this.peek().value === ')')) {
          if (this.peek().kind === 'OP' && (this.peek().value === '*' || this.peek().value === '**')) {
            throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Starred call unpacking is forbidden at line ${this.peek().line}.`);
          }
          if (this.peek().kind === 'IDENT' && this.peek(1).kind === 'OP' && this.peek(1).value === '=') {
            const nameTok = this.next();
            const name = nameTok.value;
            this.next();
            if (keywords.some((k) => k.name === name)) {
              throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Duplicate keyword argument '${name}' at line ${nameTok.line}.`);
            }
            keywords.push({ name, value: this.parseExpr(depth + 1) });
          } else {
            if (keywords.length > 0) throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Positional arg follows keyword arg at line ${this.peek().line}.`);
            args.push(this.parseExpr(depth + 1));
          }
          if (!this.matchOp(',')) break;
        }
        this.expectOp(')');
        expr = this.bump<AstExpr>({ type: 'Call', func: expr, args, keywords });
      } else if (this.matchOp('[')) {
        const index = this.parseSubscriptItem(depth + 1);
        this.expectOp(']');
        expr = this.bump<AstExpr>({ type: 'Subscript', value: expr, index });
      } else break;
    }
    return expr;
  }

  private parseSubscriptItem(depth: number): AstExpr | AstSlice {
    const lower = !(this.peek().kind === 'OP' && this.peek().value === ':') ? this.parseExpr(depth + 1) : null;
    if (!this.matchOp(':')) return lower!;
    const upper = !(this.peek().kind === 'OP' && (this.peek().value === ':' || this.peek().value === ']')) ? this.parseExpr(depth + 1) : null;
    const step = this.matchOp(':') && !(this.peek().kind === 'OP' && this.peek().value === ']') ? this.parseExpr(depth + 1) : null;
    return this.bump<AstSlice>({ type: 'Slice', lower, upper, step });
  }

  private parsePrimary(depth: number): AstExpr {
    this.guardDepth(depth);
    const t = this.peek();
    if (t.kind === 'NUMBER') { this.next(); return this.bump<AstExpr>({ type: 'Constant', value: t.numVal! }); }
    if (t.kind === 'STRING') {
      let s = this.next().value;
      while (this.peek().kind === 'STRING') s += this.next().value;
      return this.bump<AstExpr>({ type: 'Constant', value: s });
    }
    if (t.kind === 'KEYWORD') {
      if (t.value === 'True') { this.next(); return this.bump<AstExpr>({ type: 'Constant', value: true }); }
      if (t.value === 'False') { this.next(); return this.bump<AstExpr>({ type: 'Constant', value: false }); }
      if (t.value === 'None') { this.next(); return this.bump<AstExpr>({ type: 'Constant', value: null }); }
    }
    if (t.kind === 'IDENT') { this.next(); return this.bump<AstExpr>({ type: 'Name', id: t.value }); }
    if (this.matchOp('(')) {
      if (this.matchOp(')')) return this.bump<AstExpr>({ type: 'Tuple', elts: [] });
      const first = this.parseExpr(depth + 1);
      if (this.peek().kind === 'KEYWORD' && this.peek().value === 'for') {
        throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: GeneratorExp is forbidden at line ${this.peek().line}.`);
      }
      if (!this.matchOp(',')) { this.expectOp(')'); return first; }
      const elts: AstExpr[] = [first];
      while (!(this.peek().kind === 'OP' && this.peek().value === ')')) {
        elts.push(this.parseExpr(depth + 1));
        if (!this.matchOp(',')) break;
      }
      this.expectOp(')');
      return this.bump<AstExpr>({ type: 'Tuple', elts });
    }
    if (this.matchOp('[')) return this.parseListOrComp(depth + 1);
    if (this.matchOp('{')) return this.parseDictLiteral(depth + 1);
    throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Unexpected token '${t.value || t.kind}' at line ${t.line}.`);
  }

  private parseListOrComp(depth: number): AstExpr {
    if (this.matchOp(']')) return this.bump<AstExpr>({ type: 'List', elts: [] });
    const first = this.parseExpr(depth + 1);
    if (this.peek().kind === 'KEYWORD' && this.peek().value === 'for') {
      const generators: AstComprehension[] = [];
      while (this.matchKw('for')) {
        const target = this.parseTargetList(depth + 1);
        if (!this.matchKw('in')) throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Expected 'in' in ListComp at line ${this.peek().line}.`);
        const iter = this.parseOr(depth + 1);
        const ifs: AstExpr[] = [];
        while (this.matchKw('if')) ifs.push(this.parseOr(depth + 1));
        generators.push({ target, iter, ifs });
      }
      this.expectOp(']');
      return this.bump<AstExpr>({ type: 'ListComp', elt: first, generators });
    }
    const elts: AstExpr[] = [first];
    while (this.matchOp(',')) {
      if (this.peek().kind === 'OP' && this.peek().value === ']') break;
      elts.push(this.parseExpr(depth + 1));
    }
    this.expectOp(']');
    return this.bump<AstExpr>({ type: 'List', elts });
  }

  private parseDictLiteral(depth: number): AstExpr {
    if (this.matchOp('}')) return this.bump<AstExpr>({ type: 'Dict', entries: [] });
    const entries: { key: AstExpr; val: AstExpr }[] = [];
    while (!(this.peek().kind === 'OP' && this.peek().value === '}')) {
      const key = this.parseExpr(depth + 1);
      if (!this.matchOp(':')) throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Set literal is forbidden at line ${this.peek().line}.`);
      const val = this.parseExpr(depth + 1);
      if (this.peek().kind === 'KEYWORD' && this.peek().value === 'for') {
        throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: DictComp is forbidden at line ${this.peek().line}.`);
      }
      entries.push({ key, val });
      if (!this.matchOp(',')) break;
    }
    this.expectOp('}');
    return this.bump<AstExpr>({ type: 'Dict', entries });
  }
}

export function parseTubeScriptAst(sourceCode: string): AstStmt[] {
  return new TubeScriptParserImpl(tokenizeTubeScript(sourceCode)).parseModule();
}
