// apps/web-lite/src/copilot/TubeScriptLexer.ts
// Zero-eval Pythonic Indentation-Aware Lexer for TubeScript DSL (P4/P7, blocks f-strings & forbidden keywords, <= 450 lines).

export const MAX_AST_NODES = 4096;
export const MAX_PARSE_DEPTH = 64;
export const MAX_LOOP_ITERS = 256;
export const MAX_CUMULATIVE_LOOP_STEPS = 1024;
export const MAX_POW_EXP = 64;

export class TubeScriptCompileError extends Error {
  constructor(message: string) {
    super(message);
    this.name = 'TubeScriptCompileError';
  }
}

export class TubeScriptSecurityError extends TubeScriptCompileError {
  constructor(message: string) {
    super(message);
    this.name = 'TubeScriptSecurityError';
  }
}

export const FORBIDDEN_KEYWORDS = new Set<string>([
  'import', 'from', 'def', 'class', 'lambda', 'while',
  'try', 'except', 'finally', 'raise', 'global', 'nonlocal',
  'del', 'yield', 'async', 'await', 'assert', 'match',
  'break', 'continue', 'return', 'is',
]);

export const FORBIDDEN_BUILTINS = new Set<string>([
  'eval', 'exec', 'compile', '__import__', 'open', 'input',
  'getattr', 'setattr', 'delattr', 'globals', 'locals',
  'vars', 'dir', 'type', 'breakpoint',
]);

export const FORBIDDEN_ATTRS = new Set<string>([
  '__proto__', 'constructor', 'prototype', 'toString', 'valueOf', 'hasOwnProperty',
]);

export type TokenKind =
  | 'NUMBER' | 'STRING' | 'IDENT' | 'KEYWORD' | 'OP'
  | 'NEWLINE' | 'INDENT' | 'DEDENT' | 'EOF';

export interface Token {
  readonly kind: TokenKind;
  readonly value: string;
  readonly numVal?: number;
  readonly line: number;
  readonly col: number;
}

const ALLOWED_KEYWORDS = new Set<string>([
  'True', 'False', 'None', 'and', 'or', 'not', 'in',
  'if', 'elif', 'else', 'for', 'with', 'as', 'pass',
]);

const THREE_CHAR_OPS = new Set<string>(['//=', '**=']);
const TWO_CHAR_OPS = new Set<string>(['//', '**', '==', '!=', '<=', '>=', '+=', '-=', '*=', '/=', '%=']);
const ONE_CHAR_OPS = new Set<string>([
  '+', '-', '*', '/', '%', '=', '<', '>', '(', ')', '[', ']', '{', '}', ',', ':', '.', ';',
]);
const FORBIDDEN_OP_CHARS = new Set<string>(['&', '|', '^', '~', '@', '$', '`', '!']);

function isIdentStart(ch: string): boolean {
  const c = ch.charCodeAt(0);
  return (c >= 65 && c <= 90) || (c >= 97 && c <= 122) || c === 95;
}

function isIdentPart(ch: string): boolean {
  const c = ch.charCodeAt(0);
  return isIdentStart(ch) || (c >= 48 && c <= 57);
}

function isDigit(ch: string): boolean {
  const c = ch.charCodeAt(0);
  return c >= 48 && c <= 57;
}

function readStringLiteral(
  src: string,
  startPos: number,
  quote: string,
  rawMode: boolean,
  line: number,
  col: number
): { value: string; nextPos: number; nextLine: number; nextCol: number } {
  const triple = src.slice(startPos, startPos + 3) === quote + quote + quote;
  let i = startPos + (triple ? 3 : 1);
  let curLine = line;
  let curCol = col + (triple ? 3 : 1);
  let out = '';

  while (i < src.length) {
    if (triple && src.slice(i, i + 3) === quote + quote + quote) {
      return { value: out, nextPos: i + 3, nextLine: curLine, nextCol: curCol + 3 };
    }
    const ch = src[i]!;
    if (!triple && ch === quote) {
      return { value: out, nextPos: i + 1, nextLine: curLine, nextCol: curCol + 1 };
    }
    if (!triple && ch === '\n') {
      throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Unterminated string literal at line ${line}.`);
    }
    if (ch === '\\') {
      if (i + 1 >= src.length) {
        throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Unterminated escape at line ${curLine}.`);
      }
      const nxt = src[i + 1]!;
      if (rawMode) {
        out += ch + nxt;
        i += 2;
        if (nxt === '\n') {
          curLine++;
          curCol = 1;
        } else {
          curCol += 2;
        }
        continue;
      }
      if (nxt === '\n') {
        i += 2;
        curLine++;
        curCol = 1;
        continue;
      }
      if (nxt === 'n') { out += '\n'; i += 2; curCol += 2; continue; }
      if (nxt === 'r') { out += '\r'; i += 2; curCol += 2; continue; }
      if (nxt === 't') { out += '\t'; i += 2; curCol += 2; continue; }
      if (nxt === '\\' || nxt === '\'' || nxt === '"') { out += nxt; i += 2; curCol += 2; continue; }
      if (nxt === '0') { out += '\0'; i += 2; curCol += 2; continue; }
      if (nxt === 'x' && i + 3 < src.length) {
        const hex = src.slice(i + 2, i + 4);
        if (/^[0-9a-fA-F]{2}$/.test(hex)) {
          out += String.fromCharCode(parseInt(hex, 16));
          i += 4;
          curCol += 4;
          continue;
        }
      }
      if (nxt === 'u' && i + 5 < src.length) {
        const hex = src.slice(i + 2, i + 6);
        if (/^[0-9a-fA-F]{4}$/.test(hex)) {
          out += String.fromCharCode(parseInt(hex, 16));
          i += 6;
          curCol += 6;
          continue;
        }
      }
      out += '\\' + nxt;
      i += 2;
      curCol += 2;
      continue;
    }
    out += ch;
    i++;
    if (ch === '\n') {
      curLine++;
      curCol = 1;
    } else {
      curCol++;
    }
  }
  throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Unterminated string literal at line ${line}.`);
}

function readNumberLiteral(src: string, startPos: number, line: number): { raw: string; num: number; nextPos: number } {
  let i = startPos;
  let seenDot = false;
  let seenExp = false;

  if (src[i] === '.') {
    seenDot = true;
    i++;
  }
  while (i < src.length) {
    const ch = src[i]!;
    if (isDigit(ch) || ch === '_') {
      i++;
    } else if (ch === '.' && !seenDot && !seenExp) {
      seenDot = true;
      i++;
    } else if ((ch === 'e' || ch === 'E') && !seenExp) {
      seenExp = true;
      i++;
      if (i < src.length && (src[i] === '+' || src[i] === '-')) i++;
      if (i >= src.length || !isDigit(src[i]!)) {
        throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Invalid scientific notation at line ${line}.`);
      }
    } else {
      break;
    }
  }
  const raw = src.slice(startPos, i);
  const cleaned = raw.replace(/_/g, '');
  if (raw.includes('__') || raw.endsWith('_') || raw.startsWith('_')) {
    throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Malformed numeric literal '${raw}' at line ${line}.`);
  }
  const num = Number(cleaned);
  if (!Number.isFinite(num)) {
    throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Numeric overflow '${raw}' at line ${line}.`);
  }
  return { raw, num, nextPos: i };
}

export function tokenizeTubeScript(rawSource: string): Token[] {
  const src = rawSource.replace(/\r\n/g, '\n').replace(/\r/g, '\n');
  const tokens: Token[] = [];
  const indentStack: number[] = [0];
  let bracketDepth = 0;
  let atLineStart = true;
  let i = 0;
  let line = 1;
  let col = 1;

  while (i < src.length) {
    if (atLineStart && bracketDepth === 0) {
      let indent = 0;
      let j = i;
      while (j < src.length && (src[j] === ' ' || src[j] === '\t')) {
        indent += src[j] === '\t' ? 4 : 1;
        j++;
      }
      if (j >= src.length) {
        i = j;
        break;
      }
      if (src[j] === '\n') {
        i = j + 1;
        line++;
        col = 1;
        continue;
      }
      if (src[j] === '#') {
        while (j < src.length && src[j] !== '\n') j++;
        i = j < src.length ? j + 1 : j;
        line++;
        col = 1;
        continue;
      }
      col += j - i;
      i = j;
      atLineStart = false;

      const top = indentStack[indentStack.length - 1]!;
      if (indent > top) {
        indentStack.push(indent);
        tokens.push({ kind: 'INDENT', value: '', line, col });
      } else if (indent < top) {
        while (indentStack.length > 1 && indentStack[indentStack.length - 1]! > indent) {
          indentStack.pop();
          tokens.push({ kind: 'DEDENT', value: '', line, col });
        }
        if (indentStack[indentStack.length - 1] !== indent) {
          throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Inconsistent indentation at line ${line}.`);
        }
      }
    }

    const ch = src[i]!;
    if (ch === ' ' || ch === '\t') {
      i++;
      col++;
      continue;
    }
    if (ch === '#') {
      while (i < src.length && src[i] !== '\n') {
        i++;
        col++;
      }
      continue;
    }
    if (ch === '\\') {
      let k = i + 1;
      while (k < src.length && (src[k] === ' ' || src[k] === '\t')) k++;
      if (k < src.length && src[k] === '\n') {
        i = k + 1;
        line++;
        col = 1;
        continue;
      }
      throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Unexpected '\\' at line ${line}.`);
    }
    if (ch === '\n') {
      if (bracketDepth === 0) {
        if (tokens.length > 0 && tokens[tokens.length - 1]!.kind !== 'NEWLINE') {
          tokens.push({ kind: 'NEWLINE', value: '\n', line, col });
        }
        atLineStart = true;
      }
      i++;
      line++;
      col = 1;
      continue;
    }

    // String literals (including raw r"..." and blocking f-strings / byte strings)
    if (ch === '\'' || ch === '"') {
      const lit = readStringLiteral(src, i, ch, false, line, col);
      tokens.push({ kind: 'STRING', value: lit.value, line, col });
      i = lit.nextPos;
      line = lit.nextLine;
      col = lit.nextCol;
      continue;
    }

    if (isIdentStart(ch)) {
      const start = i;
      const startCol = col;
      while (i < src.length && isIdentPart(src[i]!)) {
        i++;
        col++;
      }
      const word = src.slice(start, i);

      // Check for string prefix immediately followed by quote (' or ")
      if (i < src.length && (src[i] === '\'' || src[i] === '"') && word.length <= 2) {
        const low = word.toLowerCase();
        if (low.includes('f')) {
          throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Forbidden f-string '${word}...' at line ${line}.`);
        }
        if (low === 'r' || low === 'u') {
          const lit = readStringLiteral(src, i, src[i]!, low === 'r', line, col);
          tokens.push({ kind: 'STRING', value: lit.value, line, col: startCol });
          i = lit.nextPos;
          line = lit.nextLine;
          col = lit.nextCol;
          continue;
        }
        if (low.includes('b')) {
          throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Byte string '${word}...' is forbidden at line ${line}.`);
        }
      }

      if (FORBIDDEN_KEYWORDS.has(word)) {
        throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Forbidden AST construct '${word}' at line ${line}.`);
      }
      if (word.startsWith('__') || FORBIDDEN_BUILTINS.has(word)) {
        throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Forbidden identifier '${word}' at line ${line}.`);
      }
      tokens.push({
        kind: ALLOWED_KEYWORDS.has(word) ? 'KEYWORD' : 'IDENT',
        value: word,
        line,
        col: startCol,
      });
      continue;
    }

    if (isDigit(ch) || (ch === '.' && i + 1 < src.length && isDigit(src[i + 1]!))) {
      const startCol = col;
      const numLit = readNumberLiteral(src, i, line);
      tokens.push({ kind: 'NUMBER', value: numLit.raw, numVal: numLit.num, line, col: startCol });
      col += numLit.nextPos - i;
      i = numLit.nextPos;
      continue;
    }

    const tri = src.slice(i, i + 3);
    if (THREE_CHAR_OPS.has(tri)) {
      tokens.push({ kind: 'OP', value: tri, line, col });
      i += 3;
      col += 3;
      continue;
    }
    const duo = src.slice(i, i + 2);
    if (duo === ':=' || duo === '<<' || duo === '>>') {
      throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Disallowed operator '${duo}' at line ${line}.`);
    }
    if (TWO_CHAR_OPS.has(duo)) {
      tokens.push({ kind: 'OP', value: duo, line, col });
      i += 2;
      col += 2;
      continue;
    }
    if (ONE_CHAR_OPS.has(ch)) {
      if (ch === '(' || ch === '[' || ch === '{') bracketDepth++;
      else if (ch === ')' || ch === ']' || ch === '}') {
        bracketDepth = Math.max(0, bracketDepth - 1);
      }
      tokens.push({ kind: 'OP', value: ch, line, col });
      i++;
      col++;
      continue;
    }
    if (FORBIDDEN_OP_CHARS.has(ch)) {
      throw new TubeScriptSecurityError(`ERR_TUBESCRIPT_SECURITY: Disallowed operator '${ch}' at line ${line}.`);
    }
    throw new TubeScriptCompileError(`ERR_TUBESCRIPT_SYNTAX: Unexpected character '${ch}' at line ${line}:${col}.`);
  }

  if (tokens.length > 0 && tokens[tokens.length - 1]!.kind !== 'NEWLINE') {
    tokens.push({ kind: 'NEWLINE', value: '\n', line, col });
  }
  while (indentStack.length > 1) {
    indentStack.pop();
    tokens.push({ kind: 'DEDENT', value: '', line, col });
  }
  tokens.push({ kind: 'EOF', value: '', line, col });
  return tokens;
}
