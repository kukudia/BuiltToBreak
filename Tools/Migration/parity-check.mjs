// Validates that every ParityMatrix row is filled and every P3 row has UE acceptance evidence.
// Usage: node Tools/Migration/parity-check.mjs [ParityMatrix.csv]
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';

const path = process.argv[2] ?? 'Docs/Migration/ParityMatrix.csv';
const text = readFileSync(path, 'utf8').replace(/^\uFEFF/, '');
const lines = text.split(/\r?\n/).filter(line => line.trim().length > 0);

function parseRow(line) {
  const fields = [];
  let field = '';
  let quoted = false;
  for (let index = 0; index < line.length; index += 1) {
    const char = line[index];
    if (char === '"') {
      if (quoted && line[index + 1] === '"') {
        field += '"';
        index += 1;
      } else {
        quoted = !quoted;
      }
    } else if (char === ',' && !quoted) {
      fields.push(field);
      field = '';
    } else {
      field += char;
    }
  }
  fields.push(field);
  return fields;
}

const header = parseRow(lines[0]);
const rows = lines.slice(1).map(line => {
  const fields = parseRow(line);
  return {
    id: fields[0],
    module: fields[1],
    phase: fields[3],
    ueStatus: fields[7] ?? '',
    fields,
  };
});

const p3Ids = ['B04', 'S01', 'R01', 'R02', 'W01', 'W02', 'X01', 'T01', 'A01'];
const emptyStatus = rows.filter(row => row.ueStatus.trim().length === 0);
const malformed = rows.filter(row => row.fields.length !== 9);
const missingP3 = p3Ids.filter(id => !rows.some(row => row.id === id));
const weakP3 = rows.filter(row => p3Ids.includes(row.id) &&
  !/(已实现|通过|已接|覆盖|已测)/.test(row.ueStatus));

const coverage = rows.length === 0 ? 0 : (rows.length - emptyStatus.length) / rows.length;
const passed = malformed.length === 0 && emptyStatus.length === 0 && missingP3.length === 0 && weakP3.length === 0;

console.log(`ParityMatrix rows: ${rows.length}`);
console.log(`Filled UEStatus: ${rows.length - emptyStatus.length}/${rows.length} (${(coverage * 100).toFixed(1)}%)`);
console.log(`P3 rows with UE evidence: ${p3Ids.length - weakP3.length}/${p3Ids.length}`);
if (emptyStatus.length) console.log(`Empty UEStatus: ${emptyStatus.map(row => row.id).join(', ')}`);
if (malformed.length) console.log(`Malformed rows: ${malformed.map(row => row.id).join(', ')}`);
if (missingP3.length) console.log(`Missing P3 rows: ${missingP3.join(', ')}`);
if (weakP3.length) console.log(`P3 rows without evidence keywords: ${weakP3.map(row => row.id).join(', ')}`);

const report = {
  schemaVersion: 1,
  tool: 'BTBParityCheck',
  path,
  header,
  rows: rows.length,
  filled: rows.length - emptyStatus.length,
  coverage,
  p3Rows: p3Ids.length,
  p3WithEvidence: p3Ids.length - weakP3.length,
  emptyStatus: emptyStatus.map(row => row.id),
  malformed: malformed.map(row => row.id),
  missingP3,
  weakP3: weakP3.map(row => row.id),
  passed,
};
const output = join('Saved', 'BTBMigration', 'parity.json');
mkdirSync(dirname(output), { recursive: true });
writeFileSync(output, `${JSON.stringify(report, null, 2)}\n`, 'utf8');
console.log(passed ? `PASS: ${output}` : `FAIL: ${output}`);
process.exit(passed ? 0 : 2);
