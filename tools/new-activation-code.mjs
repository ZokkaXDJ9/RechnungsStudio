import { createHash, randomInt } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { join, resolve } from 'node:path';

const [serial, destination] = process.argv.slice(2);
if (!serial || !/^[1-9][0-9]*$/.test(serial)) {
    console.error('Bitte eine Lizenznummer angeben. Optional kann ein Ausgabepfad folgen.');
    process.exit(1);
}

const licenseDir = join(homedir(), 'RechnungsStudio-Lizenzierung');
const rows = readFileSync(join(licenseDir, 'ausgestellte-lizenzen.csv'), 'utf8').split(/\r?\n/);
const matches = rows.map(row => row.split(';')).filter(([number]) => number === serial);
if (matches.length !== 1) {
    console.error('Die Lizenznummer wurde in der Ausgabeliste nicht eindeutig gefunden.');
    process.exit(1);
}
const [, name, , , , key] = matches[0];
const simplified = name?.normalize('NFC').replace(/\p{White_Space}+/gu, ' ').replace(/^ | $/gu, '') ?? '';
if (!simplified || !key || !/^[0-9A-HJKMNP-TV-Z-]+$/.test(key) || key.replaceAll('-', '').length !== 116) {
    console.error('Die Ausgabeliste enthält für diese Lizenz keinen vollständigen Schlüssel.');
    process.exit(1);
}

const groups = Array.from({ length: 3 }, () => String(randomInt(100_000)).padStart(5, '0'));
const normalizedName = [...simplified].map(char => char.toLowerCase()).join('');
const hash = createHash('sha256')
    .update(`RechnungsStudio-Aktivierung-v1\n${normalizedName}\n${groups.join('')}`).digest('hex');
const output = resolve(destination ?? join(licenseDir, `Server-Aktivierung-${serial}.json`));
writeFileSync(output, JSON.stringify({ hash, key }), { flag: 'wx', mode: 0o600 });
console.log(`Datensatz für den Lizenzserver: ${output}`);
console.log(`Lizenznehmer: ${name}`);
console.log(`Aktivierungscode: ${groups.join('-')}`);
