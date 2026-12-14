import json
L=dict(
 sections=[['PROGRAM',38,52,384,336],['AMP ENVELOPE',438,52,272,160],['KEYBOARD',438,220,272,168],
           ['FILTER',726,52,160,160],['REVERB',726,220,160,168],['DELAY',902,52,244,160],['OUTPUT',902,220,244,168]],
 knobs=[dict(p='kAttack',x=482,y=128,r=21,label='ATTACK',rel=1),dict(p='kDecay',x=546,y=128,r=21,label='DECAY',rel=1),
        dict(p='kSustain',x=610,y=128,r=21,label='SUSTAIN',rel=1),dict(p='kRelease',x=674,y=128,r=21,label='RELEASE',rel=1),
        dict(p='kVelocity',x=486,y=300,r=21,label='VEL SENS',rel=1),
        dict(p='kCutoff',x=772,y=126,r=27,label='FREQ',rel=1),dict(p='kResonance',x=848,y=130,r=19,label='RESONANCE',rel=0),
        dict(p='kReverbAmt',x=768,y=300,r=21,label='AMOUNT',rel=0),dict(p='kReverbSize',x=846,y=300,r=21,label='SIZE',rel=0),
        dict(p='kDelayAmt',x=948,y=128,r=21,label='AMOUNT',rel=0),dict(p='kDelayTime',x=1024,y=128,r=21,label='TIME',rel=0),
        dict(p='kDelayFb',x=1100,y=128,r=21,label='FEEDBACK',rel=0),
        dict(p='kVolume',x=960,y=298,r=28,label='VOLUME',rel=0)],
 windows=[[54,78,126,64],[192,78,214,64],[54,282,352,92],[1046,256,72,100]],
 labels=[dict(s='PROGRAM',x=117,y=162,sz=9.5),dict(s='BANK',x=299,y=161,sz=9.5),
         dict(s='OCTAVE SHIFT',x=623,y=272,sz=9.5),
         dict(s='−2',x=603,y=326,sz=7.5,alpha=.85),dict(s='−1',x=613,y=326,sz=7.5,alpha=.85),dict(s='0',x=623,y=326,sz=7.5,alpha=.85),dict(s='+1',x=633,y=326,sz=7.5,alpha=.85),dict(s='+2',x=643,y=326,sz=7.5,alpha=.85),
         dict(s='MOD WHEEL → VIBRATO   ·   SUSTAIN PEDAL',x=574,y=364,sz=8.5,alpha=.8),
         dict(s='L',x=1068,y=368,sz=8.5),dict(s='R',x=1096,y=368,sz=8.5),
         dict(s='KEY MAP',x=60,y=278,sz=0.01,alpha=0)])
json.dump(L,open('layout.json','w'))
# C++ header
pm=[]
for k in L['knobs']: pm.append('    { %s, %d, %d, %d, %s, "%s" },'%(k['p'],k['x'],k['y'],k['r'],'true' if k['rel'] else 'false',k['label']))
open('../plugin/Layout.hpp','w').write('#pragma once\nstruct KnobDef { int param, x, y, r; bool rel; const char* label; };\nstatic const KnobDef kKnobs[] = {\n'+'\n'.join(pm)+'\n};\nstatic const int kNumKnobs = %d;\n'%len(pm))
