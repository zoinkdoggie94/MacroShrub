"""Verify recorded acceptance evidence for the exact immutable build artifact."""
import hashlib
import json
import re
import sys
from pathlib import Path
from validate_package import validate,require

REQUIRED = {
    'windows-runtime','macos-intel-runtime','macos-arm64-runtime',
    'android32-runtime','android64-runtime','ios-enterprise-install',
    'ios-enterprise-level-entry-exit','ios-enterprise-suspend-resume',
    'cbf-subframe-record-replay','qolmod-cbf-coexistence',
    'dual-two-player-platformer','checkpoint-continuation','death-restart',
    'safe-mode-normal-platformer-bests','safe-mode-rewards-coins-stats',
    'safe-mode-verification-leaderboards','safe-mode-mid-attempt-toggle',
    'unassisted-progression-restoration','idle-performance','memory-lifetimes',
    'replay-desync-diagnostics','recording-speed-and-frame-step',
}

def check(artifact,evidence,run,tag):
    validate(artifact)
    report=json.loads(Path(evidence).read_text())
    build=json.loads(Path(run).read_text())
    require(build['conclusion']=='success','Required build workflow did not succeed')
    require(build['head_branch']=='main' and build['event'] in ('push','workflow_dispatch'),'Untrusted release build')
    require(report['commit']==build['head_sha'],'Acceptance applies to another source revision')
    require(report['artifact_sha256']==hashlib.sha256(Path(artifact).read_bytes()).hexdigest(),'Acceptance applies to another artifact')
    require(re.fullmatch(r'v[0-9]+\.[0-9]+\.[0-9]+(?:-[a-zA-Z0-9.]+)?',tag) is not None,'Invalid release tag')
    import zipfile
    with zipfile.ZipFile(artifact) as z:require(json.loads(z.read('mod.json'))['version']==tag,'Tag and package version differ')
    tests=report['tests']
    for name in REQUIRED:
        result=tests.get(name,{})
        require(result.get('result')=='pass',f'Missing runtime acceptance: {name}')
        require(all(isinstance(result.get(k),str) and result[k].strip() for k in ('tester','device','date','evidence')),f'Incomplete runtime evidence: {name}')
    print(build['head_sha'])

if __name__=='__main__':
    check(*sys.argv[1:])
