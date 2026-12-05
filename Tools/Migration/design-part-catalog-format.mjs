// Formats the shared runtime catalog for review in Git.
export function formatDesignPartCatalog(catalog) {
  let text = JSON.stringify(catalog, null, 2)
    .replace(/\[\n\s+(-?[\d.]+),\n\s+(-?[\d.]+),\n\s+(-?[\d.]+)\n\s+\]/g, '[$1, $2, $3]')
    .replace(/\{\n\s+"positionCm": (\[[^\]]+\]),\n\s+"normal": (\[[^\]]+\])\n\s+\}/g,
      '{"positionCm": $1, "normal": $2}');
  for (const name of ['power', 'collision', 'thrust', 'hover', 'explosion']) {
    const record = new RegExp('"' + name + '": \\{\\n([\\s\\S]*?)\\n {6}\\}', 'g');
    text = text.replace(record, (_, body) =>
      '"' + name + '": {' + body.split('\n').map(line => line.trim()).join(' ') + '}');
  }
  return text + '\n';
}
