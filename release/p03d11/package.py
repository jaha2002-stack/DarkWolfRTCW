"""Package the user-accepted Windows binaries from DarkWolfRTCW run 49721095015."""
import argparse
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess
import tarfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
ACCEPTED_RUN = 49721095015
ARTIFACT_ID = 16962794544
ACCEPTED_COMMIT = '56dcff4b7538d1ff6c7944b142b38f3035504f92'
ACCEPTED_ARTIFACT_SHA = 'a42b9dcdaffc31bc0e8eea859ca5bf525d5d11709dba0f0c71f6d6a8fe59705c'
ACCEPTED_INDEX_SHA = '7cf4486eec21471cab6e1468ae63af13dc32a94a1e19e21e209ae9b6c03662f6'
TAG = 'darkwolf-p03d11-clean-production-20261216'
RUNTIME = {
    'WolfSP.exe', 'OpenAL32.dll', 'dxcompiler.dll', 'dxil.dll',
    'sl.common.dll', 'sl.interposer.dll',
    'main/cgamex64.dll', 'main/qagamex64.dll', 'main/uix64.dll',
}
LICENSES = {'licenses/streamline/3rd-party-licenses.md', 'licenses/streamline/license.txt'}
ACCEPTED_DIAGNOSTICS = {
    'collect-test-windows.ps1', 'run-p03-windows.ps1', 'RUN_P03_GEOMETRY.bat',
    'README-P03D11.txt', 'main/p03-geometry.cfg', 'main/dxr_lab_common.cfg', 'main/p01-common.cfg',
    'P03C_INTERMEDIATE_CLEAN.md', 'P03D1_SERVER_BRUSH_COVERAGE.md', 'P03D11_BRUSH_BUDGET.md',
}
RUN_NAME = 'DarkWolf_IceBridge_P03D11_Clean_Production_Win64'
SOURCE_NAME = 'DarkWolf_IceBridge_P03D11_Exact_Source'
LAUNCHER = 'RUN_DARKWOLF_P03D11_CLEAN.bat'
PRODUCTION_MANIFEST = 'PRODUCTION-MANIFEST.json'
GENERATED_TOOL = 'src/extractfuncs/extractfuncs.exe'
SOURCE_PATHS = [
    'src', 'scripts', 'source-overrides', 'patches', 'docs', 'test-cfgs', 'readme.md',
    '.github/workflows/darkwolf-p03d11.yml', 'main/dxr_lab_common.cfg',
]


def digest(data):
    return hashlib.sha256(data).hexdigest()


def index(files):
    return ''.join(f'{digest(data)}  {name}\n' for name, data in sorted(files.items())).encode()


def accepted_files(artifact):
    files = {
        file.relative_to(artifact).as_posix(): file.read_bytes()
        for file in artifact.rglob('*') if file.is_file()
    }
    assert set(files) == RUNTIME | LICENSES | ACCEPTED_DIAGNOSTICS | {'BUILD-MANIFEST.json', 'SHA256SUMS.txt'}
    accepted_index = files.pop('SHA256SUMS.txt')
    assert digest(accepted_index) == ACCEPTED_INDEX_SHA
    calculated = {line.split('  ', 1)[1]: line.split('  ', 1)[0]
                  for line in index(files).decode().splitlines()}
    listed = {name: sha for sha, name in
              (line.split('  ', 1) for line in accepted_index.decode().splitlines())}
    assert listed == calculated
    return files


def checkout_sources():
    archive = subprocess.check_output(
        ['git', 'archive', '--format=tar', ACCEPTED_COMMIT, '--', *SOURCE_PATHS], cwd=REPO)
    with tarfile.open(fileobj=io.BytesIO(archive), mode='r:') as tar:
        files = {}
        for entry in tar:
            if entry.isdir():
                continue
            assert entry.isfile() and not entry.issparse(), entry.name
            path = PurePosixPath(entry.name)
            assert not path.is_absolute() and '..' not in path.parts
            assert path.suffix.lower() not in {'.pk3', '.pk4', '.bsp', '.svg', '.pdb', '.log'}
            if entry.name != GENERATED_TOOL:
                files[entry.name] = tar.extractfile(entry).read()
    return files


def crlf(data):
    return data.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')


def verify_source(files, build):
    verified = {}
    for name, sha in build['materializedSources'].items():
        if name == GENERATED_TOOL:
            continue
        data = files[name]
        checked_out = crlf(data)
        if name.endswith('.vcxproj'):
            # Reproduce the two CI materialization steps from build-windows-clean-release.ps1.
            converted = re.sub(rb'v145', b'v143', checked_out, flags=re.I)
            if converted != checked_out:
                converted += b'\r\n'
            if name == 'src/wolf.vcxproj':
                project = rb'\s*<ProjectReference Include="tools\\radiant\\Radiant\.vcxproj">.*?</ProjectReference>'
                updated, removals = re.subn(project, b'', converted, flags=re.S)
                if removals:
                    converted = updated + b'\r\n'
            checked_out = converted
        assert sha in {digest(data), digest(checked_out)}, name
        verified[name] = sha
    chunks = re.findall(rb'R"DXRHLSL\((.*?)\)DXRHLSL"', crlf(files['src/opengl/gl_d3d12raylight.cpp']), re.S)
    assert len(chunks) == 9
    assert digest(b''.join(chunks)) == build['hlsl']['hlslSha256']
    return verified


def verify_windows_binary(name, data):
    assert data[:2] == b'MZ'
    offset, = struct.unpack_from('<I', data, 0x3c)
    assert data[offset:offset + 4] == b'PE\0\0'
    machine, = struct.unpack_from('<H', data, offset + 4)
    flags, format_ = struct.unpack_from('<HH', data, offset + 22)
    assert (machine, format_) == (0x8664, 0x20b), name
    assert bool(flags & 0x2000) == name.lower().endswith('.dll'), name


def write_zip(destination, files, root):
    with ZipFile(destination, 'w') as archive:
        for name, data in sorted(files.items()):
            info = ZipInfo(f'{root}/{name}', (2026, 12, 16, 0, 0, 0))
            info.compress_type = ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            archive.writestr(info, data, compresslevel=9)
    with ZipFile(destination) as archive:
        assert {item.filename for item in archive.infolist()} == {f'{root}/{name}' for name in files}
        assert archive.testzip() is None
        assert all(archive.read(f'{root}/{name}') == data for name, data in files.items())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('accepted', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--promotion-run', required=True, type=int)
    parser.add_argument('--promotion-commit', required=True)
    args = parser.parse_args()

    accepted = accepted_files(args.accepted)
    build = json.loads(accepted['BUILD-MANIFEST.json'])
    assert (build['stage'], build['commit'], build['architecture'], build['configuration']) == (
        'P03D11', ACCEPTED_COMMIT, 'x64', 'Release')
    assert b'set dw_p03Offscreen 2' in accepted['main/p03-geometry.cfg'].splitlines()
    for name in RUNTIME:
        verify_windows_binary(name, accepted[name])
    sources = checkout_sources()
    verified_sources = verify_source(sources, build)

    args.output.mkdir()
    sources['BUILD-MANIFEST-ACCEPTED.json'] = accepted['BUILD-MANIFEST.json']
    sources['SOURCE-README_RU.md'] = (HERE / 'SOURCE-README_RU.md').read_bytes()
    sources['SHA256SUMS.txt'] = index(sources)
    source_zip = args.output / f'{SOURCE_NAME}.zip'
    write_zip(source_zip, sources, SOURCE_NAME)

    launcher = (HERE / LAUNCHER).read_bytes().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    assert b'+set dw_p03Offscreen 2' in launcher
    assert not re.search(rb'\bpowershell\b|spdevmap|collect-test|\bset logfile 2', launcher, re.I)
    manifest = {
        'status': 'CLEAN_PRODUCTION',
        'tag': TAG,
        'promotion_run': args.promotion_run,
        'promotion_commit': args.promotion_commit,
        'user_acceptance': 'Accepted by the owner after playing the Windows artifact from Run 49721095015.',
        'accepted_build_run': ACCEPTED_RUN,
        'accepted_build_commit': ACCEPTED_COMMIT,
        'accepted_artifact_id': ARTIFACT_ID,
        'accepted_artifact_sha256': ACCEPTED_ARTIFACT_SHA,
        'accepted_index_sha256': ACCEPTED_INDEX_SHA,
        'runtime_recompiled': False,
        'original_win64_files_sha256': {name: digest(accepted[name]) for name in sorted(RUNTIME)},
        'launcher': LAUNCHER,
        'launcher_settings': {'dw_p03Offscreen': 2, 'developer': 0, 'logfile': 0, 'cg_dwSmokeTrace': 0},
        'launcher_home_directory': 'DarkWolf_P03D11_Home',
        'verified_materialized_source_count': len(verified_sources),
        'runtime_hlsl_sha256': build['hlsl']['hlslSha256'],
        'exact_source_file': source_zip.name,
        'exact_source_sha256': digest(source_zip.read_bytes()),
        'platform': 'Windows x64',
    }
    report = (HERE / 'README_RU.md').read_bytes()
    files = {
        **{name: accepted[name] for name in RUNTIME | LICENSES},
        LAUNCHER: launcher,
        'README_RU.md': report,
        'docs/BUILD-MANIFEST-ACCEPTED.json': accepted['BUILD-MANIFEST.json'],
        PRODUCTION_MANIFEST: (json.dumps(manifest, indent=2) + '\n').encode(),
    }
    assert files.keys().isdisjoint(ACCEPTED_DIAGNOSTICS)
    files['SHA256SUMS.txt'] = index(files)
    write_zip(args.output / f'{RUN_NAME}.zip', files, RUN_NAME)
    (args.output / PRODUCTION_MANIFEST).write_bytes(files[PRODUCTION_MANIFEST])
    (args.output / 'RELEASE_NOTES_RU.md').write_bytes(report)
    (args.output / 'SHA256SUMS.txt').write_bytes(index({p.name: p.read_bytes() for p in args.output.iterdir()}))
    print(f'PASS: {len(RUNTIME)} byte-identical Win64 binaries, {len(verified_sources)} build input hashes, '
          'nine pinned HLSL chunks and both ZIPs.')


if __name__ == '__main__':
    main()
