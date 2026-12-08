// Compares two L1 summary files and flags performance regressions.
// Usage: node Tools/Migration/trend-l1.mjs <baseline-summary.json> <current-summary.json> [thresholdPercent]
import { readFileSync } from 'node:fs';

const [baselinePath, currentPath, thresholdArg] = process.argv.slice(2);
if (!baselinePath || !currentPath) {
  throw new Error('Usage: node Tools/Migration/trend-l1.mjs <baseline-summary.json> <current-summary.json> [thresholdPercent]');
}
const threshold = Number(thresholdArg ?? 10);

const read = path => JSON.parse(readFileSync(path, 'utf8').replace(/^\uFEFF/, ''));
const baseline = read(baselinePath);
const current = read(currentPath);
if (current.passed === false || current.results.some(run => run.passed === false)) {
  console.error('Current L1 summary contains a failed run.');
  process.exit(2);
}

const average = values => values.reduce((sum, value) => sum + value, 0) / Math.max(1, values.length);
const metrics = {
  p95Ms: summary => average(summary.results.map(run => run.p95Ms)),
  p99Ms: summary => average(summary.results.map(run => run.p99Ms)),
  maxMs: summary => Math.max(...summary.results.map(run => run.maxMs)),
  vramMB: summary => Math.max(...summary.results.map(run => run.vramMB)),
};

let regressions = 0;
console.log('# L1 performance trend');
console.log('');
console.log(`baseline: ${baselinePath}`);
console.log(`current:  ${currentPath}`);
console.log('');
console.log('| metric | baseline | current | delta | verdict |');
console.log('|---|---:|---:|---:|---|');
for (const [name, select] of Object.entries(metrics)) {
  const before = select(baseline);
  const after = select(current);
  if (!Number.isFinite(before) || !Number.isFinite(after) || before === 0) continue;
  const delta = ((after - before) / before) * 100;
  const regressed = delta > threshold;
  if (regressed) regressions += 1;
  console.log(`| ${name} | ${before.toFixed(3)} | ${after.toFixed(3)} | ${delta.toFixed(1)}% | ${regressed ? `regressed >${threshold}%` : 'ok'} |`);
}
console.log('');
console.log(regressions === 0 ? 'No regression above threshold.' : `${regressions} regression(s) above ${threshold}%.`);
process.exit(regressions === 0 ? 0 : 2);
