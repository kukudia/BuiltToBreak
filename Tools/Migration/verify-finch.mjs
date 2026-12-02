// 验证 Finch 交换样本与资产表，可选用 Unity 的固定 Git 提交复核源数据。
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";

const sourceCommit = "a07efb538dd96963cad2bf084ca840326cdeeade";
const sourceDesign = "Assets/Resources/WorldBlueprints/Enemies/CODEX_E01_Finch.json";
const catamaran = "Blueprints/CODEX/CODEX_03_Catamaran.json";
const migration = new URL("../../Docs/Migration/", import.meta.url);

function read(relativePath) {
    return readFileSync(new URL(relativePath, migration), "utf8").replace(/^\uFEFF/, "");
}

function readManifest() {
    const [header, ...lines] = read("AssetManifest.csv").trimEnd().split(/\r?\n/);
    assert.ok(header.startsWith('"partId","UnityPrefab","FinchInstances"'), "Unexpected manifest layout.");
    const catalog = new Map();
    const prefabs = new Set();

    for (const line of lines) {
        // ConvertTo-Csv quotes the fixed columns. Read only those used by the verifier.
        const fields = line.match(/^"([a-f0-9]{32})","([^"]+)","(\d+)","(\d+)","(\d+)","(\d+)","(turret|block)","([a-f0-9]{40})",/);
        assert.ok(fields, "Malformed manifest row: " + line);
        const [, partId, prefab, count, x, y, z, role, commit] = fields;
        assert.equal(commit, sourceCommit, prefab);
        assert.ok(!catalog.has(partId) && !prefabs.has(prefab), "Duplicate catalog entry: " + prefab);
        catalog.set(partId, { prefab, count: Number(count), size: [Number(x), Number(y), Number(z)], role });
        prefabs.add(prefab);
    }

    return catalog;
}

function toUnreal(position, rotation, size) {
    const [x, y, z] = position;
    const [qx, qy, qz, qw] = rotation;
    return {
        position: [z * 100, x * 100, y * 100],
        rotation: [qz, qx, qy, qw],
        size: [size[2], size[0], size[1]],
    };
}

function verifyFinch(design, catalog) {
    assert.equal(design.schemaVersion, 1);
    assert.equal(design.designId, "finch");
    assert.equal(design.blocks.length, 95);
    assert.equal(catalog.size, 15);
    const instanceIds = new Set();
    const counts = new Map();
    let turretCount = 0;

    for (const block of design.blocks) {
        const part = catalog.get(block.partId);
        assert.ok(part, "Missing part: " + block.partId);
        assert.equal(block.resourcePath, part.prefab, block.id);
        assert.ok(typeof block.id === "string" && block.id && !instanceIds.has(block.id), "Invalid instance ID: " + block.id);
        instanceIds.add(block.id);
        const position = [block.posX, block.posY, block.posZ];
        const rotation = [block.rotX, block.rotY, block.rotZ, block.rotW];
        const size = [block.x, block.y, block.z];
        assert.deepEqual(size, part.size, block.id);
        assert.ok(position.every(Number.isFinite), block.id);
        assert.ok(rotation.every(Number.isFinite) && Math.abs(Math.hypot(...rotation) - 1) < 1e-4, block.id);
        assert.deepEqual(block.cargo, [], block.id);
        counts.set(block.partId, (counts.get(block.partId) ?? 0) + 1);
        if (part.role === "turret") {
            turretCount++;
        }
    }

    assert.equal(turretCount, 4);
    for (const [id, part] of catalog) {
        assert.equal(counts.get(id), part.count, part.prefab);
    }

    const a = Math.SQRT1_2;
    assert.deepEqual(toUnreal([1, 2, -3], [0, a, 0, a], [1, 2, 3]), {
        position: [-300, 100, 200],
        rotation: [0, 0, a, a],
        size: [3, 1, 2],
    });
    assert.deepEqual(toUnreal([0, 104, -155], [0, 0, 0, 1], [1, 1, 1]).position, [-15500, 0, 10400]);
}

function verifyUnitySource(root, design, catalog) {
    const source = (path) => execFileSync("git", ["-C", root, "show", sourceCommit + ":" + path], { encoding: "utf8" }).replace(/^\uFEFF/, "");
    const projectedBlocks = design.blocks.map(({ partId, ...unityBlock }) => unityBlock);
    assert.deepEqual({ blocks: projectedBlocks }, JSON.parse(source(sourceDesign)), "Unity design data changed.");
    for (const [id, part] of catalog) {
        assert.equal(source(part.prefab + ".meta").match(/^guid: ([a-f0-9]+)\r?$/m)?.[1], id, part.prefab);
    }
    assert.equal(JSON.parse(source(catamaran)).blocks.length, 1081);
}

const [unityRoot, ...extra] = process.argv.slice(2);
assert.equal(extra.length, 0, "Usage: node Tools/Migration/verify-finch.mjs [Unity repository]");
const design = JSON.parse(read("Fixtures/Finch.design.json"));
const catalog = readManifest();
verifyFinch(design, catalog);
console.log("Finch: 95 instances, 15 mapped part types, 4 turrets. Transform checks passed.");

if (unityRoot) {
    verifyUnitySource(unityRoot, design, catalog);
    console.log("Unity baseline: same 95 source records and 15 prefab GUIDs. Catamaran has 1081 blocks.");
}
