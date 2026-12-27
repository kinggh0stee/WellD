#!/usr/bin/env python3
"""Start-up of the 16 V loop supply from a weak cell (design change #32), in ngspice.

Usage:  python3 vloop_start.py     (needs ngspice on the PATH; about 5 minutes)

Models the whole path: cell and its resistance, protection, D5, Q16/R78, Q3 with
its gate delay R79/C47, L1 with saturation, MT3608B, D15, C20 and C22 with DC
bias (C20 is 10 uF 50 V since design change #33; the "old" runs leave it off), and
the RT9080 feeding +3V3. MT3608B and RT9080 are behavioural models built from
datasheet numbers (no maker's model exists); "noSS" means that the MT3608B has
no soft-start at all, the worst case. "duty" is its true maximum duty: the
datasheet gives only a minimum, 90 %, and a higher one is worse (#34).
The processor restarts at +3V3 = 2.51 V.
"""
import concurrent.futures as cf
import os
import re
import subprocess
import tempfile
# Whole start path in ngspice: cell, protection, Q16+R78 start path, Q3 with slow gate (R79, C47), L1, MT3608B (behavioural), D15, C22, RT9080
T='''* WellD start circuit {name}
.model AO3401 PMOS(LEVEL=1 VTO=-0.9 KP=20 RD=16m RS=10m CGSO=0 CGDO=0 LAMBDA=0.02)
.model AO3400 NMOS(LEVEL=1 VTO=1.05 KP=60 RD=8m RS=5m LAMBDA=0.02)
.model DBODY D(IS=1e-12 N=1.1 RS=30m)
.model MBRA340 D(IS=9e-6 N=1.0 RS=45m CJO=480p VJ=0.4 M=0.45 BV=40 IBV=1m EG=0.69 XTI=2)
Voc oc 0 {ocv}
Rcell oc n1 {rcell}
Lcell n1 n2 60n
Rpath n2 raw 0.09
Vbat raw rawm 0
MD5 rawm d5g vbat vbat AO3401 W=0.75 L=1
DD5 rawm vbat DBODY
R31 d5g 0 10k
.subckt mlcc a b PARAMS: C=8u
R1 a x 4m
L1 x y 1.2n
C1 y b {{C}}
.ends
XC16 vbat 0 mlcc PARAMS: C=6u
XC18 vbat 0 mlcc PARAMS: C=6u
XC29 vbat 0 mlcc PARAMS: C=6u
Rpl vbat vb8 2m
XC19 vb8 0 mlcc PARAMS: C=6u
Ven en 0 PWL(0 0 20u 0 20.1u 3.3)
Rg4 en g4 40
MQ4 on g4 0 0 AO3400 W=1 L=1
Cg4 g4 0 630p
R29 on vb8 100k
{start}
* L1 with saturation
Rdcr lin la 90m
Bflux 0 phi I=V(la,sw)*1e6
Cphi phi 0 1
Rphi phi 0 1e9
Vil la lb 0
BL1 lb sw I=(V(phi)*1u/3.8u)*(1+0.43*min((V(phi)*1u/(3.8u*2*0.77))^2,3))
Ssw sw 0 gate 0 SWN
.model SWN SW(VT=0.5 VH=0.1 RON=80m ROFF=1e7)
Csw sw 0 60p
Rsn sw sn 20
Csn sn 0 100p
D15 sw vloop MBRA340
Rc22 vloop c22 4m
C22 c22 0 Q='1.1e-05*14*atan(V(c22)/14)'
{c20}
R23 vloop fb 1.91meg
R24 fb 0 75k
Cfb fb 0 4p
Bld vloop 0 I=2*max(V(vloop)-0.7,0)/15k+{iload}*min(max((V(vloop)-8)/2,0),1)
Vref ref 0 PWL(0 0 20.1u 0 {tsse} 0.6)
Bea 0 vc I=min(max(120u*(V(ref)-V(fb)),-15u),15u)
Rcc vc vcx 60k
Ccc vcx 0 220p
Cc2 vc 0 4p
Rcl vc 0 20meg
Bclamp vc 0 I=(V(vc)>1.0 ? (V(vc)-1.0)*1m : 0)+(V(vc)<0 ? V(vc)*1m : 0)
Vclk clk 0 PULSE(0 1 20.1u 5n 5n 40n 833n)
Vmax dm 0 PULSE(0 1 {tdm}u 5n 5n 40n 833n)
Bcmp cmp 0 V=((i(Vil)>V(vc)*4 && V(gate)>0.5) || V(dm)>0.5 || V(vc)<0.03 || V(en)<1.5 || V(vb8)<2.3) ? 1 : 0
Rcmp cmp cmpf 100
Ccmp cmpf 0 100p
Aadc [clk cmpf] [dclk drst] adcb
.model adcb adc_bridge(in_low=0.4 in_high=0.6)
Apu one pu
.model pu d_pullup
Adff one dclk NULL drst dq NULL ff
.model ff d_dff(clk_delay=1n reset_delay=1n ic=0 set_delay=1n)
Adac [dq] [gate] dacb
.model dacb dac_bridge(out_low=0 out_high=1 t_rise=3n t_fall=3n)
Blgt lgt 0 V=min(max((3.3-V(v33))*200,1e-6),1)
Rlg lgt lg 1k
Clg lg 0 5n
Bldo vbat v33 I=V(vbat,v33)*2*V(lg)
Dbody v33 vbat DBODY
XC41 v33 0 mlcc PARAMS: C=6u
XC15 v33 0 mlcc PARAMS: C=6u
C12 v33 0 0.9u
Iesp v33 0 0.04
.ic V(vloop)=0.6 V(c22)=0.6 {ic20} V(dq)=0
.options reltol=2e-3 abstol=1e-9 vntol=1e-5 method=gear maxord=2 itl4=100
.tran 50n {tstop} 0 200n
.control
run
meas tran v3min MIN v(v33) from=20u
meas tran vbmin MIN v(vbat) from=20u
meas tran ibpk MAX i(Vbat) from=20u
meas tran vlmax MAX v(vloop) from=20u
meas tran tup WHEN v(vloop)=15.1 rise=1
meas tran vlend FIND v(vloop) at={tm}
quit
.endc
.end
'''
OLD='''Rgx on q3gi 1
MQ3 lin q3gi vb8 vb8 AO3401 W=1 L=1
Cgs3 q3gi vb8 590p
Cgd3 q3gi lin 55p
DQ3 lin vb8 DBODY'''
NEW='''MQ16 s16 on vb8 vb8 AO3401 W=1 L=1
Cgs16 on vb8 590p
Cgd16 on s16 55p
DQ16 s16 vb8 DBODY
R78 s16 lin 2.2
R79 on q3g 330k
C47 q3g vb8 200n
MQ3 lin q3g vb8 vb8 AO3401 W=1 L=1
Cgs3 q3g vb8 590p
Cgd3 q3g lin 55p
DQ3 lin vb8 DBODY'''
C20="Rc20 vloop c20n 4m\nC20 c20n 0 Q='1e-05*28*atan(V(c20n)/28)'"   # 10 uF 50 V X7R 1210, about 7.5 uF at 16 V
def run(name,ocv=3.4,rcell=.25,start=NEW,tss=1e-7,iload=.022,tstop=5e-3,c20=C20,duty=.912):
    tdm=round(20.1+(duty-.012)*.833,4)   # the comparator and SW edge add 1.2 % on-time (measured)
    s=T.format(name=name,ocv=ocv,rcell=rcell,start=start,iload=iload,tstop=tstop,tdm=tdm,tm=tstop*.99,tsse=20.1e-6+tss,c20=c20,ic20='V(c20n)=0.6' if c20 else '')
    open(name+'.cir','w').write(s)
    o=subprocess.run(['ngspice','-b',name+'.cir'],capture_output=True,text=True)
    r=dict(re.findall(r'^(\w+)\s*=\s*([-+0-9.eE]+)',o.stdout,re.M))
    print(name,{k:round(float(v),6) for k,v in r.items()} or (o.stdout+o.stderr)[-500:],flush=True)
os.chdir(tempfile.mkdtemp())
C={'old_noC20_noSS':dict(start=OLD,c20='',tstop=1e-3),'old_noC20_SS1ms':dict(start=OLD,c20='',tss=1e-3,tstop=1.5e-3),'new_noSS':dict(),'new_SS1ms':dict(tss=1e-3),
 'new_noSS_3V2':dict(ocv=3.2),'new_noSS_good4V2':dict(ocv=4.2,rcell=.03),'new_long_2sensors':dict(iload=.044,tstop=30e-3),
 'new_long_3V2':dict(ocv=3.2,tstop=30e-3),'new_long_3V2_95pc':dict(ocv=3.2,duty=.95,tstop=30e-3)}
with cf.ThreadPoolExecutor(3) as ex:list(ex.map(lambda k:run(k,**C[k]),C))
