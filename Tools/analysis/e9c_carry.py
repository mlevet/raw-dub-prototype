"""Accent carry-over diagnostic for E9b pattern B: accent envelope gated at the note end vs running to the end of the array (the E9/E9b scripts). e9c_carry.py E2DIR"""
import sys, numpy as np
import os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import e6_lib as L, e9b_patterns as E
from e9b_patterns import *
S=sys.argv[1]   # E2 directory (mapM5.npy)
L.load_m5(S); A,_=L.A_ref()
pat=PATTERNS['B_mechanical_syncopation']
def build2(tau, gate):
    n=int((BARS*16*STEP+1.2)*SR); P=L.const(n,f0=TUNE,**pat['base']); env=np.zeros(n); notes=[]
    for bar,st,semi,ln,ac in pat['notes']:
        on=((bar-1)*16+st)*STEP; a=int(on*SR); b=int((on+ln*STEP)*SR)
        P['f0'][a:]=f0_of(semi); e=np.ones(b-a); na=int(.003*SR); nr=min(int(.08*SR),(b-a)//2)
        e[:na]=.5-.5*np.cos(np.pi*np.arange(na)/na); e[-nr:]*=.5+.5*np.cos(np.pi*np.arange(nr)/nr); env[a:b]=e; notes.append((a,b,ac))
        if ac:
            d=np.zeros(n); end=b if gate else n
            d[a:end]=np.exp(-np.arange(end-a)/SR/tau)
            for k,v in ACC[ac].items(): P[k]=P[k]+v*d
    return P,env,notes
def bright(y,a,b):
    x=y[a:b]; X=np.abs(np.fft.rfft(x*np.hanning(len(x)),1<<15))**2; fr=np.fft.rfftfreq(1<<15,1/SR)
    return 10*np.log10(X[(fr>200)&(fr<5000)].sum()/X[fr>20].sum()+1e-20)
res={}
for tn,tau in (('short',.15),('long',.6)):
  for gate in (False,True):
    P,env,notes=build2(tau,gate); y=L.render(P,A,lock='corr',comp=True,focus='vps_full',os_=8,nquad=512)['y']*env
    res[(tn,gate)]=(y,notes)
y,notes=res[('long',False)]
print('accent notes (bar,step): starts; residual accent weight at each later note onset, tau .6 / .15, for the two B accents:')
for i,(a,b,ac) in enumerate(notes):
    if ac: print('  accent note',i,'start %.2f s'%(a/SR))
acc_idx=[i for i,(a,b,ac) in enumerate(notes) if ac]
print('note  start   resid exp(-dt/tau) long/short   bright dB: not-gated long | gated long | not-gated short | gated short   (200-5k Hz re total, first 100 ms of the note)')
for i,(a,b,ac) in enumerate(notes):
    prev=[j for j in acc_idx if j<=i]
    if not prev: continue
    j=prev[-1]; dt=(a-notes[j][0])/SR
    row=[bright(res[k][0],a+int(.01*SR),a+int(.11*SR)) for k in (('long',False),('long',True),('short',False),('short',True))]
    print(f'{i:3d}  {a/SR:6.2f}  {np.exp(-dt/.6):5.2f} / {np.exp(-dt/.15):5.2f}   '+'  '.join(f'{v:7.1f}' for v in row)+('   <- accent' if ac else ''))
