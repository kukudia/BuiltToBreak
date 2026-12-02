
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";

const [unityRoot, output] = process.argv.slice(2);
assert.ok(unityRoot && output, "Usage: node export-catamaran.mjs <Unity repository> <output JSON>");
const commit = "a07efb538dd96963cad2bf084ca840326cdeeade";
const readSource = (path) => execFileSync("git", ["-C", unityRoot, "show", commit + ":" + path],
    { encoding: "utf8" }).replace(/^\uFEFF/, "");

const { blocks } = JSON.parse(readSource("Blueprints/CODEX/CODEX_03_Catamaran.json"));
assert.equal(blocks.length, 1081);

const partIds = new Map();
const instanceIds = new Set();
for (const block of blocks) {
    assert.ok(block.id && !instanceIds.has(block.id), "Invalid instance ID: " + block.id);
    instanceIds.add(block.id);

    const path = block.resourcePath;
    if (!partIds.has(path)) {
        const guid = readSource(path + ".meta").match(/^guid: ([a-f0-9]{32})\r?$/m)?.[1];
        assert.ok(guid, "Missing prefab GUID: " + path);
        partIds.set(path, guid);
    }
    block.partId = partIds.get(path);
}

mkdirSync(dirname(output), { recursive: true });
writeFileSync(output, JSON.stringify({ schemaVersion: 1, designId: "catamaran", blocks }) + "\n");
console.log(`Catamaran: ${blocks.length} instances, ${partIds.size} prefab GUIDs.`);
