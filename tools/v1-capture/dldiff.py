#!/usr/bin/env python3
"""Command-level diff of two DrawList text dumps (tests/snapshot/v1/<name>.dl vs the <name>-v2.dl a failing snapshot test
writes into the build artifacts folder). Usage: dldiff.py v1.dl v2.dl"""
import sys,difflib
def rd(p):
    out=[]
    for l in open(p):
        if l.startswith('#'): continue
        p_=l.split()
        if p_[0]=='T':
            t=bytes.fromhex(p_[6]).decode('utf-8','replace') if len(p_)>6 else ''
            l=' '.join(p_[:6])+' "'+t+'"'
        out.append(l.rstrip())
    return out
a=rd(sys.argv[1]); b=rd(sys.argv[2])
print(len(a),len(b))
for l in difflib.unified_diff(a,b,'v1','v2',n=1,lineterm=''):
    print(l)
