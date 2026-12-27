#!/usr/bin/env python3
"""Textos de licencia de lo que va dentro de los paquetes precompilados de nod y Dawn.

Esos paquetes son bibliotecas estáticas y no traen los avisos de lo que enlazan. Para nod: los crates
de Rust salen de los símbolos de libnod.a, su versión del Cargo.lock del mismo commit y los textos del
paquete de crates.io (comprobado con el checksum del Cargo.lock). Para Dawn: las revisiones salen de su
DEPS. Solo para quien monta la release; el resultado se guarda en packaging/licenses/.

  tools/licencias.py <build>/_deps packaging/licenses
"""
import base64, concurrent.futures, hashlib, io, pathlib, re, subprocess, sys, tarfile, tomllib, urllib.request

NOD = 'ebd80cac99b48a323200d84365e07a58cc27412d'
DAWN = 'd6b3caf659377610c66a1a99168e6789658c7dc7'
RAW = 'https://raw.githubusercontent.com'


def get(url):
    req = urllib.request.Request(url, headers={'User-Agent': 'license-collector'})
    return urllib.request.urlopen(req, timeout=30).read()


def crate(p):
    data = get('https://static.crates.io/crates/%s/%s-%s.crate' % (p['name'], p['name'], p['version']))
    assert hashlib.sha256(data).hexdigest() == p['checksum'], p['name']
    texts, lic = [], '?'
    with tarfile.open(fileobj=io.BytesIO(data), mode='r:gz') as t:
        for m in t.getmembers():
            parts = m.name.split('/')
            if len(parts) == 2 and parts[1] == 'Cargo.toml':
                pkg = tomllib.loads(t.extractfile(m).read().decode())['package']
                lic = pkg.get('license') or 'fichero ' + pkg.get('license-file', '?')
            # En la raíz del crate y, en los -sys, en la copia de la biblioteca de C que compilan.
            if m.isfile() and len(parts) <= 4 and re.match(r'(?i)(licen[cs]e|copying|notice|copyright|unlicense)', parts[-1]) \
                    and not parts[-1].endswith(('.rs', '.py')):
                texts.append(('/'.join(parts[1:]), t.extractfile(m).read().decode('utf8', 'replace').strip()))
    return p, lic, sorted(texts)


def main():
    deps, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    lib = next((deps / 'nod_prebuilt-src').rglob('libnod.a'))
    objects = subprocess.run(['ar', 't', str(lib)], capture_output=True, text=True, check=True).stdout.split()
    symbols = subprocess.run(['nm', '-C', str(lib)], capture_output=True, text=True).stdout
    names = {o.split('-')[0] for o in objects} | set(re.findall(r'\b([a-z][a-z0-9_]+)(?:\[[0-9a-f]+\])?::', symbols))
    lock = tomllib.loads(get('%s/encounter/nod/%s/Cargo.lock' % (RAW, NOD)).decode())['package']
    used = [p for p in lock if 'checksum' in p and
            (p['name'].replace('-', '_') in names or
             (p['name'].endswith('-sys') and p['name'][:-4].replace('-', '_') in names))]
    with concurrent.futures.ThreadPoolExecutor(12) as ex:
        found = list(ex.map(crate, used))
    seen, body = {}, []
    head = ['Bibliotecas de Rust (y de C) enlazadas en nod %s, que va dentro de bin/gatcha-runtime y' % NOD[:8],
            'bin/gatcha-dol. Generado por tools/licencias.py. Un texto repetido se pone una sola vez.', '']
    for p, lic, texts in found:
        head.append('%-28s %-14s %s%s' % (p['name'], p['version'], lic, '' if texts else '  (el paquete no trae texto)'))
        for name, text in texts:
            key = re.sub(r'\s+', ' ', text)
            who = '%s %s: %s' % (p['name'], p['version'], name)
            if key in seen:
                seen[key][0].append(who)
            else:
                seen[key] = ([who], text)
                body.append(key)
    for name in ('LICENSE-MIT', 'LICENSE-APACHE'):
        text = get('%s/rust-lang/rust/1.90.0/%s' % (RAW, name)).decode().strip()
        key = re.sub(r'\s+', ' ', text)
        if key in seen:
            seen[key][0].append('biblioteca estándar de Rust: ' + name)
        else:
            seen[key] = (['biblioteca estándar de Rust: ' + name], text)
            body.append(key)
    parts = ['\n'.join(head)] + ['=' * 90 + '\n' + '\n'.join(seen[k][0]) + '\n' + '-' * 90 + '\n' + seen[k][1] for k in body]
    (out / 'nod-dependencias.txt').write_text('\n\n'.join(parts) + '\n', encoding='utf8', newline='\n')
    print('nod:', len(found), 'crates,', len(body), 'textos')
    for p, lic, texts in found:
        print('  ', p['name'], p['version'], '|', lic, '|', len(texts))

    deps_txt = get('%s/google/dawn/%s/DEPS' % (RAW, DAWN)).decode()
    parts = ['Bibliotecas enlazadas en Dawn (google/dawn %s), que va dentro de bin/gatcha-runtime.\n'
             'Revisiones del DEPS de ese commit. Generado por tools/licencias.py.' % DAWN[:8]]
    for path, repo, files in (('third_party/spirv-tools/src', 'KhronosGroup/SPIRV-Tools', ['LICENSE']),
                              ('third_party/spirv-headers/src', 'KhronosGroup/SPIRV-Headers', ['LICENSE']),
                              ('third_party/vulkan-headers/src', 'KhronosGroup/Vulkan-Headers', ['LICENSE.md']),
                              ('third_party/vulkan-utility-libraries/src', 'KhronosGroup/Vulkan-Utility-Libraries', ['LICENSE.md']),
                              ('third_party/abseil-cpp', 'abseil/abseil-cpp', ['LICENSE'])):
        m = re.search(r"'%s'.{0,400}?@'?\s*\+?\s*'?([0-9a-f]{40})" % re.escape(path), deps_txt, re.S)
        rev = m.group(1) if m else None
        print('dawn:', repo, rev)
        # La revisión de Abseil es de la copia de Chromium, que no está en GitHub: el texto es el de la
        # versión 20240722.0, la que enlaza aurora.
        ref = '20240722.0' if repo.startswith('abseil') else rev
        for f in files:
            url = '%s/%s/%s/%s' % (RAW, repo, ref, f)
            parts.append('=' * 90 + '\n%s (%s)\n%s\n' % (repo, rev, url) + '-' * 90 + '\n' + get(url).decode().strip())
    (out / 'Dawn-dependencias.txt').write_text('\n\n'.join(parts) + '\n', encoding='utf8', newline='\n')


main()
