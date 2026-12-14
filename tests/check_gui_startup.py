#!/usr/bin/env python3
"""Detect editor startup crashes in an existing graphical session.

This is a process-lifetime smoke check, not an interactive UI or audio test.
Each invocation launches its own editor, opens a read-only fixture and stops
that test process after the observation interval. No user instance is touched.
"""
import argparse
import json
import os
from pathlib import Path
import signal
import subprocess
import sys


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app',required=True,type=Path)
    parser.add_argument('--fixture',required=True,type=Path)
    parser.add_argument('--seconds',type=float,default=5)
    parser.add_argument('--report',type=Path)
    args=parser.parse_args()
    if not 1<=args.seconds<=30:parser.error('--seconds must be between 1 and 30')
    app=args.app.resolve(strict=True);fixture=args.fixture.resolve(strict=True)
    env=os.environ.copy();env['LC_ALL']='C';env['LANG']='C'
    process=subprocess.Popen([str(app),str(fixture)],env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    try:
        out,err=process.communicate(timeout=args.seconds)
    except subprocess.TimeoutExpired:
        # Only the fresh, unedited instance created above is terminated.
        process.terminate()
        try:out,err=process.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill();out,err=process.communicate(timeout=5)
        allowed={0,1} if os.name=='nt' else {0,-signal.SIGTERM,-signal.SIGKILL}
        if process.returncode not in allowed:
            raise RuntimeError(f'Editor crashed during startup: {process.returncode}\n'+err.decode(errors='replace'))
    else:
        raise RuntimeError(f'Editor exited before startup observation completed: {process.returncode}\n'+err.decode(errors='replace'))
    report={'status':'passed','locale':'C','observation_seconds':args.seconds,
            'scope':'Process remained alive while opening the fixture; interactive UI and audio are not validated.',
            'stderr':err.decode(errors='replace')}
    if args.report:args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))


if __name__=='__main__':
    try:main()
    except Exception as error:print(str(error),file=sys.stderr);sys.exit(1)
