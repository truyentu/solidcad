// apps/web-lite/src/copilot/TubeScriptAst.ts
// Strict Whitelisted AST Node Type Definitions for TubeScript DSL (<= 450 lines).

export type AstBinOp = '+' | '-' | '*' | '/' | '//' | '%' | '**';
export type AstCmpOp = '==' | '!=' | '<' | '<=' | '>' | '>=' | 'in' | 'not in';

export interface AstComprehension {
  readonly target: AstExpr;
  readonly iter: AstExpr;
  readonly ifs: readonly AstExpr[];
}

export interface AstKeywordArg {
  readonly name: string;
  readonly value: AstExpr;
}

export interface AstSlice {
  readonly type: 'Slice';
  readonly lower: AstExpr | null;
  readonly upper: AstExpr | null;
  readonly step: AstExpr | null;
}

export type AstExpr =
  | { readonly type: 'Constant'; readonly value: number | string | boolean | null }
  | { readonly type: 'Name'; readonly id: string }
  | { readonly type: 'Tuple'; readonly elts: readonly AstExpr[] }
  | { readonly type: 'List'; readonly elts: readonly AstExpr[] }
  | { readonly type: 'Dict'; readonly entries: readonly { readonly key: AstExpr; readonly val: AstExpr }[] }
  | { readonly type: 'ListComp'; readonly elt: AstExpr; readonly generators: readonly AstComprehension[] }
  | { readonly type: 'UnaryOp'; readonly op: '+' | '-' | 'not'; readonly operand: AstExpr }
  | { readonly type: 'BinOp'; readonly op: AstBinOp; readonly left: AstExpr; readonly right: AstExpr }
  | { readonly type: 'BoolOp'; readonly op: 'and' | 'or'; readonly values: readonly AstExpr[] }
  | { readonly type: 'IfExp'; readonly test: AstExpr; readonly body: AstExpr; readonly orelse: AstExpr }
  | { readonly type: 'Compare'; readonly left: AstExpr; readonly ops: readonly AstCmpOp[]; readonly comparators: readonly AstExpr[] }
  | { readonly type: 'Attribute'; readonly value: AstExpr; readonly attr: string }
  | { readonly type: 'Subscript'; readonly value: AstExpr; readonly index: AstExpr | AstSlice }
  | { readonly type: 'Call'; readonly func: AstExpr; readonly args: readonly AstExpr[]; readonly keywords: readonly AstKeywordArg[] };

export type AstStmt =
  | { readonly type: 'Pass' }
  | { readonly type: 'Expr'; readonly value: AstExpr }
  | { readonly type: 'Assign'; readonly targets: readonly AstExpr[]; readonly value: AstExpr }
  | { readonly type: 'AnnAssign'; readonly target: AstExpr; readonly value: AstExpr | null }
  | { readonly type: 'AugAssign'; readonly target: AstExpr; readonly op: AstBinOp; readonly value: AstExpr }
  | { readonly type: 'If'; readonly test: AstExpr; readonly body: readonly AstStmt[]; readonly orelse: readonly AstStmt[] }
  | { readonly type: 'For'; readonly target: AstExpr; readonly iter: AstExpr; readonly body: readonly AstStmt[] }
  | { readonly type: 'With'; readonly contextExpr: AstExpr; readonly asVar: string | null; readonly body: readonly AstStmt[] };
