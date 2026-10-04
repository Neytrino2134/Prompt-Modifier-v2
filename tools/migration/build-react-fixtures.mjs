import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import crypto from 'node:crypto';
import { stripTypeScriptTypes } from 'node:module';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const reference = path.join(root, 'prompt-modifier-0.2.9-electron-css-vite');
const types = fs.readFileSync(path.join(reference, 'types.ts'), 'utf8');
const utilities = fs.readFileSync(path.join(reference, 'utils/nodeUtils.ts'), 'utf8');
const enumSource = types.match(/export enum NodeType\s*\{[\s\S]*?\n\}/)?.[0];
if (!enumSource) throw new Error('NodeType declaration was not found');
// Execute the original pure utilities; no provider code, network, credentials or React runtime.
const source = enumSource.replace('export ', '') + '\n' +
    utilities.replace(/^import .* from ['"]\.\.\/types['"];\s*$/m, '').replace(/\bexport /g, '') +
    '\nglobalThis.contracts = Object.values(NodeType).map(type => { const node = {type, value: ""}; return {type, emptyValue: getEmptyValueForNodeType(node), duplicateEmptyValue: getDuplicatedValueForNodeType(node), minimumSize: getMinNodeSize(type), inputProxyHandles: getProxyHandles(node, true), outputProxyHandles: getProxyHandles(node, false)}; });';
const context = vm.createContext({});
vm.runInContext(stripTypeScriptTypes(source, { mode: 'transform' }), context, { timeout: 5000 });
const contracts = JSON.parse(JSON.stringify(context.contracts));
if (contracts.length !== 27) throw new Error(`Expected 27 node types, found ${contracts.length}`);
const hash = text => crypto.createHash('sha256').update(text).digest('hex');
const output = path.join(root, 'tests/fixtures/react');
fs.mkdirSync(output, { recursive: true });
fs.writeFileSync(path.join(output, 'node-contracts.json'), JSON.stringify({
    provenance: { typesSha256: hash(types), nodeUtilsSha256: hash(utilities), generator: 'node:module.stripTypeScriptTypes + original utilities; Node >= 24' }, contracts
}, null, 2) + '\n');
const nodes = contracts.map((contract, i) => ({
    id: `node-${i + 1}`, type: contract.type, position: {x: i * 100, y: -i * 50},
    title: `Эталон ${contract.type}`, value: contract.emptyValue,
    width: contract.minimumSize.minWidth, height: contract.minimumSize.minHeight,
    isPinned: i === 0, isCollapsed: i === 1, customPrompt: 'Юникод 😀',
    migrationUnknown: {nested: [null, false, {preserve: 'yes'}]}
}));
const state = {
    nodes, connections: [{id: 'edge-text', fromNodeId: 'node-1', toNodeId: 'node-3'},
        {id: 'edge-image', fromNodeId: 'node-2', toNodeId: 'node-12', fromHandleId: '', toHandleId: 'image'}],
    groups: [{id: 'group-1', title: 'Группа', position: {x: -30, y: -70}, width: 1000, height: 1200, nodeIds: ['node-1', 'node-2']}],
    viewTransform: {scale: 0.75, translate: {x: -123, y: 456}}, nodeIdCounter: 127,
    fullSizeImageCache: {'node-2': {'1': 'data:image/png;base64,fixture-original', '2': 'data:image/png;base64,fixture-second'}},
    futureState: {enabled: false}
};
const canvas = {type: 'prompt-modifier-canvas', appName: 'Prompt_modifier', version: 1,
    tabName: 'Все 27 типов', name: 'Все 27 типов', ...state, timestamp: '2026-10-01T00:00:00.000Z', futureRoot: {revision: 99}};
const project = {type: 'prompt-modifier-project', appName: 'Prompt_modifier', version: 1,
    activeTabId: 'tab-2', tabs: [{id: 'tab-1', name: 'Все типы', state}, {id: 'tab-2', name: 'Вторая вкладка', state: {...state, nodes: nodes.slice(0, 2), connections: []}},
        {id: 'tab-3', name: 'Заметка', futureTab: {preserve: true}, state: {...state, nodes: nodes.filter(n => n.type === 'NOTE'), connections: [], groups: []}}],
    settings: {language: 'ru', secondaryLanguage: 'en', isSnapToGrid: false, currentTheme: 'dark', connectionOpacity: 0.5, futureSetting: {a: null}},
    catalogs: {groups: [], library: [{id: 'prompt-1', type: 'PROMPT', name: 'Тест', parentId: null, content: 'hello'}], characters: [], scripts: [], sequences: []},
    futureProject: ['untouched']};
fs.writeFileSync(path.join(output, 'all-node-types.PMC'), JSON.stringify(canvas, null, 2) + '\n');
fs.writeFileSync(path.join(output, 'multi-tab.PMP'), JSON.stringify(project, null, 2) + '\n');
console.log('Generated source-derived contracts and synthetic PMC/PMP fixtures for 27 node types.');
