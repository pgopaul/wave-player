import cairocffi as cairo, math, random, json
S=2; W,H=1180,400
surf=cairo.ImageSurface(cairo.FORMAT_ARGB32,W*S,H*S); c=cairo.Context(surf); c.scale(S,S)
def rr(x,y,w,h,r):
    c.new_sub_path(); c.arc(x+w-r,y+r,r,-math.pi/2,0); c.arc(x+w-r,y+h-r,r,0,math.pi/2); c.arc(x+r,y+h-r,r,math.pi/2,math.pi); c.arc(x+r,y+r,r,math.pi,1.5*math.pi); c.close_path()
# body
g=cairo.LinearGradient(0,0,0,H); g.add_color_stop_rgb(0,0.84,0.10,0.12); g.add_color_stop_rgb(0.5,0.79,0.08,0.10); g.add_color_stop_rgb(1,0.66,0.05,0.07)
rr(0,0,W,H,10); c.set_source(g); c.fill()
# fine brushed texture
random.seed(3)
for i in range(0,H*2):
    y=i/2; a=random.uniform(0,0.035)
    c.set_source_rgba(1,1,1,a) if random.random()<0.5 else c.set_source_rgba(0,0,0,a)
    c.rectangle(22,y,W-44,0.5); c.fill()
# end cheeks
for x0 in (0,W-22):
    g=cairo.LinearGradient(x0,0,x0+22,0)
    if x0==0: g.add_color_stop_rgb(0,0.10,0.10,0.11); g.add_color_stop_rgb(0.7,0.20,0.20,0.21); g.add_color_stop_rgb(1,0.08,0.08,0.08)
    else: g.add_color_stop_rgb(0,0.08,0.08,0.08); g.add_color_stop_rgb(0.3,0.20,0.20,0.21); g.add_color_stop_rgb(1,0.10,0.10,0.11)
    c.save(); rr(0,0,W,H,10); c.clip(); c.rectangle(x0,0,22,H); c.set_source(g); c.fill(); c.restore()
# top highlight & bottom shadow lip
c.rectangle(22,0,W-44,1.2); c.set_source_rgba(1,1,1,0.25); c.fill()
c.rectangle(22,H-14,W-44,14); g=cairo.LinearGradient(0,H-14,0,H); g.add_color_stop_rgba(0,0,0,0,0.0); g.add_color_stop_rgba(1,0,0,0,0.35); c.set_source(g); c.fill()

WHITE=(0.96,0.95,0.93)
def font(sz,bold=True,narrow=True):
    c.select_font_face('Liberation Sans Narrow' if narrow else 'Liberation Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL); c.set_font_size(sz)
def text(s,x,y,sz=10,align='c',bold=True,narrow=True,col=WHITE,alpha=1):
    font(sz,bold,narrow); e=c.text_extents(s); xa=e[4]
    dx={'c':-xa/2,'l':0,'r':-xa}[align]
    c.move_to(x+dx,y); c.set_source_rgba(*col,alpha); c.show_text(s)
    return xa
def line(x1,y1,x2,y2,w=1.1,a=0.9):
    c.move_to(x1,y1); c.line_to(x2,y2); c.set_line_width(w); c.set_source_rgba(*WHITE,a); c.stroke()

# header
text('WAVE',40,33,24,'l',True,False)
font(24,True,False); wv=c.text_extents("WAVE ")[4]
text('PLAYER',40+wv,33,24,'l',False,False)
text('990 PROGRAMS  ·  8 BANKS  ·  SAMPLE PLAYBACK',W-40,31,10.5,'r',True,True,alpha=0.85)
line(34,44,W-34,44,1.4,0.95)

L=json.load(open('layout.json'))
def section(name,x,y,w,h):
    # Nord-ish: title in a white tab, frame lines left/top
    font(10.5); e=c.text_extents(name)
    tw=e[4]+14
    rr(x,y,tw,15,2); c.set_source_rgba(*WHITE,0.95); c.fill()
    c.move_to(x+7,y+11); c.set_source_rgb(0.72,0.07,0.09); c.show_text(name)
    line(x+tw+4,y+7.5,x+w,y+7.5,1.0,0.8)
    line(x,y+15,x,y+h,1.0,0.35)
for s in L['sections']: section(*s)

# knob scales + labels
for k in L['knobs']:
    x,y,r,lab,rel=k['x'],k['y'],k['r'],k['label'],k['rel']
    # drop shadow well
    g=cairo.RadialGradient(x,y+2,r*0.8,x,y+2,r+7); g.add_color_stop_rgba(0,0,0,0,0.45); g.add_color_stop_rgba(1,0,0,0,0)
    c.arc(x,y+2,r+7,0,2*math.pi); c.set_source(g); c.fill()
    for i in range(11):
        a=math.radians(-135+27*i)-math.pi/2
        big=(i in (0,10)) or (rel and i==5)
        r1=r+4; r2=r+(9 if big else 6.5)
        c.move_to(x+math.cos(a)*r1,y+math.sin(a)*r1); c.line_to(x+math.cos(a)*r2,y+math.sin(a)*r2)
        c.set_line_width(1.6 if big else 1.0); c.set_source_rgba(*WHITE,0.95 if big else 0.75); c.stroke()
    if False:
        text('−',x-r-8,y+r+8,10,'c'); text('+',x+r+8,y+r+8,10,'c')
    text(lab,x,y+r+21,10,'c')

# fixed labels
for t in L['labels']: text(t['s'],t['x'],t['y'],t.get('sz',10),t.get('a','c'),t.get('b',True),True,alpha=t.get('alpha',1))
# display windows (black recessed)
for (x,y,w,h) in L['windows']:
    rr(x-2,y-2,w+4,h+4,5); c.set_source_rgba(0,0,0,0.35); c.fill()
    rr(x,y,w,h,4); g=cairo.LinearGradient(0,y,0,y+h); g.add_color_stop_rgb(0,0.03,0.03,0.03); g.add_color_stop_rgb(1,0.07,0.07,0.07); c.set_source(g); c.fill()
    rr(x,y,w,h,4); c.set_source_rgba(1,1,1,0.12); c.set_line_width(1); c.stroke()
surf.write_to_png('panel.png')
print('ok')
