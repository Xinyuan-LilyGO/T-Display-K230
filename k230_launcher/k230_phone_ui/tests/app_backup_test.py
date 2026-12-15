#!/usr/bin/env python3
"""Round trip, corruption, traversal, symlink and rollback of real backup code."""
import hashlib, pathlib, struct, subprocess, sys, tempfile
exe=sys.argv[1]
def run(action,root,archive,ok=True):
    r=subprocess.run([exe,action,str(root),str(archive)])
    assert (r.returncode==0)==ok,(action,r.returncode)
def entry(name,data):
    name=name.encode();return struct.pack('<IQ',len(name),len(data))+name+hashlib.sha256(data).digest()+data
def make(path,*entries):path.write_bytes(b'K230B001'+b''.join(entries)+b'\0'*4)
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d);source=p/'source';clean=p/'clean';source.mkdir();clean.mkdir()
    content={'.config/k230_phone_ui/settings.conf':b'locale=en\n',
             'app-data/home_assistant.json':b'{"token":"fixture-only"}',
             '.config/k230_phone_ui/online_music.bin':bytes(range(256)),
             'nes/homebrew.nes':b'NES\x1a'+bytes(100000),
             'gameboy/homebrew.gb':bytes(65536),'gameboy/homebrew.sav':b'save',
             '.k230_phone_audio_volume':b'30'}
    for name,data in content.items():
        f=source/name;f.parent.mkdir(parents=True,exist_ok=True);f.write_bytes(data)
    archive=p/'backup';run('export',source,archive);run('import',clean,archive)
    for name,data in content.items():
        assert (clean/name).read_bytes()==data
        assert (clean/name).stat().st_mode&0o777==0o600
    # Restore replaces existing files and keeps unrelated data.
    (clean/'nes/unrelated').write_bytes(b'keep');(clean/'nes/homebrew.nes').write_bytes(b'old')
    run('import',clean,archive);assert (clean/'nes/unrelated').read_bytes()==b'keep'
    bad=p/'bad';raw=bytearray(archive.read_bytes());raw[-8]^=255;bad.write_bytes(raw)
    before={f.relative_to(clean):f.read_bytes() for f in clean.rglob('*') if f.is_file()}
    run('import',clean,bad,False)
    assert before=={f.relative_to(clean):f.read_bytes() for f in clean.rglob('*') if f.is_file()}
    for payload in [entry('../escaped',b'x'),entry('nes/../../escaped',b'x'),
                    entry('/tmp/escaped',b'x'),entry('nes/a',b'1')+entry('nes/a',b'2')]:
        make(bad,payload);run('import',clean,bad,False)
    bad.write_bytes(archive.read_bytes()[:-5]);run('import',clean,bad,False)
    bad.write_bytes(archive.read_bytes()+b'trailing');run('import',clean,bad,False)
    # Existing symlink must never be followed; previous replacements roll back.
    outside=p/'outside';outside.write_bytes(b'protected');(clean/'nes/link').symlink_to(outside)
    make(bad,entry('nes/link',b'bad'),entry('nes/homebrew.nes',b'new'))
    run('import',clean,bad,False);assert outside.read_bytes()==b'protected'
    assert (clean/'nes/homebrew.nes').read_bytes()==content['nes/homebrew.nes']
    # Linked parents and linked export sources are rejected.
    (clean/'linked').symlink_to(p);(clean/'nes/sub').symlink_to(p)
    make(bad,entry('nes/sub/escaped',b'bad'));run('import',clean,bad,False)
    (source/'nes/link').symlink_to(outside);run('export',source,p/'unsafe',False)
print('PASS: clean restore, replacement, private modes, corruption/truncation/trailing, traversal, duplicates, symlinks, rollback')
