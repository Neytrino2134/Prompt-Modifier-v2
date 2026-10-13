import fs from 'node:fs';
import { functionsIn } from './code-audit.mjs';

export const read = file => fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
export const write = (file, source) => fs.writeFileSync(file, source.replace(/\n{4,}/g, '\n\n\n'));

export function registerSources(existing, additions, cmakeFiles = ['CMakeLists.txt']) {
  for (const file of cmakeFiles) {
    const source = read(file);
    const pattern = new RegExp(`^( *)(` + existing.replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + ') *$', 'gm');
    if (!pattern.test(source)) continue;
    pattern.lastIndex = 0;
    write(file, source.replace(pattern, (_, indent, name) =>
      [name, ...additions].map(item => indent + item).join('\n')));
  }
}

export function moveMethods(sourceFile, namespace, outputs, cmakeFiles) {
  let source = read(sourceFile);
  const prefix = source.slice(0, source.indexOf(`namespace ${namespace} {`));
  const functions = functionsIn(source);
  const moved = [];
  for (const [destination, names] of Object.entries(outputs)) {
    if (fs.existsSync(destination)) throw new Error(`Refusing to overwrite ${destination}`);
    const selected = names.map(name => {
      const matches = functions.filter(fn => fn.name === name);
      if (matches.length !== 1) throw new Error(`${sourceFile}: expected one ${name}, got ${matches.length}`);
      return matches[0];
    });
    write(destination, `${prefix}namespace ${namespace} {\n\n` +
      selected.map(fn => source.slice(fn.start, fn.end)).join('\n\n') + `\n\n} // namespace ${namespace}\n`);
    moved.push(...selected);
  }
  for (const fn of moved.sort((a, b) => b.start - a.start))
    source = source.slice(0, fn.start) + source.slice(fn.end);
  write(sourceFile, source);
  registerSources(sourceFile, Object.keys(outputs), cmakeFiles);
  console.log(`${sourceFile}: moved ${moved.length} methods into ${Object.keys(outputs).length} modules`);
}
