// Check static UI references and translations before staging the language directory.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const root = path.resolve(__dirname, '..');
const tables = path.join(root, 'Content/BTBText');
const read = file => JSON.parse(fs.readFileSync(path.join(tables, file), 'utf8'));
const english = read('en.json');
const tokens = text => (text.match(/\{\d+\}/g) || []).sort();

for (const file of fs.readdirSync(tables).filter(name => name.endsWith('.json'))) {
    const table = read(file);
    assert.deepEqual(Object.keys(table).sort(), Object.keys(english).sort(), file);
    for (const [key, value] of Object.entries(table)) {
        assert.ok(typeof value === 'string' && value.length, file + ' ' + key);
        assert.deepEqual(tokens(value), tokens(english[key]), file + ' ' + key);
        assert.doesNotMatch(value.replace(/\{\d+\}/g, ''), /[{}]/, file + ' ' + key);
    }
    console.log(file, Object.keys(table).length, 'entries');
}
const source = path.join(root, 'Source');
for (const file of fs.readdirSync(source, {recursive: true}).filter(name => /\.(h|cpp)$/.test(name))) {
    const text = fs.readFileSync(path.join(source, file), 'utf8');
    for (const [, key] of text.matchAll(/BTB_LABEL\("([^"]+)"\)/g)) {
        assert.ok(Object.hasOwn(english, key), file + ' ' + key);
    }
    assert.doesNotMatch(text, /\bBTB_(TEXT|FORMAT)\(/, file);
}
