import fs from 'node:fs';
import crypto from 'node:crypto';
import {execFileSync} from 'node:child_process';
import {audit,functionsIn} from './code-audit.mjs';

const baseline=process.argv[2]??'b0fed5c';
const before=JSON.parse(fs.readFileSync('docs/refactoring/CPP_CODE_AUDIT_2026-10-14.json','utf8'));
const after=audit(process.cwd());
fs.writeFileSync('docs/refactoring/CPP_CODE_AUDIT_AFTER_2026-10-14.json',JSON.stringify(after,null,2)+'\n');

// Preserve literal bytes; ignore comments/formatting and merge adjacent C++ strings.
function tokens(source) {
 const pattern=/R"([^\s()\\]{0,16})\([\s\S]*?\)\1"|"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\])*'|\/\*[\s\S]*?\*\/|\/\/[^\n]*|[A-Za-z_]\w*|\d+(?:\.\d+)?[A-Za-z_]*|[^\s]/g;
 const result=[];
 for(const match of source.matchAll(pattern)) {
  const token=match[0];if(token.startsWith('//')||token.startsWith('/*'))continue;
  if(token.startsWith('"')&&result.at(-1)?.startsWith('"'))result[result.length-1]=result.at(-1).slice(0,-1)+token.slice(1);
  else result.push(token);
 }
 return result;
}
const hash=source=>crypto.createHash('sha256').update(tokens(source).join('\n')).digest('hex');
function definitions(file,source) {
 return functionsIn(source).map(fn=>({file,name:fn.name,line:fn.line,hash:hash(source.slice(fn.body,fn.end))}));
}
const currentSources=new Map(after.files.map(file=>[file.path,fs.readFileSync(file.path,'utf8').replace(/\r\n/g,'\n')]));
const currentDefinitions=[...currentSources].flatMap(([file,source])=>definitions(file,source));
const changedFiles=new Set(execFileSync('git',['diff','--name-only',baseline],{encoding:'utf8'}).trim().split('\n'));
const baselineDefinitions=[];const oldSources=[];
for(const file of before.files) {
 const source=changedFiles.has(file.path)?execFileSync('git',['show',`${baseline}:${file.path}`],{encoding:'utf8',maxBuffer:8*1024*1024}):currentSources.get(file.path);
 oldSources.push(source);baselineDefinitions.push(...definitions(file.path,source));
}
const exact=new Map();const byName=new Map();
for(const fn of currentDefinitions) {
 const key=fn.name+'|'+fn.hash;const list=exact.get(key)??[];list.push(fn);exact.set(key,list);
 const names=byName.get(fn.name)??[];names.push(fn);byName.set(fn.name,names);
}
const transfers=[];const changed=[];const missing=[];
for(const fn of baselineDefinitions) {
 const matches=exact.get(fn.name+'|'+fn.hash);
 if(matches?.length) {const match=matches.shift();transfers.push({name:fn.name,from:fn.file,to:match.file,bodyEquivalent:true});}
 else if(byName.has(fn.name))changed.push({name:fn.name,from:fn.file,to:byName.get(fn.name).map(item=>item.file)});
 else missing.push(fn);
}
function diagnostics(source) {
 const list=tokens(source);const result=[];
 for(let i=0;i<list.length-1;++i) {
  if(!['check','fail','assert'].includes(list[i])||list[i+1]!=='(')continue;
  let depth=1;
  for(let j=i+2;j<list.length&&depth;++j) {
   if(list[j]==='(')++depth;if(list[j]===')')--depth;
   if(list[j].startsWith('"'))result.push(list[j]);
  }
 }
 return result;
}
const oldDiagnostics=new Set(oldSources.flatMap(diagnostics));
const newDiagnostics=new Set([...currentSources.values()].flatMap(diagnostics));
const lostDiagnostics=[...oldDiagnostics].filter(item=>!newDiagnostics.has(item));
const report={schema:1,baseline,coverage:'Qualified methods and paint/test functions; lexical token equivalence is not semantic proof',
 before:before.totals,after:after.totals,
 originalDefinitions:baselineDefinitions.length,equivalentBodies:transfers.length,
 movedEquivalentBodies:transfers.filter(fn=>fn.from!==fn.to).length,
 changedBodies:changed.length,missingDefinitions:missing,
 diagnostics:{originalUniqueStringArguments:oldDiagnostics.size,retained:oldDiagnostics.size-lostDiagnostics.length,lost:lostDiagnostics},
 transfers:transfers.filter(fn=>fn.from!==fn.to),changed};
fs.writeFileSync('docs/refactoring/CPP_TRANSFER_REPORT_2026-10-14.json',JSON.stringify(report,null,2)+'\n');
console.log(JSON.stringify({...report,transfers:undefined,changed:undefined},null,2));
if(missing.length||lostDiagnostics.length)process.exitCode=1;
