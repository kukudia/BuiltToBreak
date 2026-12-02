// Refreshes Finch connection geometry from the pinned Unity prefabs, without opening Unity.
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';

const [unity, mode] = process.argv.slice(2);
if (!unity || (mode && mode !== '--check')) {
  throw new Error('Usage: node Tools/Migration/export-design-connectors.mjs <Unity repository> [--check]');
}

const revision = 'a07efb538dd96963cad2bf084ca840326cdeeade';
const catalogPath = new URL('../../Config/DesignParts.json', import.meta.url);
const original = readFileSync(catalogPath, 'utf8');
const catalog = JSON.parse(original);
const axes = ([x, y, z], scale = 1) => [z * scale, x * scale, y * scale];
const field = (body, name, indent = '  ') => {
  const match = body.match(new RegExp(`^${indent}${name}: (.+)$`, 'm'));
  if (!match) throw new Error(`Missing ${name}`);
  return match[1].trim();
};
const fileId = (body, name) => field(body, name).match(/^\{fileID: (-?\d+)\}$/)[1];
const vector = (body, name, indent) => {
  const values = field(body, name, indent).slice(1, -1).split(',').map(axis => Number(axis.split(':')[1]));
  if (values.some(value => !Number.isFinite(value))) throw new Error(`Invalid ${name}`);
  return values;
};
const equals = (values, expected) => values.length === expected.length && values.every((value, i) => value === expected[i]);

for (const part of catalog.parts) {
  const read = path => execFileSync('git', ['-C', unity, 'show', `${revision}:${path}`], { encoding: 'utf8' });
  if (field(read(`${part.resourcePath}.meta`), 'guid', '') !== part.partId) throw new Error(part.resourcePath);
  const records = new Map([...read(part.resourcePath).matchAll(/^--- !u!(\d+) &(-?\d+)\r?\n([\s\S]*?)(?=^--- !u!|(?![\s\S]))/gm)]
    .map(([, kind, id, body]) => [id, { kind, body }]));
  const block = [...records.values()].find(record => record.kind === '114' && record.body.includes('  connectors:'));
  const collider = records.get(fileId(block.body, 'raycastCollider'));
  if (field(block.body, 'canSpawnConnector') !== '0' || collider.kind !== '65' ||
      field(collider.body, 'm_Enabled') !== '1' || field(collider.body, 'm_IsTrigger') !== '0' ||
      [...records.values()].some(record => record.kind === '1001')) {
    throw new Error(`Unsupported connection geometry in ${part.resourcePath}`);
  }

  const transforms = new Map([...records].filter(([, record]) => record.kind === '4'));
  const transformFor = gameObject => [...transforms].find(([, record]) => fileId(record.body, 'm_GameObject') === gameObject)[0];
  const root = transformFor(fileId(block.body, 'm_GameObject'));
  const offsetFromRoot = start => {
    const offset = [0, 0, 0];
    for (let id = start; ; id = fileId(transforms.get(id).body, 'm_Father')) {
      const { body } = transforms.get(id);
      // Fail on shapes outside the pinned catalog rather than flattening rotated or scaled geometry incorrectly.
      if (!equals(vector(body, 'm_LocalScale'), [1, 1, 1]) ||
          (id !== root && !equals(vector(body, 'm_LocalRotation'), [0, 0, 0, 1]))) {
        throw new Error(`Unsupported transform in ${part.resourcePath}`);
      }
      if (id === root) return offset;
      vector(body, 'm_LocalPosition').forEach((value, axis) => { offset[axis] += value; });
    }
  };
  const connectorOffset = offsetFromRoot(fileId(block.body, 'connectorParent'));
  const colliderOffset = offsetFromRoot(transformFor(fileId(collider.body, 'm_GameObject')));
  const add = (a, b) => a.map((value, i) => value + b[i]);
  const connectors = [...block.body.matchAll(/^  - name: .+\r?\n((?:^    .+\r?\n)+)/gm)]
    .flatMap(([, body]) => field(body, 'canConnect', '    ') === '1'
      ? [{ positionCm: axes(add(vector(body, 'localPos', '    '), connectorOffset), 100),
          normal: axes(vector(body, 'normal', '    ')) }]
      : []);
  if (connectors.length === 0) throw new Error(`No enabled connectors in ${part.resourcePath}`);
  part.connection = {
    probeCenterCm: axes(add(vector(collider.body, 'm_Center'), colliderOffset), 100),
    connectors,
  };
}

// Keep one connector per line so changes can be reviewed in Git.
const result = JSON.stringify(catalog, null, 2).replace(/\[\n\s+(-?[\d.]+),\n\s+(-?[\d.]+),\n\s+(-?[\d.]+)\n\s+\]/g, '[$1, $2, $3]')
  .replace(/\{\n\s+"positionCm": (\[[^\]]+\]),\n\s+"normal": (\[[^\]]+\])\n\s+\}/g, '{"positionCm": $1, "normal": $2}') + '\n';
if (mode === '--check') {
  if (result !== original.replaceAll('\r\n', '\n')) throw new Error('Connection catalog differs from pinned Unity prefabs');
} else {
  writeFileSync(catalogPath, result);
}
console.log(`Checked ${catalog.parts.length} part definitions at ${revision}`);
