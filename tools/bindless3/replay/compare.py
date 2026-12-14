import hashlib, re, sys
def lines(p):
    return open(p,'rb').read().split(b'\n')
DA = sys.argv[1] if len(sys.argv) > 1 else 'outA'
DB = sys.argv[2] if len(sys.argv) > 2 else 'outB'
ok=True
for f in range(4):
    a=lines('%s/frame%d.footprint'%(DA,f))
    b=lines('%s/frame%d.footprint'%(DB,f))
    if a and a[-1]==b'': a=a[:-1]
    if b and b[-1]==b'': b=b[:-1]
    ha=[hashlib.sha256(x).hexdigest() for x in a]
    hb=[hashlib.sha256(x).hexdigest() for x in b]
    same=(ha==hb)
    print('frame %d: draws %d/%d per-draw sha %s aggregate %s' % (f,len(a),len(b),'SAME' if same else 'DIFF',
          'SAME' if hashlib.sha256(b'\n'.join(a)).digest()==hashlib.sha256(b'\n'.join(b)).digest() else 'DIFF'))
    print('   %s sha256 file %s' % (DA, hashlib.sha256(b'\n'.join(a)).hexdigest()))
    print('   %s sha256 file %s' % (DB, hashlib.sha256(b'\n'.join(b)).hexdigest()))
    if not same:
        ok=False
        for i,(x,y) in enumerate(zip(a,b)):
            if hashlib.sha256(x).digest()!=hashlib.sha256(y).digest():
                print('   first diff draw %d\n     %s %s\n     %s %s' % (i,DA,x[:220],DB,y[:220]))
                break
    # geometry reads: strip the firstInstance field (by design different)
    ra=[re.sub(rb'finst=\d+',b'finst=X',x) for x in lines('%s/frame%d.reads'%(DA,f))]
    rb=[re.sub(rb'finst=\d+',b'finst=X',x) for x in lines('%s/frame%d.reads'%(DB,f))]
    print('   draws order/geometry %s' % ('SAME' if ra==rb else 'DIFF'))
    if ra!=rb: ok=False
print('RESULT %s vs %s: %s' % (DA, DB, 'PASS' if ok else 'FAIL'))
sys.exit(0 if ok else 1)
