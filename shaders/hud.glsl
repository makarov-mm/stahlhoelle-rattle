// The overlay: status bar, isometric map of the base, notices, the menu and the end of the level.
// Written without out-parameters and swizzles, so that the same text can be run on the CPU to check it.
#include "typeface.h"
// Sixteen by eight dots for each weapon, two rows to a component, the left-most dot in the top bit.
const uvec4 arms[8] = uvec4[](
    uvec4(0x001c003eu,0x007e00fcu,0x01c00380u,0x07000e00u), // axe
    uvec4(0x00000000u,0x7ffeffffu,0xf3c0e180u,0xc0000000u), // shotgun
    uvec4(0x00007ffeu,0xffff7ffeu,0xfffff3c0u,0xe180c000u), // super shotgun
    uvec4(0x000007feu,0x0e00ffffu,0xffff0e00u,0x07fe0c00u), // nailgun
    uvec4(0x0ffe0ffeu,0x1800ffffu,0xffff1800u,0x0ffe0ffeu), // super nailgun
    uvec4(0x00000ffcu,0x1ffefffdu,0xfffd1ffeu,0x0f3c0600u), // grenade launcher
    uvec4(0xc003ffffu,0xffffffffu,0xc1830180u,0x03800000u), // rocket launcher
    uvec4(0x003800e0u,0xfecfffe0u,0xffe0fecfu,0x00e00038u)  // thunderbolt
);
bool rect(vec2 p,vec2 origin,vec2 size) { vec2 q=p-origin;return q.x>=0.&&q.y>=0.&&q.x<size.x&&q.y<size.y; }
int rowLength(int row) { return int(hud.lengths[row/4][row%4]); }
// Whether dot `g` of text row `row` is inked. A character takes eight dots, the eighth being the gap.
bool inked(ivec2 g,int row) {
    // Unsigned bounds also reject negative neighbours. Keep the repeated glyph lookup
    // compact, as compilers inline it for every edge of every text row.
    uvec2 dotPos=uvec2(g);
    uint column=dotPos.x%8u;
    if(any(greaterThanEqual(uvec3(dotPos,column),uvec3(uint(rowLength(row))*8u,7u,7u))))return false;
    uint j=dotPos.x/8u;
    uint ch=hud.text[uint(row)*kTextRowWords+j/4u][j%4u];
    uint index=ch-32u;
    uvec2 bits=heavy[index<uint(heavy.length())?index:0u];
    uint word=dotPos.y<4u?bits.x:bits.y;
    return ((word>>(31u-8u*(dotPos.y%4u)-column))&1u)!=0u;
}
// Text row `row` with its top left corner at `origin`, in dots of `scale` pixels. The letters are shaded from
// top to bottom, lit on their upper left edges, shaded on the lower right ones and outlined in black, like
// the numerals of a Doom status bar; `style` chooses the metal: 0 blood, 1 bronze, 2 steel, 3 verdigris,
// 4 dull bronze, 5 lead.
vec3 text(vec3 c,vec2 p,vec2 origin,int row,float scale,int style) {
    vec2 q=(p-origin)/scale;
    if(q.y<-1.||q.y>=8.||q.x<-1.||q.x>=float(rowLength(row))*8.+1.)return c;
    ivec2 g=ivec2(floor(q));
    if(inked(g,row)) {
        vec3 top=style==0?vec3(1.,.40,.22):style==1?vec3(1.,.80,.42):style==2?vec3(.88,.93,.93):style==3?vec3(.52,1.,.88):style==4?vec3(.56,.44,.27):vec3(.36,.36,.36);
        vec3 bottom=style==0?vec3(.46,.02,.01):style==1?vec3(.47,.23,.07):style==2?vec3(.36,.43,.47):style==3?vec3(.08,.46,.42):style==4?vec3(.24,.14,.06):vec3(.16,.16,.16);
        vec3 ink=mix(top,bottom,float(g.y)/6.);
        if(!inked(g+ivec2(0,-1),row)||!inked(g+ivec2(-1,0),row))ink=mix(ink,vec3(1.),.32);
        else if(!inked(g+ivec2(0,1),row)||!inked(g+ivec2(1,0),row))ink*=.6;
        return ink;
    }
    if(inked(g+ivec2(1,0),row)||inked(g+ivec2(-1,0),row)||inked(g+ivec2(0,1),row)||inked(g+ivec2(0,-1),row)||
       inked(g+ivec2(-1,-1),row))
        return mix(c,vec3(.016,.012,.01),.9);
    return c;
}
vec3 centred(vec3 c,vec2 p,float middle,float y,int row,float scale,int style) {
    return text(c,p,vec2(floor(middle-float(rowLength(row))*4.*scale),y),row,scale,style);
}
// A sunken panel with a bevelled rim.
vec3 panel(vec3 c,vec2 p,vec2 origin,vec2 size) {
    if(!rect(p,origin,size))return c;
    vec2 q=p-origin;
    vec3 fill=mix(c,vec3(.035,.03,.027),.88);
    if(q.y<1.||q.x<1.)return vec3(.30,.24,.17);
    if(q.y>=size.y-1.||q.x>=size.x-1.)return vec3(.012,.01,.009);
    return fill;
}
// ---- The weapons the player has, along the top: the key of each, its picture and its rounds ----
bool armDot(int weapon,ivec2 g) {
    if(g.x<0||g.y<0||g.x>15||g.y>7)return false;
    uint rows=arms[weapon][g.y/2];
    return ((rows>>uint((g.y%2==0?16:0)+15-g.x))&1u)!=0u;
}
const vec2 arsenalSlot=vec2(56.,36.);
vec3 arsenal(vec3 c,vec2 p,float middle) {
    const vec2 slot=arsenalSlot;
    vec2 origin=vec2(middle-slot.x*float(kWeapons)*.5,8.);
    if(!rect(p,origin,vec2(slot.x*float(kWeapons),slot.y)))return c;
    int i=int((p.x-origin.x)/slot.x);
    uint state=hud.arsenal[i/4][i%4];
    if(state==0u)return c;
    vec2 corner=origin+vec2(slot.x*float(i)+1.,0.);
    c=panel(c,p,corner,slot-vec2(2.,0.));
    vec2 q=p-corner;
    // The weapon in hand is framed in gold.
    if(state==3u&&(q.x<2.||q.y<2.||q.x>=slot.x-4.||q.y>=slot.y-2.))return vec3(1.,.74,.3);
    ivec2 g=ivec2(floor((q-vec2(17.,5.))/2.));
    if(armDot(i,g)) {
        vec3 metal=state==1u?vec3(.30):state==3u?vec3(1.,.80,.42):vec3(.78,.84,.86);
        metal*=1.-.45*float(g.y)/7.;
        if(!armDot(i,g+ivec2(0,-1)))metal=mix(metal,vec3(1.),.3);
        return metal;
    }
    if(armDot(i,g+ivec2(0,-1))||armDot(i,g+ivec2(-1,0))||armDot(i,g+ivec2(1,0))||armDot(i,g+ivec2(0,1)))return vec3(.016,.012,.01);
    c=text(c,p,corner+vec2(4.,4.),int(kKeyRow)+i,1.,state==1u?5:2);
    return text(c,p,corner+vec2(floor(slot.x*.5-1.)-float(rowLength(int(kRoundsRow)+i))*4.,25.),int(kRoundsRow)+i,1.,state==1u?5:state==3u?1:4);
}
float segDist(vec2 p,vec2 a,vec2 b){vec2 d=b-a;return length(p-a-d*clamp(dot(p-a,d)/max(.001,dot(d,d)),0.,1.));}

// ---- The 3D multi-floor map: perspective ray-cast rooms across stacked storeys (-1..+2) ----
bool inRect(vec2 p,vec4 r) {
    return p.x>=r.x && p.y>=r.y && p.x<=r.z && p.y<=r.w;
}
bool inRoom(vec2 p,vec4 hall,vec4 bay) { return inRect(p,hall)||inRect(p,bay); }

// Ray-box intersection against [bMin, bMax]. Returns vec2(tEnter, face): 0 top (+Y), 1 X-wall, 2 Z-wall, or -1 on miss.
vec2 boxHit3D(vec3 ro,vec3 invRd,vec3 bMin,vec3 bMax) {
    vec3 t0=(bMin-ro)*invRd, t1=(bMax-ro)*invRd;
    vec3 tn=min(t0,t1), tf=max(t0,t1);
    float enter=max(max(tn.x,tn.y),tn.z);
    float leave=min(min(tf.x,tf.y),tf.z);
    if(leave<=max(enter,0.))return vec2(-1.,0.);
    float face=enter==tn.y?0.:(enter==tn.x?1.:2.);
    return vec2(enter,face);
}

// Projects a map-local 3D point onto panel coordinates (x, y) and camera depth z.
vec3 project3D(vec3 pt,vec3 ro,vec3 camRight,vec3 camDown,vec3 camFwd,float focal) {
    vec3 v=pt-ro;
    float z=dot(v,camFwd);
    float invZ=focal/max(1.,z);
    return vec3(dot(v,camRight)*invZ,dot(v,camDown)*invZ,z);
}

vec3 isoMap(vec3 c,vec2 p,vec2 res) {
    bool overview=(frame.state.x&8u)!=0u;
    vec2 extent=overview?res*vec2(.45,.41):vec2(126.,82.);
    vec2 middle=overview?res*.5:vec2(extent.x+12.,res.y-extent.y-12.);
    c=mix(c,panel(c,p,middle-extent,extent*2.),overview?.90:.64);
    vec2 q=p-middle;
    if(abs(q.x)>extent.x-2.||abs(q.y)>extent.y-2.)return c;

    float layerStep=overview?19.0:13.5;
    int activeLayer=int(round(hud.storey.x));
    int minLayer=int(round(hud.storey.z));
    int maxLayer=int(round(hud.storey.w));

    vec3 camFwd=normalize(vec3(-.54,-.74,-.54));
    vec3 camRight=normalize(vec3(1.,0.,-1.));
    vec3 camDown=cross(camFwd,camRight);
    float viewRad=min(extent.x,extent.y*1.38);
    float focal=2.35*viewRad;
    float camDist=max(64.,hud.map.z*focal/max(24.,viewRad*.88));
    vec3 target=vec3(0.,hud.map.w*layerStep+1.2,0.);
    vec3 ro=target-camFwd*camDist;
    vec3 rd=normalize(camFwd*focal+camRight*q.x+camDown*q.y);
    vec3 safeRd=vec3(abs(rd.x)<1e-5?-1e-5:rd.x,abs(rd.y)<1e-5?-1e-5:rd.y,abs(rd.z)<1e-5?-1e-5:rd.z);
    vec3 invRd=1./safeRd;

    // Composite floors from bottom (-1) to top (+2) so current floor is crisp and neighbouring floors are translucent 3D ghosts.
    for(int layer=minLayer;layer<=maxLayer;++layer) {
        int dist=abs(layer-activeLayer);
        if(!overview && dist>1)continue;
        float y0=float(layer)*layerStep;
        float nearest=1e9;
        vec3 layerInk=vec3(0.);
        float layerAlpha=0.;

        for(uint j=0u;j<hud.counts.x;j++) {
            int roomLayer=int(round(hud.visits[j].y));
            float flags=hud.visits[j].z;
            bool compound=mod(flags,2.)>.5;
            bool stair=flags>=1.5;
            if(roomLayer!=layer && !(stair && roomLayer+1==layer))continue;
            vec4 block=hud.nodes[j]-vec4(hud.map.x,hud.map.y,hud.map.x,hud.map.y);
            float top=y0+hud.visits[j].w;
            vec2 hit=boxHit3D(ro,invRd,vec3(block.x,y0,block.y),vec3(block.z,top,block.w));
            vec4 activeBox=block;
            vec4 bay=hud.bays[j]-vec4(hud.map.x,hud.map.y,hud.map.x,hud.map.y);
            if(compound) {
                vec2 second=boxHit3D(ro,invRd,vec3(bay.x,y0,bay.y),vec3(bay.z,top,bay.w));
                if(second.x>0.&&(hit.x<0.||second.x<hit.x)) {
                    hit=second;
                    activeBox=bay;
                }
            }
            if(hit.x<0.||hit.x>=nearest)continue;
            nearest=hit.x;

            vec3 hp=ro+rd*hit.x;
            float pxWorld=max(.22,hit.x/focal*1.25);
            float seen=hud.visits[j].x;
            bool rim=false;
            if(hit.y<.5) {
                float edge=min(min(hp.x-activeBox.x,activeBox.z-hp.x),min(hp.z-activeBox.y,activeBox.w-hp.z));
                if(compound) {
                    vec2 at=vec2(hp.x,hp.z);
                    vec2 dx=vec2(pxWorld,0.),dz=vec2(0.,pxWorld);
                    bool inside=inRoom(at+dx,block,bay)&&inRoom(at-dx,block,bay)&&
                                inRoom(at+dz,block,bay)&&inRoom(at-dz,block,bay);
                    rim=!inside;
                } else {
                    rim=edge<pxWorld;
                }
            } else {
                float corner=hit.y<1.5?min(hp.z-activeBox.y,activeBox.w-hp.z):min(hp.x-activeBox.x,activeBox.z-hp.x);
                rim=(top-hp.y)<pxWorld*1.15||(hp.y-y0)<pxWorld*1.05||corner<pxWorld*1.05;
            }

            if(dist==0) {
                vec3 metal=seen>2.5?vec3(1.,.52,.06)*hud.keyPin.w:
                           seen>1.5?vec3(1.,.80,.40):
                           seen>.5?vec3(.18,.68,.56):vec3(.36,.49,.56);
                if(stair && seen<1.5)metal=mix(metal,vec3(.36,.84,.96),.38);
                float shade=hit.y<.5?.68:(hit.y<1.5?.46:.30);
                layerInk=metal*(rim?1.28:shade);
                layerAlpha=rim?(seen>.5?.94:.72):(seen>2.5?.62:seen>1.5?.52:seen>.5?.35:.19);
            } else if(dist==1) {
                vec3 ghost=layer>activeLayer?vec3(.42,.82,1.):vec3(.46,.58,.90);
                if(seen>2.5)ghost=mix(ghost,vec3(1.,.58,.12),.55);
                else if(stair)ghost=mix(ghost,vec3(.48,.95,.92),.35);
                float shade=hit.y<.5?.82:(hit.y<1.5?.62:.46);
                layerInk=ghost*(rim?1.15:shade);
                layerAlpha=rim?(seen>.5?.17:.10):(seen>.5?.042:.020);
            } else {
                vec3 faint=layer>activeLayer?vec3(.38,.74,.95):vec3(.42,.52,.82);
                layerInk=faint*(rim?1.:.55);
                layerAlpha=rim?.065:.014;
            }
        }
        if(layerAlpha>0.)c=mix(c,layerInk,layerAlpha);

        // 3D switchback stair spine connecting `layer` to `layer + 1` inside stairwell shafts.
        for(uint j=0u;j<hud.counts.x;j++) {
            if(hud.visits[j].z<1.5||int(round(hud.visits[j].y))!=layer)continue;
            bool touchesActive=(layer==activeLayer)||(layer+1==activeLayer);
            if(!overview && !touchesActive)continue;
            vec4 block=hud.nodes[j]-vec4(hud.map.x,hud.map.y,hud.map.x,hud.map.y);
            vec2 ctr=vec2((block.x+block.z)*.5,(block.y+block.w)*.5);
            float yMid=y0+layerStep*.5, yTop=y0+layerStep;
            vec3 p0=project3D(vec3(ctr.x-2.1,y0+.8,ctr.y-3.2),ro,camRight,camDown,camFwd,focal);
            vec3 p1=project3D(vec3(ctr.x,yMid+.6,ctr.y+3.6),ro,camRight,camDown,camFwd,focal);
            vec3 p2=project3D(vec3(ctr.x+2.1,yTop+.8,ctr.y-3.2),ro,camRight,camDown,camFwd,focal);
            float d=min(segDist(q,vec2(p0.x,p0.y),vec2(p1.x,p1.y)),segDist(q,vec2(p1.x,p1.y),vec2(p2.x,p2.y)));
            if(d<1.15) {
                float seen=hud.visits[j].x;
                float op=touchesActive?(seen>.5?.68:.34):.14;
                c=mix(c,vec3(.44,.94,.98),op);
            }
        }

        // Doors on this floor layer.
        for(uint i=0u;i<hud.counts.y;i++) {
            vec4 door=hud.links[i];
            int doorLayer=int(floor(door.w*.5+.01))-4;
            if(doorLayer!=layer)continue;
            vec2 o=vec2(door.x-hud.map.x,door.y-hud.map.y);
            bool alongX=mod(door.w,2.)>.5;
            vec3 span3=alongX?vec3(2.1,0.,0.):vec3(0.,0.,2.1);
            float dy=y0+1.1;
            vec3 a=project3D(vec3(o.x,dy,o.y)-span3,ro,camRight,camDown,camFwd,focal);
            vec3 b=project3D(vec3(o.x,dy,o.y)+span3,ro,camRight,camDown,camFwd,focal);
            float distance=segDist(q,vec2(a.x,a.y),vec2(b.x,b.y));
            vec3 doorCol=door.z>1.5?vec3(1.,.23,.12):door.z>.5?vec3(.48,1.,.75):vec3(1.,.68,.22);
            if(dist==0) {
                if(distance<1.45)c=vec3(.045,.055,.06);
                if(distance<.9)c=doorCol;
            } else if(dist==1 && distance<.95) {
                c=mix(c,doorCol,.16);
            }
        }
    }

    for(int i=0;i<4;i++)if(hud.guards[i].w>0.){
        vec2 at=vec2(hud.guards[i].x-hud.map.x,hud.guards[i].y-hud.map.y);
        float gy=hud.guards[i].z*layerStep+1.6;
        vec3 gp=project3D(vec3(at.x,gy,at.y),ro,camRight,camDown,camFwd,focal);
        vec2 d=abs(q-vec2(gp.x,gp.y));
        bool sameFloor=abs(hud.guards[i].z-float(activeLayer))<.5;
        if(d.x+d.y<3.2) {
            vec3 gCol=hud.guards[i].w>1.5?vec3(.14,1.,.85):vec3(.98,.26,.17);
            c=mix(c,gCol,sameFloor?1.:.38);
        }
    }
    if(hud.keyPin.w>0.) {
        vec2 o=vec2(hud.keyPin.x-hud.map.x,hud.keyPin.y-hud.map.y);
        float keyY=hud.keyPin.z*layerStep+2.0;
        vec3 kp=project3D(vec3(o.x,keyY,o.y),ro,camRight,camDown,camFwd,focal);
        if(abs(hud.keyPin.z-float(activeLayer))>.5) {
            vec3 baseP=project3D(vec3(o.x,float(activeLayer)*layerStep+1.2,o.y),ro,camRight,camDown,camFwd,focal);
            if(segDist(q,vec2(baseP.x,baseP.y),vec2(kp.x,kp.y))<.8)
                c=mix(c,vec3(1.,.78,.16)*hud.keyPin.w,.32);
        }
        vec2 tgt=vec2(kp.x,kp.y);
        vec2 ratio=abs(tgt)/(extent-vec2(14.));
        vec2 k=q-tgt/max(1.,max(ratio.x,ratio.y));
        float r=length(k+vec2(3.,0.));
        float shaft=min(segDist(k,vec2(0.),vec2(6.,0.)),segDist(k,vec2(5.,0.),vec2(5.,3.)));
        if(r<5.||shaft<2.6)c=vec3(.055,.032,.01);
        if(abs(r-2.95)<1.25||shaft<1.25)c=vec3(1.,.85,.13)*hud.keyPin.w;
    }

    // The player in 3D space: white pin at his floor height with a 3D heading tick.
    vec2 me=vec2(hud.navigation.x-hud.map.x,hud.navigation.y-hud.map.y);
    float meY=hud.map.w*layerStep+1.6;
    vec3 pin3=project3D(vec3(me.x,meY,me.y),ro,camRight,camDown,camFwd,focal);
    vec3 tip3=project3D(vec3(me.x+hud.navigation.z*5.2,meY,me.y+hud.navigation.w*5.2),ro,camRight,camDown,camFwd,focal);
    vec2 pin=vec2(pin3.x,pin3.y), tip=vec2(tip3.x,tip3.y);
    vec2 hdir=tip-pin;
    tip=pin+hdir/max(.001,length(hdir))*8.;
    if(length(q-pin)<2.6||segDist(q,pin,tip)<1.1)c=vec3(1.);
    else if(length(q-pin)<3.8||segDist(q,pin,tip)<2.1)c=vec3(.03);

    // Compact 3D floor-layer stack indicator in the top-right corner of the map panel when multiple floors exist.
    if(maxLayer>minLayer) {
        vec2 anchor=vec2(extent.x-15.,-extent.y+11.);
        for(int f=maxLayer;f>=minLayer;--f) {
            float idx=float(maxLayer-f);
            vec2 ctr=anchor+vec2(0.,idx*6.5);
            vec2 rel=q-ctr;
            // Small isometric diamond slab (12x5 px).
            float iso=abs(rel.x)/6.2+abs(rel.y)/2.6;
            if(iso<=1.) {
                int d=abs(f-activeLayer);
                vec3 plateCol=d==0?vec3(1.,.82,.40):(f>activeLayer?vec3(.42,.82,1.):vec3(.46,.58,.90));
                float alpha=d==0?(iso>.76?.98:.74):d==1?(iso>.76?.42:.16):(iso>.76?.20:.06);
                c=mix(c,plateCol,alpha);
            }
        }
    }
    return c;
}

vec3 overlay(vec3 c,vec2 pixel,vec2 size) {
    vec2 centre=pixel/size-.5;
    float scale=min(max(1.,floor(size.y/500.))*max(.75,hud.uiScale),min(size.x/480.,size.y/320.));
    vec2 p=pixel/scale,res=size/scale;
    float middle=floor(res.x*.5);
    if((frame.state.x&2048u)!=0u){
        float luminance=dot(c,vec3(.3,.6,.1));
        c=mix(c,vec3(.12,.95,.56)*sqrt(max(luminance,0.)),.66);
        if((frame.state.x&4096u)!=0u)c+=vec3(.45,.02,.08)*smoothstep(.1,.55,length(centre));
    }
    if(hud.bonus>0.)c+=vec3(.17,.12,.035)*hud.bonus*hud.bonus*(.25+min(.75,2.2*dot(centre,centre)));
    if(hud.faint>0.) {
        float rim=min(1.,2.4*dot(centre,centre));
        c=mix(c,vec3(dot(c,vec3(.3,.59,.11))),.55*hud.faint);
        c=mix(c,vec3(.16,.004,.004),hud.faint*rim*rim*.85);
    }
    float hurt=frame.effects.w;
    if(hurt>0. && (frame.state.x&128u)==0u) {
        vec2 hdir=vec2(hud.cameraFx.x,hud.cameraFx.y);
        float hlen=length(hdir);
        if(hlen>.1) {
            hdir/=hlen;
            vec2 edgeDir=centre/max(.001,length(centre));
            float align=clamp(dot(edgeDir,hdir)*.5+.5,0.,1.);
            float rim=min(1.,3.0*dot(centre,centre))*(.12+1.25*pow(align,3.));
            c=mix(c,vec3(.82,.03,.02),hurt*min(1.,rim));
            vec2 rel=p-floor(res*.5);
            float r=length(rel);
            if(r>54. && r<74.) {
                float ca=dot(rel/r,hdir);
                float arc=smoothstep(.80,.97,ca)*(1.-abs(r-62.)/8.);
                float tip=smoothstep(.965,.998,ca)*smoothstep(74.,62.,r)*step(60.,r);
                float mark=clamp(max(arc*.85,tip),0.,1.);
                if(mark>0.) {
                    c=mix(c,vec3(.02,.005,.005),hurt*mark*.45);
                    c=mix(c,vec3(1.,.18,.10),hurt*mark*.82);
                }
            }
        } else {
            c=mix(c,vec3(.75,.03,.02),hurt*min(1.,2.6*dot(centre,centre)+.12));
        }
    }
    float fade=hud.screen.x,mode=hud.screen.y;

    // ---- The menu, settings and the page about the game, over the darkened base ----
    if(mode>.5) {
        c=mix(c*(mode>3.5?.34:.42),vec3(.05,.012,.008),mode>3.5?.54:.42)*(1.-.9*dot(centre,centre));
        // Keep the header and footer fixed while long lists follow the selection.
        int rows=int(hud.screen.w),chosen=int(hud.screen.z);
        bool settings=mode>3.5,selectable=mode<1.5||settings;
        float unit=min(1.,min(res.y/540.,res.x/760.));
        float titleScale=min(settings?5.:8.,8.*unit);
        float top=floor(res.y*(settings?.045:.075));
        c=centred(c,p,middle,top,int(kTitleRow),titleScale,1);
        float heading=top+8.*titleScale+7.*unit;
        float info=min(2.,2.*unit);
        c=centred(c,p,middle,heading,int(kSectorRow),info,2);
        float rule=heading+11.*info;
        if(rect(p,vec2(middle-170.*unit,rule),vec2(340.*unit,max(1.,2.*unit))))c=vec3(.47,.23,.07);
        float first=rule+(settings?9.:17.)*unit;
        float footer=res.y-25.*unit;
        if(hud.showPreview!=0u){
            vec2 box=vec2(224.,126.)*unit, origin=vec2(middle-box.x*.5,first);
            vec2 uv=(p-origin)/box;
            if(rect(p,origin-vec2(2.),box+vec2(4.)))c=vec3(.58,.29,.12);
            if(all(greaterThanEqual(uv,vec2(0.))) && all(lessThan(uv,vec2(1.)))){
                ivec2 texel=ivec2(uv*vec2(80.,45.));
                c=unpackUnorm4x8(hud.preview[texel.y*80+texel.x]).rgb;
            }
            first+=box.y+10.*unit;
        }
        float space=footer-first-10.*unit;
        float longest=1.;
        for(int i=0;i<rows;i++)longest=max(longest,float(rowLength(int(kMenuRow)+i)));
        // A glyph is seven dots high with a one-dot outline on either side.
        // Keep fractional dot sizes: rounding 1.99 down to 1 halves the text.
        float font=min(mode<1.5?4.:2.,(res.x-32.)/(8.*longest+18.));
        float fit=space/max(float(rows),1.);
        if(!selectable)font=min(font,fit/10.);
        else if(!settings)font=min(font,max(2.,fit/10.));
        int visible=selectable?min(rows,max(1,int(floor(space/(9.5*font))))):rows;
        int start=clamp(chosen-visible/2,0,rows-visible);
        float stepY=min(max((mode<1.5?45.:settings?23.:28.)*unit,9.5*font),space/max(float(visible),1.));
        float halfWidth=min(middle-14.,max(284.*unit,(4.*longest+9.)*font));
        first+=max(0.,space-stepY*float(visible))*.32;
        if(visible<rows) {
            float track=stepY*float(visible);
            vec2 bar=vec2(middle+halfWidth+5.,first);
            if(rect(p,bar,vec2(2.,track)))c=vec3(.25,.12,.06);
            if(rect(p,bar+vec2(0.,track*float(start)/float(rows)),vec2(2.,track*float(visible)/float(rows))))
                c=vec3(.94,.58,.24);
        }
        first+=(stepY-7.*font)*.5;
        for(int i=start;i<start+visible;i++) {
            float y=first+stepY*float(i-start);
            bool highlighted=selectable&&i==chosen;
            if(highlighted) {
                float reach=float(rowLength(int(kMenuRow)+i))*4.*font+6.*font;
                vec2 d=abs(vec2(abs(p.x-middle)-reach,p.y-y-3.5*font));
                if(d.x+d.y<2.1*font)c=d.x+d.y<1.45*font?vec3(1.,.40,.22):vec3(.016,.012,.01);
                if(settings&&rect(p,vec2(middle-halfWidth,y-font),vec2(2.*halfWidth,9.*font)))
                    c=mix(c,vec3(.24,.09,.04),.52);
            }
            int style=highlighted?0:mode<1.5?4:(!selectable&&i==0)||(settings&&i>=rows-2)?1:2;
            c=centred(c,p,middle,y,int(kMenuRow)+i,font,style);
        }
        return centred(c,p,middle,footer,int(kPromptRow),min(1.5,min(unit*1.35,(res.x-16.)/(8.*max(1.,float(rowLength(int(kPromptRow))))))),4);
    }
    // ---- The end of the level, or of the player: the picture goes dark (red, if he has died) and the
    // result is written across it ----
    if(fade>0.) {
        bool dead=hud.counts.w!=0u;
        c=mix(c,dead?vec3(.09,0.,0.):vec3(0.),fade);
        if(fade>.6) {
            vec3 lit=centred(c,p,middle,floor(res.y*.32),int(kBannerRow),6.,dead?0:1);
            lit=centred(lit,p,middle,floor(res.y*.32)+78.,int(kSummaryRow),2.,2);
            lit=centred(lit,p,middle,floor(res.y*.32)+124.,int(kPromptRow),1.,4);
            c=mix(c,lit,(fade-.6)/.4);
        }
        return c;
    }
    if((frame.state.x&4u)!=0u)return c;
    if((frame.state.x&128u)!=0u) {
        c=text(c,p,vec2(14.,12.),int(kTitleRow),2.,1);
        c=text(c,p,vec2(15.,32.),int(kSectorRow),1.,3);
        c=text(c,p,vec2(res.x-14.-float(rowLength(int(kModeRow)))*8.,12.),int(kModeRow),1.,3);
        c=centred(c,p,middle,52.,int(kMessageRow),2.,1);
        c=centred(c,p,middle,res.y-30.,int(kHintRow),1.,2);
        c=centred(c,p,middle,res.y-16.,int(kPromptRow),1.,4);
        vec2 fd=abs(p-floor(res*.5));
        if((fd.x>=8.&&fd.x<=13.&&abs(fd.y-8.)<.6)||(fd.y>=8.&&fd.y<=13.&&abs(fd.x-8.)<.6))
            c=mix(c,vec3(1.,.80,.42),.65);
        return c;
    }

    c=isoMap(c,p,res);
    if(hud.guards[0].w>1.5) {
        vec2 delta=hud.guards[0].xy-hud.navigation.xy;
        vec2 facing=normalize(hud.navigation.zw);
        vec2 basis=vec2(dot(delta,vec2(-facing.y,facing.x)), -dot(delta,facing));
        vec2 dir=basis/max(.001,length(basis));
        vec2 q=p-res*.5;
        float along=dot(q,dir),side=abs(dot(q,vec2(dir.y,-dir.x)));
        if(side<7. && abs(along+side-49.)<2.) c=vec3(.14,1.,.85);
    }
    // Keep the title clear of the first inventory slot on narrow displays.
    float titleSpace=middle-arsenalSlot.x*float(kWeapons)*.5-14.;
    float titleWidth=8.*max(1.,float(rowLength(int(kTitleRow))));
    float gameTitleScale=min(3.,floor(titleSpace/titleWidth));
    if(gameTitleScale>=1.)
        c=text(c,p,vec2(14.,12.),int(kTitleRow),gameTitleScale,1);
    c=text(c,p,vec2(15.,42.),int(kSectorRow),1.,3);
    c=text(c,p,vec2(res.x-14.-float(rowLength(int(kModeRow)))*8.,12.),int(kModeRow),1.,3);
    c=text(c,p,vec2(res.x-14.-float(rowLength(int(kHintRow)))*8.,res.y-20.),int(kHintRow),1.,4);

    // ---- Status bar: health, armour, and the ammunition of the weapon in hand ----
    vec2 bar=vec2(middle-196.,res.y-58.);
    c=panel(c,p,bar,vec2(392.,48.));
    for(int i=0;i<3;i++) {
        vec2 field=bar+vec2(8.+128.*float(i),5.);
        if(i>0&&rect(p,field-vec2(5.,1.),vec2(1.,40.)))c=vec3(.30,.24,.17);
        c=text(c,p,field,int(kHealthLabel)+i,1.,4);
        c=text(c,p,field+vec2(0.,13.),int(kHealthRow)+i,3.,i==0?0:i==1?2:1);
    }
    c=centred(c,p,middle,bar.y-13.,int(kWeaponRow),1.,4);
    c=arsenal(c,p,middle);
    c=centred(c,p,middle,56.,int(kMessageRow),2.,1);
    if((frame.state.x&2u)!=0u) {
        vec2 o=vec2(14.,62.);
        c=panel(c,p,o-vec2(6.,6.),vec2(330.,float(kHelpRows)*13.+16.));
        for(int i=0;i<int(kHelpRows);i++)c=text(c,p,o+vec2(0.,13.*float(i)+(i>0?4.:0.)),int(kHelpRow)+i,1.,i==0?1:2);
    }
    // Crosshair: four ticks, a centre dot, or off.
    uint sight=frame.state.z;
    vec2 d=abs(p-floor(res*.5));
    if(sight==0u) {
        if((d.x<1.&&d.y>2.&&d.y<7.)||(d.y<1.&&d.x>2.&&d.x<7.))c=mix(c,vec3(.88,.91,.84),.85);
    } else if(sight==1u) {
        if(d.x<1.5&&d.y<1.5)c=mix(c,vec3(.92,.95,.88),.9);
        else if(d.x<2.5&&d.y<2.5)c=mix(c,vec3(.02),.65);
    }
    // Four strokes across the corners of the sight tell of a hit; they leap apart when it was the last.
    float mark=max(hud.hit,hud.kill);
    if(mark>0. && sight<2u) {
        float from=hud.kill>0.?6.+5.*(1.-hud.kill):5.,reach=hud.kill>0.?7.:4.5;
        float along=.5*(d.x+d.y),off=abs(d.x-d.y);
        if(along>from && along<from+reach && off<2.4)
            c=mix(c,off<1.3?(hud.kill>0.?vec3(1.,.36,.13):vec3(.96,.97,.92)):vec3(.02),(off<1.3?.95:.4)*mark);
    }
    return c;
}
