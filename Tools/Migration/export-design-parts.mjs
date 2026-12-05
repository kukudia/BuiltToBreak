// Refreshes Finch part definitions (connection geometry and power components) from the pinned Unity prefabs,
// without opening Unity.
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';

const [unity, mode] = process.argv.slice(2);
if (!unity || (mode && mode !== '--check')) {
  throw new Error('Usage: node Tools/Migration/export-design-parts.mjs <Unity repository> [--check]');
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
// Unity serializes floats as plain numbers; legacy fields keep their old names.
const number = (body, names) => {
  for (const name of names) {
    const match = body.match(new RegExp(`^  ${name}: (-?[\\d.eE+-]+)$`, 'm'));
    if (match) {
      const value = Number(match[1]);
      if (!Number.isFinite(value)) throw new Error(`Invalid ${name}`);
      return value;
    }
  }
  throw new Error(`Missing ${names[0]}`);
};
const powerScripts = new Map([
  ['40f363da8d12ff64fbb824114be4d4ac', 'generator'],
  ['9fe4526fdc8afc7479306c79f430fbcb', 'relay'],
  ['13e8de7fb0f2f044b81805122c216c9d', 'load'],
]);
// The base Thruster subclass picks how the six-direction budget sees the part.
const thrusterScripts = new Map([
  ['57334dc6d946f994f8225fbf6ee3a5f1', 'main'],
  ['2046c8acffab30e439727a99f017b258', 'hover'],
  ['f543cb2ac4c31aa4a8e8ba0cc0963046', 'universal'],
]);
const durabilityScript = 'f887aec31b46cb74db9436ab89ebf777';
const hoverScript = 'a80f9d58f40f8e8448632cacf5281bac';
const scriptGuid = body => field(body, 'm_Script').match(/guid: ([a-f0-9]+)/)[1];
const metersToCm = value => Math.round(value * 100);
const componentWithScript = (records, guid) => [...records.values()]
  .filter(record => record.kind === '114' && scriptGuid(record.body) === guid);

for (let partIndex = 0; partIndex < catalog.parts.length; partIndex++) {
  const part = catalog.parts[partIndex];
  const read = path => execFileSync('git', ['-C', unity, 'show', `${revision}:${path}`],
    { encoding: 'utf8', maxBuffer: 16 * 1024 * 1024 });
  if (field(read(`${part.resourcePath}.meta`), 'guid', '') !== part.partId) throw new Error(part.resourcePath);
  const records = new Map([...read(part.resourcePath).matchAll(/^--- !u!(\d+) &(-?\d+)\r?\n([\s\S]*?)(?=^--- !u!|(?![\s\S]))/gm)]
    .map(([, kind, id, body]) => [id, { kind, body }]));
  const block = [...records.values()].find(record => record.kind === '114' && record.body.includes('  connectors:'));
  const collider = records.get(fileId(block.body, 'raycastCollider'));
  if (part.role === 'hangar') {
    // This block defines reserved bay volume; the generated shell supplies physical geometry.
    const durability = componentWithScript(records, durabilityScript)[0];
    catalog.parts[partIndex] = {
      partId: part.partId,
      resourcePath: part.resourcePath,
      role: part.role,
      gridSizeCells: axes(['x', 'y', 'z'].map(name => number(block.body, [name]))),
      massKg: number(block.body, ['mass']),
      durability: number(durability.body, ['maxDurability']),
    };
    continue;
  }
  const generatesConnectors = field(block.body, 'canSpawnConnector') === '1';
  if (collider.kind !== '65' ||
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
  if (connectors.length === 0 && !generatesConnectors) throw new Error(`No enabled connectors in ${part.resourcePath}`);
  // These prefabs serialize their generated face connectors as well. Export their
  // enabled points so the runtime can use the same topology as the Unity structure.
  part.connection = connectors.length === 0 ? undefined : {
    probeCenterCm: axes(add(vector(collider.body, 'm_Center'), colliderOffset), 100),
    ...(field(block.body, 'canRotate') === '1' &&
      /^    canConnect: 0\r?$/m.test(block.body) ? { autoOrient: true } : {}),
    connectors,
  };

  // Wireless power participants: at most one component per part, positioned by its prefab transform.
  const power = [...records.values()].filter(record => record.kind === '114' && powerScripts.has(scriptGuid(record.body)));
  if (power.length > 1) throw new Error(`Unsupported multiple power components in ${part.resourcePath}`);
  let powerDefinition;
  if (power.length > 0) {
    const role = powerScripts.get(scriptGuid(power[0].body));
    const offsetCm = axes(offsetFromRoot(transformFor(fileId(power[0].body, 'm_GameObject'))), 100);
    if (role === 'generator') {
      powerDefinition = { role, offsetCm, outputPower: number(power[0].body, ['_outputPower', 'outputPower']) };
    } else if (role === 'relay') {
      powerDefinition = {
        role,
        offsetCm,
        powerRangeCm: metersToCm(number(power[0].body, ['powerRange'])),
        connectionRangeCm: metersToCm(number(power[0].body, ['maxConnectionDistance'])),
      };
    } else {
      powerDefinition = {
        role,
        offsetCm,
        minWorkingPower: number(power[0].body, ['_minWorkingPower', 'minWorkingPower']),
        standardWorkingPower: number(power[0].body, ['_standardWorkingPower', 'standardWorkingPower']),
      };
    }
  }

  // Mass follows Block.RefreshMass: a custom mass when authored, otherwise the grid volume.
  const dimensions = ['x', 'y', 'z'].map(axis => Math.max(1, number(block.body, [axis])));
  const volume = dimensions[0] * dimensions[1] * dimensions[2];
  const massKg = number(block.body, ['_useCustomMass']) === 1 ? number(block.body, ['mass']) : volume;
  const durability = componentWithScript(records, durabilityScript);
  if (durability.length !== 1) throw new Error(`Expected one Durability in ${part.resourcePath}`);
  const collision = {
    sizeCm: axes(vector(collider.body, 'm_Size'), 100),
    speedThresholdCmPerSec: metersToCm(number(durability[0].body, ['collisionSpeedThreshold'])),
    damagePerJoule: number(durability[0].body, ['damageMultiplier']),
  };

  const thrusters = [...records.values()].filter(record => record.kind === '114' && thrusterScripts.has(scriptGuid(record.body)));
  if (thrusters.length > 1) throw new Error(`Unsupported multiple thrusters in ${part.resourcePath}`);
  const thrust = thrusters.length === 0 ? undefined : {
    kind: thrusterScripts.get(scriptGuid(thrusters[0].body)),
    maxThrustN: number(thrusters[0].body, ['maxThrust']),
    maxThrustChangeRateNPerSec: number(thrusters[0].body, ['maxThrustChangeRate']),
  };

  const hover = componentWithScript(records, hoverScript);
  if (hover.length > 1) throw new Error(`Unsupported multiple hover controllers in ${part.resourcePath}`);
  const hoverDefinition = hover.length === 0 ? undefined : {
    targetHeightCm: metersToCm(number(hover[0].body, ['targetHoverHeight'])),
    toleranceCm: metersToCm(number(hover[0].body, ['heightTolerance'])),
    heightI: number(hover[0].body, ['heightI']),
    heightD: number(hover[0].body, ['heightD']),
    gravityCompensation: number(hover[0].body, ['gravityCompensationFactor']),
    tiltP: number(hover[0].body, ['tiltP']),
    tiltD: number(hover[0].body, ['tiltD']),
    maxTiltDeg: number(hover[0].body, ['maxTiltAngle']),
    rotationSmoothing: number(hover[0].body, ['rotationSmoothing']),
    headingResponse: number(hover[0].body, ['headingResponse']),
  };

  const explosion = {
    enabled: number(block.body, ['canExplode']) === 1,
    impulseNs: number(block.body, ['explosionForce']),
    terrainEnergy: number(block.body, ['explosionDamage']),
    radiusCm: metersToCm(number(block.body, ['explosionRadius'])),
    disconnectProbability: number(block.body, ['explosionDisconnectProbability']),
  };

  // Rebuild the row so generated keys keep one reviewable order.
  catalog.parts[partIndex] = {
    partId: part.partId,
    resourcePath: part.resourcePath,
    role: part.role,
    connection: part.connection,
    gridSizeCells: axes(dimensions),
    massKg,
    durability: number(durability[0].body, ['maxDurability']),
    collision,
    explosion,
    ...(thrust ? { thrust } : {}),
    ...(hoverDefinition ? { hover: hoverDefinition } : {}),
    ...(powerDefinition ? { power: powerDefinition } : {}),
  };
}

// Keep connector points and the flat component records on one line so changes can be reviewed in Git.
const inlineObject = name => new RegExp(`"${name}": \\{\\r?\\n([\\s\\S]*?)\\n {6}\\}`, 'g');
const inline = (text, name) => text.replace(inlineObject(name), (match, body) =>
  `"${name}": {` + body.split('\n').map(line => line.trim()).filter(Boolean).join(' ') + '}');
let result = JSON.stringify(catalog, null, 2).replace(/\[\n\s+(-?[\d.]+),\n\s+(-?[\d.]+),\n\s+(-?[\d.]+)\n\s+\]/g, '[$1, $2, $3]')
  .replace(/\{\n\s+"positionCm": (\[[^\]]+\]),\n\s+"normal": (\[[^\]]+\])\n\s+\}/g, '{"positionCm": $1, "normal": $2}');
for (const name of ['power', 'collision', 'thrust', 'hover', 'explosion']) {
  result = inline(result, name);
}
result += '\n';
if (mode === '--check') {
  if (result !== original.replaceAll('\r\n', '\n')) throw new Error('Part catalog differs from pinned Unity prefabs');
} else {
  writeFileSync(catalogPath, result);
}
console.log(`Checked ${catalog.parts.length} part definitions at ${revision}`);
