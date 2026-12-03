// Compares archived benchmark runs and flags regressions above a threshold.
// Usage: node Tools/Migration/trend.mjs [resultsDir] [thresholdPercent]
import { readFileSync, readdirSync, statSync } from 'node:fs';
import { join, relative } from 'node:path';

const root = process.argv[2] ?? 'Docs/Migration/Results';
const threshold = Number(process.argv[3] ?? 10);

/** Collect every *.json under root, skipping non-benchmark files. */
function collect(dir, out = []) {
  for (const entry of readdirSync(dir)) {
    const full = join(dir, entry);
    const info = statSync(full);
    if (info.isDirectory()) {
      collect(full, out);
    } else if (entry.endsWith('.json')) {
      out.push(full);
    }
  }
  return out;
}

function load(path) {
  // Strip a UTF-8 BOM written by some Windows tooling.
  const data = JSON.parse(readFileSync(path, 'utf8').replace(/^\uFEFF/, ''));
  // L1 and soak runs have dedicated comparison tools; do not bucket their raw rounds as ad-hoc trend entries.
  if (data.l1 || data.soak) return null;
  const p95 = data.frameIntervalMs?.p95 ?? data.worldTickIntervalMs?.p95 ?? null;
  return {
    path,
    scenario: data.scenario ?? data.tool ?? 'unknown',
    ships: data.ships ?? 0,
    gpu: typeof data.gpuFrameMs === 'number' ? data.gpuFrameMs : data.gpuFrameMs?.p95 ?? null,
    vram: data.vramMB ?? null,
    frameP95: p95,
    worst: data.worstFrameMs ?? null,
    tail: data.overBudgetFraction ?? null,
    pilot: data.pilotWorkMs?.p95 ?? null,
    turret: data.turretWorkMs?.p95 ?? null,
    assembly: data.totalAssemblyMs ?? null,
    queryMs: data.totalQueryMs ?? null,
    engine: data.engine ?? '',
  };
}

/** Group by scenario+ships and compare the two newest entries by mtime. */
function main() {
  const files = collect(root);
  const groups = new Map();
  for (const file of files) {
    let entry;
    try {
      entry = load(file);
    } catch {
      continue;
    }
    if (!entry) continue;
    const key = `${entry.scenario}/${entry.ships}`;
    const bucket = groups.get(key) ?? [];
    bucket.push({ ...entry, mtime: statSync(file).mtimeMs });
    groups.set(key, bucket);
  }

  const rows = [];
  let regressions = 0;
  for (const [key, bucket] of [...groups.entries()].sort()) {
    if (bucket.length < 2) {
      rows.push({ key, note: 'single run', delta: null });
      continue;
    }
    bucket.sort((a, b) => a.mtime - b.mtime);
    const prev = bucket[bucket.length - 2];
    const next = bucket[bucket.length - 1];
    const metrics = [
      ['gpu', 'gpu'],
      ['frameP95', 'frameP95'],
      ['worst', 'worst'],
      ['tail', 'tail'],
      ['pilotP95', 'pilot'],
      ['turretP95', 'turret'],
      ['assembly', 'assembly'],
      ['query', 'queryMs'],
    ];
    for (const [label, field] of metrics) {
      if (prev[field] == null || next[field] == null || prev[field] === 0) continue;
      const delta = ((next[field] - prev[field]) / prev[field]) * 100;
      if (delta > threshold) regressions += 1;
      rows.push({
        key,
        metric: label,
        prev: prev[field],
        next: next[field],
        delta,
        regressed: delta > threshold,
      });
    }
  }

  console.log(`# Benchmark trend (${relative(process.cwd(), root)})`);
  console.log('');
  console.log('| group | metric | previous | latest | delta | verdict |');
  console.log('|---|---|---:|---:|---:|---|');
  for (const row of rows) {
    if (row.note) {
      console.log(`| ${row.key} | — | — | — | — | ${row.note} |`);
      continue;
    }
    const verdict = row.regressed ? `regressed >${threshold}%` : 'ok';
    console.log(
      `| ${row.key} | ${row.metric} | ${row.prev.toFixed(3)} | ${row.next.toFixed(3)} | ${row.delta.toFixed(1)}% | ${verdict} |`,
    );
  }
  console.log('');
  console.log(regressions === 0 ? 'No regression above threshold.' : `${regressions} regression(s) above ${threshold}%.`);
  process.exit(regressions === 0 ? 0 : 2);
}

main();
