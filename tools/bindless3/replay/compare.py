import hashlib, re, sys
def lines(p):
    return open(p,'rb').read().split(b'\n')
ok=True
for f in range(4):
    a=lines('outA/frame%d.footprint'%f)
    b=lines('outB/frame%d.footprint'%f)
    if a and a[-1]==b'': a=a[:-1]
    if b and b[-1]==b'': b=b[:-1]
    ha=[hashlib.sha256(x).hexdigest() for x in a]
    hb=[hashlib.sha256(x).hexdigest() for x in b]
    same=(ha==hb)
    print('frame %d: draws %d/%d per-draw sha %s aggregate %s' % (f,len(a),len(b),'SAME' if same else 'DIFF',
          'SAME' if hashlib.sha256(b'\n'.join(a)).digest()==hashlib.sha256(b'\n'.join(b)).digest() else 'DIFF'))
    print('   base sha256 file %s' % hashlib.sha256(b'\n'.join(a)).hexdigest())
    print('   bind sha256 file %s' % hashlib.sha256(b'\n'.join(b)).hexdigest())
    if not same:
        ok=False
        for i,(x,y) in enumerate(zip(a,b)):
            if hashlib.sha256(x).digest()!=hashlib.sha256(y).digest():
                print('   first diff draw %d\n     base %s\n     bind %s' % (i,x[:220],y[:220]))
                break
    # geometry reads: strip the firstInstance field (by design different)
    ra=[re.sub(rb'finst=\d+',b'finst=X',x) for x in lines('outA/frame%d.reads'%f)]
    rb=[re.sub(rb'finst=\d+',b'finst=X',x) for x in lines('outB/frame%d.reads'%f)]
    print('   draws order/geometry %s' % ('SAME' if ra==rb else 'DIFF'))
    if ra!=rb: ok=False
print('RESULT', 'PASS' if ok else 'FAIL')
sys.exit(0 if ok else 1)
