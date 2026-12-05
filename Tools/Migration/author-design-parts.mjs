// Exports the UE part catalog for spreadsheet editing and applies validated scalar edits.
import { randomUUID } from 'node:crypto';
import { readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { formatDesignPartCatalog } from './design-part-catalog-format.mjs';

const identity = ['partId', 'resourcePath', 'role', 'gridSizeCells'];
// Keys and units follow the UE consumer. Optional component fields remain blank on other parts.
const scalars = new Map([
  ['massKg', [0, 1e9, true]],
  ['durability', [0, 1e9, true]],
  ['explosion.enabled', 'boolean'],
  ['explosion.impulseNs', [0, 1e9]],
  ['explosion.terrainEnergy', [0, 1e9]],
  ['explosion.radiusCm', [0, 1e5]],
  ['explosion.disconnectProbability', [0, 1]],
  ['thrust.maxThrustN', [0, 1e9, true]],
  ['power.minWorkingPower', [0, 1e9]],
  ['power.standardWorkingPower', [0, 1e9]],
  ['power.outputPower', [0, 1e9]],
  ['power.powerRangeCm', [0, 1e9]],
  ['power.connectionRangeCm', [0, 1e9]],
]);
const columns = [...identity, ...scalars.keys()];
const numeric = /^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?$/i;

function readCell(part, column) {
  const [object, key] = column.split('.');
  return key ? part[object]?.[key] : part[object];
}

function parseTable(text) {
  // Quoted cells may contain commas and line breaks, as in a UTF-8 spreadsheet export.
  const cell = /(?:"((?:[^"]|"")*)"|([^",\r\n]*))(,|\r\n|\n|\r|$)/y;
  text = text.replace(/^\uFEFF/, '');
  const rows = [];
  let row = [];
  while (cell.lastIndex < text.length) {
    const offset = cell.lastIndex;
    const match = cell.exec(text);
    if (!match) {
      throw new Error('Malformed CSV at record ' + (rows.length + 1) + ', column ' + (row.length + 1));
    }
    row.push(match[1] === undefined ? match[2] : match[1].replaceAll('""', '"'));
    if (match[3] !== ',') {
      rows.push(row);
      row = [];
    } else if (cell.lastIndex === text.length) {
      rows.push([...row, '']);
    }
    if (cell.lastIndex === offset) {
      break;
    }
  }
  return rows;
}

function exportTable(catalog) {
  const csvRow = cells => cells.map(value => '"' + String(value ?? '').replaceAll('"', '""') + '"').join(',');
  const rows = catalog.parts.map(part => csvRow(columns.map(column => readCell(part, column))));
  return '\uFEFF' + [csvRow(columns), ...rows].join('\r\n') + '\r\n';
}

function parseScalar(raw, constraint, label) {
  if (constraint === 'boolean') {
    if (/^(true|1)$/i.test(raw)) return true;
    if (/^(false|0)$/i.test(raw)) return false;
    throw new Error(label + ': expected true, false, 1 or 0');
  }
  const [min, max, exclusiveMin] = constraint;
  const value = Number(raw);
  if (!numeric.test(raw) || !Number.isFinite(value) || value < min || value > max ||
      (exclusiveMin && Math.fround(value) <= min)) {
    throw new Error(label + ': expected a number ' +
      (exclusiveMin ? 'greater than ' : 'at least ') + min + ' and at most ' + max);
  }
  return value;
}

function applyTable(catalog, text) {
  const [header = [], ...rows] = parseTable(text);
  if (new Set(header).size !== columns.length || header.length !== columns.length ||
      !columns.every(column => header.includes(column))) {
    throw new Error('CSV header must match the columns produced by export');
  }
  const partById = new Map(catalog.parts.map(part => [part.partId, part]));
  const seen = new Set();
  let changed = 0;
  for (const [index, row] of rows.entries()) {
    if (row.length === 1 && row[0] === '') continue;
    if (row.length !== header.length) {
      throw new Error('Record ' + (index + 2) + ': expected ' + header.length + ' cells');
    }
    const cells = new Map(header.map((name, i) => [name, row[i]]));
    const id = cells.get('partId');
    if (!partById.has(id) || seen.has(id)) {
      throw new Error('Record ' + (index + 2) + ': unknown or duplicate partId ' + id);
    }
    const part = partById.get(id);
    const label = 'Record ' + (index + 2) + ' (' + part.resourcePath + ')';
    seen.add(id);
    for (const column of identity) {
      if (cells.get(column) !== String(readCell(part, column))) {
        throw new Error(label + ': ' + column + ' is read-only');
      }
    }
    for (const [column, constraint] of scalars) {
      const raw = cells.get(column).trim();
      if (raw === '') continue;
      const previous = readCell(part, column);
      if (previous === undefined) {
        throw new Error(label + ': ' + column + ' does not apply to this part');
      }
      const value = parseScalar(raw, constraint, label + ', ' + column);
      if (value !== previous) {
        const [object, key] = column.split('.');
        if (key) part[object][key] = value;
        else part[object] = value;
        changed++;
      }
    }
    if (part.power?.role === 'load' && part.power.minWorkingPower > part.power.standardWorkingPower) {
      throw new Error(label + ': minimum working power exceeds standard working power');
    }
  }
  if (seen.size !== partById.size) {
    throw new Error('Missing catalog rows: ' + [...partById.keys()].filter(id => !seen.has(id)).join(', '));
  }
  return changed;
}

function main() {
  const [mode, tableFile, ...options] = process.argv.slice(2);
  const usage = 'node Tools/Migration/author-design-parts.mjs <export|check|apply> <table.csv> [--catalog <catalog.json>]';
  if (!['export', 'check', 'apply'].includes(mode) || !tableFile ||
      (options.length !== 0 && (options.length !== 2 || options[0] !== '--catalog'))) {
    throw new Error(usage);
  }
  const catalogFile = options[1] ? resolve(options[1]) :
    fileURLToPath(new URL('../../Config/DesignParts.json', import.meta.url));
  const original = readFileSync(catalogFile, 'utf8');
  const catalog = JSON.parse(original);
  if (catalog.schemaVersion !== 1 || !Array.isArray(catalog.parts) || !catalog.parts.length ||
      new Set(catalog.parts.map(part => part.partId)).size !== catalog.parts.length) {
    throw new Error('Expected a version 1 catalog with unique part IDs');
  }
  if (mode === 'export') {
    writeFileSync(tableFile, exportTable(catalog), { flag: 'wx' });
    console.log('Exported ' + catalog.parts.length + ' parts to ' + tableFile);
    return;
  }
  const changed = applyTable(catalog, readFileSync(tableFile, 'utf8'));
  if (mode === 'apply' && changed > 0) {
    const temporary = catalogFile + '.' + randomUUID() + '.tmp';
    try {
      writeFileSync(temporary, formatDesignPartCatalog(catalog), { flag: 'wx' });
      if (readFileSync(catalogFile, 'utf8') !== original) {
        throw new Error('Catalog changed during import. Export again from the updated catalog.');
      }
      renameSync(temporary, catalogFile);
    } finally {
      rmSync(temporary, { force: true });
    }
  }
  console.log('Validated ' + catalog.parts.length + ' parts, ' + changed +
    (mode === 'apply' ? ' cells applied' : ' cells would change'));
}

try {
  main();
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
