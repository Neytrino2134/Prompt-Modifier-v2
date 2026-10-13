import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { execFileSync } from 'node:child_process';

export function maskCpp(source) {
  const blank = value => value.replace(/[^\n]/g, ' ');
  return source.replace(/R"([^\s()\\]{0,16})\([\s\S]*?\)\1"/g, blank)
    .replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*|"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\])*'/g, blank);
}

export function functionsIn(source) {
  const masked = maskCpp(source);
  const pattern = /^[ \t]*(?:[\w:<>,~*& \t]+[ \t*&]+)?((?:\w+::)+~?\w+|(?:paint|test)\w+)\s*\(/gm;
  const functions = [];
  for (const match of masked.matchAll(pattern)) {
    let cursor = match.index + match[0].length;
    let depth = 1;
    for (; cursor < masked.length && depth; ++cursor) {
      if (masked[cursor] === '(') ++depth;
      if (masked[cursor] === ')') --depth;
    }
    const body = masked.indexOf('{', cursor);
    const declaration = masked.indexOf(';', cursor);
    if (body < 0 || (declaration >= 0 && declaration < body)) continue;
    depth = 1;cursor = body + 1;
    for (; cursor < masked.length && depth; ++cursor) {
      if (masked[cursor] === '{') ++depth;
      if (masked[cursor] === '}') --depth;
    }
    if (depth) throw new Error(`Unbalanced C++ function ${match[1]}`);
    const end = cursor;
    const start = match.index;
    const line = source.slice(0, start).split('\n').length;
    const endLine = source.slice(0, end).split('\n').length;
    functions.push({ name: match[1], start, body, end, line, endLine,
      lines: endLine - line + 1,
      sha256: crypto.createHash('sha256').update(source.slice(body, end)).digest('hex') });
  }
  return functions;
}

function walk(directory) {
  return fs.readdirSync(directory, { withFileTypes: true }).flatMap(entry => {
    const file = path.join(directory, entry.name);
    return entry.isDirectory() ? walk(file) : /\.(cpp|h|hpp)$/.test(entry.name) ? [file] : [];
  });
}

export function audit(root) {
  const files = ['src', 'tests'].flatMap(directory => walk(path.join(root, directory))).map(file => {
    const source = fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
    const lines = source.split('\n');
    return { path: path.relative(root, file).replaceAll('\\', '/'), lines: lines.length,
      bytes: Buffer.byteLength(source), denseLines: lines.filter(line => line.length > 160).length,
      maxLineLength: Math.max(...lines.map(line => line.length)),
      functions: functionsIn(source).map(({ start, body, end, ...item }) => item) };
  });
  files.sort((a, b) => b.lines - a.lines || a.path.localeCompare(b.path));
  return { schema: 1, parser: 'Lexical function inventory; not an AST or formal complexity analysis',
    baseline: execFileSync('git', ['rev-parse', 'HEAD'], { cwd: root, encoding: 'utf8' }).trim(),
    totals: { files: files.length, lines: files.reduce((total, file) => total + file.lines, 0),
      functions: files.reduce((total, file) => total + file.functions.length, 0) }, files };
}

if (process.argv[1] && path.resolve(process.argv[1]) === path.resolve(import.meta.filename)) {
  const root = process.cwd();
  const output = process.argv[2];
  const result = audit(root);
  if (output) fs.writeFileSync(output, JSON.stringify(result, null, 2) + '\n');
  console.log(JSON.stringify({ totals: result.totals,
    largest: result.files.slice(0, 20).map(({ path, lines, denseLines }) => ({ path, lines, denseLines })),
    longestFunctions: result.files.flatMap(file => file.functions.map(fn => ({ file: file.path, ...fn })))
      .sort((a, b) => b.lines - a.lines).slice(0, 20) }, null, 2));
}
