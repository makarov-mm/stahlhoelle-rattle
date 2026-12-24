// Procedural surface finishes use world-space metres throughout.
uint hash3(ivec3 i) {
    uvec3 q=uvec3(i)*uvec3(1597334677u,3812015801u,2798796415u);
    return pcgHash(q.x^q.y^q.z);
}
float finishGrain(vec2 uv, float footprint, uint material) {
    const float frequency=48.;
    float gain=1.-smoothstep(.35,1.,footprint*frequency);
    if(gain==0.) return .5;
    vec2 cell=uv*frequency, f=fract(cell);
    f=f*f*(3.-2.*f);
    ivec3 i=ivec3(ivec2(floor(cell)),int(material));
    vec4 corners=vec4(hash3(i)>>8u,hash3(i+ivec3(1,0,0))>>8u,
                      hash3(i+ivec3(0,1,0))>>8u,hash3(i+ivec3(1,1,0))>>8u)/16777216.;
    float grain=mix(mix(corners.x,corners.y,f.x),mix(corners.z,corners.w,f.x),f.y);
    return .5+.48*gain*(grain-.5);
}
float noise3(vec3 p) {
    ivec3 i=ivec3(floor(p)); vec3 f=fract(p); f=f*f*(3.-2.*f);
    vec4 a,b;
    for(int j=0;j<4;j++){
        ivec3 v=i+ivec3(j&1,j>>1,0);
        a[j]=float(hash3(v)>>8u)/16777216.;
        b[j]=float(hash3(v+ivec3(0,0,1))>>8u)/16777216.;
    }
    vec4 c=mix(a,b,f.z); return mix(mix(c.x,c.y,f.x),mix(c.z,c.w,f.x),f.y);
}
float seam(float f,float width) {
    return 1.-smoothstep(width,width+.009,min(fract(f),1.-fract(f)));
}
float waveHeight(ivec2 i) {
    i=clamp(i,ivec2(0),ivec2(kWaveX,kWaveZ)-1);
    uint idx=(frame.counters.z&1u)*kWaveX*kWaveZ+uint(i.y)*kWaveX+uint(i.x);
    return cells[idx].x;
}
vec2 simSlope(vec2 world) {
    vec2 g=(world/vec2(kPoolHalfX,kPoolHalfZ)*.5+.5)*vec2(kWaveX,kWaveZ)-.5;
    ivec2 i=ivec2(floor(g)); vec2 f=fract(g);
    // Interpolate shared vertex gradients. Differentiating each bilinear cell
    // separately used to leave visible normal discontinuities along the grid.
    vec2 slope[4];
    for(int j=0;j<4;++j) {
        ivec2 q=i+ivec2(j&1,j>>1);
        slope[j]=vec2(waveHeight(q+ivec2(1,0))-waveHeight(q-ivec2(1,0)),
                      waveHeight(q+ivec2(0,1))-waveHeight(q-ivec2(0,1)));
    }
    return mix(mix(slope[0],slope[1],f.x),mix(slope[2],slope[3],f.x),f.y)*
           vec2(kWaveX,kWaveZ)/(4.*vec2(kPoolHalfX,kPoolHalfZ));
}
vec3 liquidNormal(vec2 p) {
    if(p.x>10.){float t=frame.effects.x;vec2 kick=vec2(0);
        for(int j=0;j<8;j++){vec4 w=hud.ripples[j];if(w.w<=0.||w.z>2.8)continue;
            vec2 delta=p-w.xy;float r=max(.02,length(delta)),q=r-2.6*w.z;
            kick+=delta/r*w.w*cos(10.*q)*exp(-2.6*q*q-1.3*w.z);}
        vec2 slope=kick+.055*cos(p*.97+vec2(t,-t*.83))+.033*cos(p.yx*2.7+t*1.2);return normalize(vec3(-slope.x,1.,-slope.y));}
    float t=frame.effects.x;
    vec2 grad=simSlope(p);
    grad+=vec2(.055,.037)*cos(dot(p,vec2(2.3,1.55))+t*1.74+sin(p.y*.92));
    grad+=vec2(-.027,.066)*cos(dot(p,vec2(-2.1,5.2))-t*2.13+.8*sin(p.x*1.82));
    grad+=vec2(.041,.029)*cos(dot(p,vec2(9.7,6.9))+t*2.9+sin(p.y*2.6));
    return normalize(vec3(-grad.x,1.,-grad.y));
}
// Coordinates on a window pane: x to the right of the viewer and y up from `centre`, shifted by
// `parallax` along the view direction so that the scene behind the glass appears to lie at a distance.
vec2 paneView(vec3 p,vec3 d,vec3 n,vec3 centre,float parallax) {
    vec3 right=vec3(n.z,0.,-n.x);
    vec3 q=p-centre;
    return vec2(dot(q,right),q.y)+parallax*vec2(dot(d,right),d.y)/max(abs(dot(d,n)),.2);
}
// A ringed planet, seen from the command deck.
vec3 planetView(vec2 uv) {
    vec3 sky=vec3(.009,.017,.038);
    float clouds=noise3(vec3(uv*.65,2.9));
    sky+=vec3(.04,.033,.082)*clouds*clouds;
    vec2 cell=uv*34.;
    float star=float(hash3(ivec3(floor(cell),11))>>8u)/16777216.;
    sky+=vec3(.63,.83,1.)*smoothstep(.987,1.,star)*exp(-dot(fract(cell)-.5,fract(cell)-.5)*19.);
    vec2 q=(uv-vec2(2.1,-1.95))/3.25;
    float r=length(q);
    vec2 orbit=mat2(.954,.299,-.299,.954)*q;
    float ring=length(vec2(orbit.x,orbit.y*4.9));
    float belt=smoothstep(1.16,1.22,ring)*(1.-smoothstep(1.74,1.80,ring));
    vec3 dust=vec3(.57,.47,.35)*(.70+.30*sin(ring*108.));
    sky=mix(sky,dust,belt*.76);
    if(r<1.) {
        vec3 n=vec3(q,sqrt(max(0.,1.-r*r)));
        float bands=.5+.5*sin(19.*q.y+1.7*noise3(n*5.)+q.x*2.4);
        sky=mix(vec3(.13,.24,.36),vec3(.63,.44,.27),bands)*(.06+1.2*max(0.,dot(n,normalize(vec3(-.72,.48,.36)))));
        sky+=vec3(.16,.53,.84)*pow(1.-n.z,4.);
        if(orbit.y<0.)sky=mix(sky,dust,belt*.83);
    } else sky+=vec3(.06,.25,.53)*exp(-(r-1.)*102.);
    return sky;
}
// Dawn over the limb of the planet, seen from the hangar.
vec3 dawnView(vec2 uv) {
    float time=frame.effects.x;
    float horizon=uv.y+.26+.19*uv.x*uv.x;
    vec3 sky=mix(vec3(.008,.014,.048),vec3(.12,.19,.40),exp(-max(0.,horizon)*4.8));
    vec2 cell=uv*210.;
    float seed=float(hash3(ivec3(floor(cell),37))>>8u)/16777216.;
    sky+=vec3(.65,.84,1.)*smoothstep(.980,1.,seed)*exp(-24.*dot(fract(cell)-.5,fract(cell)-.5));
    for(int i=0;i<3;i++){
        float layer=float(i),u=uv.x+layer*.39+time*.034;
        float hem=.025+.11*sin(4.*u+sin(3.1*u))+.043*sin(12.*u)+.052*layer;
        float h=uv.y-hem;
        float folds=.35+.65*pow(.5+.5*sin(47.*u+4.*sin(9.*u)),2.);
        float veil=smoothstep(-.025,.015,h)*exp(-max(h,0.)*(10.+layer))*folds;
        sky+=mix(vec3(.038,.82,.58),vec3(.56,.13,.75),clamp(h*4.+.14*layer,0.,1.))*veil*.65;
    }
    vec2 solar=uv-vec2(-.49,-.22);
    float rad=length(solar);
    sky+=vec3(5.5,2.2,.51)*(1.-smoothstep(.052,.060,rad))+vec3(1.,.37,.13)*exp(-rad*10.);
    float cloud=noise3(vec3(uv*vec2(7,29),2.1))+.45*noise3(vec3(uv*vec2(15,68),8.3));
    vec3 earth=mix(vec3(.006,.018,.04),vec3(.096,.18,.25),smoothstep(.47,1.1,cloud));
    sky=mix(earth,sky,smoothstep(-.012,.008,horizon));
    return sky+vec3(.30,.76,1.20)*exp(-abs(horizon)*100.)+vec3(.32,.17,.13)*exp(-abs(horizon)*26.);
}
// Open space with a faint nebula.
vec3 starfield(vec2 sky) {
    float f=noise3(vec3(sky*3.6,1.9))+.42*noise3(vec3(sky*7.7,6.4));
    vec2 cells=sky*154.;float stars=float(hash3(ivec3(floor(cells),41))>>8u)/16777216.;
    float arc=length((sky-vec2(-.14,-.83))*vec2(.83,1.));
    return vec3(.013,.028,.08)+vec3(.105,.28,.39)*pow(clamp(f,0.,1.),4.)
         +vec3(.17,.85,1.6)*exp(-37.*abs(arc-.54))+vec3(.78,.92,1.4)*smoothstep(.97,1.,stars)*exp(-20.*dot(fract(cells)-.5,fract(cells)-.5));
}
// A lamp with a failing ballast drops out for a moment now and then.
// A flame or a tired tube does not burn evenly: its light wavers a little, and never goes out.
float flicker(float t,float seed) {
    float drift=noise3(vec3(t*.74,seed,4.));
    float dip=smoothstep(.72,.91,noise3(vec3(t*1.6,seed,9.)));
    return .965+.045*drift-.085*dip;
}
vec3 lampEnergy(Lamp lamp){float opening=lamp.gate.x==0u?1.:smoothstep(0.,1.,hud.transmission[lamp.gate.x-1u]);
    return lamp.energy.rgb*opening*(lamp.energy.w>0.?flicker(frame.effects.x,lamp.energy.w):1.);}
// The sky materials carry the centre of their window in the albedo, a door lamp the number of its door.
#include "lettering.h"
// A steady heading and two lines of text fit the pane without clipping or scrolling.
vec3 terminalImage(HitPayload h,vec3 p) {
    vec3 n=h.frontFace!=0u?h.normal:-h.normal, local=p-h.albedo;
    vec2 uv=vec2(dot(local,vec3(n.z,0.,-n.x)), -local.y);
    bool logPage=distance(h.albedo,hud.terminal.xyz)<.035 && hud.terminal.w>.5;
    vec3 tint=logPage?vec3(1.,.61,.17):vec3(.22,.91,.64);
    vec3 base=vec3(.018,.034,.032)+tint*.018;
    // Leave room above the body for a rule under the heading.
    vec2 pix=uv*78.+vec2(3.*float(kTerminalColumns)-.5,13.5);
    float ink=0.;
    if (pix.x>=0. && pix.x<6.*float(kTerminalColumns) && pix.y>=0.) {
        if(abs(pix.y-9.)<.5) ink=.35;
        if(pix.y>=9.) pix.y-=2.;
        uvec2 cell=uvec2(pix)/uvec2(6,9);
        uvec2 dotAt=uvec2(pix)%uvec2(6,9);
        if(cell.y<kTerminalRows && dotAt.x<5u && dotAt.y<7u) {
            uint line=cell.y+(logPage?kTerminalRows:0u);
            uint index=line*kTerminalColumns+cell.x;
            uint word=texels[uint(h.reflectivity)+index/4u];
            uint ch=(word>>(8u*(index%4u)))&255u;
            uvec2 bits=glyphs[clamp(ch,32u,90u)-32u];
            uint row=(dotAt.y<4u?bits.x:bits.y)>>(5u*(dotAt.y%4u));
            if((row&(16u>>dotAt.x))!=0u) ink=cell.y==0u?1.2:.88;
        }
    }
    return base+tint*mix(ink,.12,smoothstep(8.,30.,h.t));
}
void compositeTerminal(HitPayload h,vec3 p,inout vec3 sum,inout vec3 weight) {
    sum+=weight*terminalImage(h,p);
    // Desks often face glass. Keep the reflected lettering behind the pane faint.
    weight*=vec3(.025,.038,.035);
}
vec3 emission(HitPayload h,vec3 p,vec3 d) {
    uint m=h.material;
    if(m==kLava){
        // Molten rock: a dark crust that drifts and cracks over the glow beneath.
        float t=frame.effects.x;
        vec2 q=(abs(h.normal.y)>.65?p.xz:vec2(p.x+p.z,p.y))*.55+vec2(t*.03,-t*.02);
        float crust=noise3(vec3(q,t*.05))*.55+noise3(vec3(q*2.6,t*.08+3.))*.3+noise3(vec3(q*7.,5.))*.15;
        float glow=1.-smoothstep(.34,.56,crust);
        return vec3(9.,1.9,.22)*glow*glow*(.8+.2*sin(t*1.7+q.x*3.))+vec3(.5,.06,.01)*(1.-glow);
    }
    if(m==kPortal){
        // A dormant rift has a dark, receding core. The powered one draws
        // filaments inwards and reveals a bright opening beyond the throat.
        const vec3 spectrum[9]=vec3[](vec3(.06,.91,.94),vec3(1.,.22,.025),vec3(1.,.65,.14),
            vec3(.24,.62,1.),vec3(.22,.31,1.),vec3(1.,.085,.024),vec3(.045,.83,.5),
            vec3(.96,.54,.23),vec3(.56,.12,1.));
        int stage=clamp(int(hud.portal.y),0,8);
        vec3 hue=spectrum[stage];
        float t=frame.effects.x, power=hud.portal.w;
        vec2 q=(p.xy-vec2(hud.portal.x,hud.portal.z))/2.3;
        float r=length(q);
        q+=d.xy*.13*(1.-smoothstep(.0,.97,r));
        float angle=atan(q.y,q.x+.00001);
        float throat=max(.025,length(q));
        float flow=t*(.22+.92*power);
        float spiral=angle-2.2*log(throat)+flow;
        vec2 spin=vec2(cos(spiral),sin(spiral));
        float clouds=noise3(vec3(spin*2.7,q.x+throat*3.+flow));
        float billow=noise3(vec3(q*6.7+clouds,flow*.62));
        float strands=noise3(vec3(spin*7.7+billow,throat*18.+flow*2.));
        float edge=1.-smoothstep(.0,.15,abs(r-.95+.04*(clouds-.5)));
        float dust=smoothstep(.57,.84,strands)*smoothstep(.32,.68,billow);
        float curl=.5+.5*cos((3.+float(stage%4))*spiral+clouds*7.);
        float density=(clouds*.51+billow*.32+strands*.17)*(.56+.44*curl);
        float veil=pow(density,3.)*(.54+3.1*power)+dust*(.86+power);
        vec3 plasma=mix(hue,vec3(1.),.38*density*density);
        vec3 rim=hue*edge*edge*(.23+clouds*.62+1.4*power);
        vec3 heart=mix(hue,vec3(1.),.78)*exp(-throat*throat*14.)*power*3.4;
        float seal=exp(-abs(r-.72)*115.)*step(.23,fract(angle*1.91))*(1.-power);
        return vec3(.005,.007,.012)+rim+plasma*veil+heart+seal*vec3(.82,.19,.04);
    }
    if(m==kInterlock){
        uint door=uint(h.albedo.x+.5),bit=1u<<(door&31u); // red: locked, green: open, amber: shut
        bool locked=(hud.lockedDoors[door/32u]&bit)!=0u,open=(hud.openDoors[door/32u]&bit)!=0u;
        return locked?vec3(4.2,.12,.05):open?vec3(.08,3.8,.62):vec3(3.4,1.5,.12);
    }
    if(m==kPlanet)return planetView(paneView(p,d,h.normal,h.albedo,2.4));
    if(m==kDawn)return dawnView(paneView(p,d,h.normal,h.albedo,1.25)*.128);
    if(m==kStarfield)return starfield(paneView(p,d,h.normal,h.albedo,77.)*.013);
    if(m==kCoolant){
        float wave=.5+.5*sin(p.y*15.+2.*sin(p.x*3.+frame.effects.x)+sin(p.z*5.));
        return vec3(.055,.80,1.08)*(.68+.40*wave)+vec3(.13,.62,.41)*pow(wave,5.);
    }
    return h.albedo;
}
bool emissive(uint m){return m==kEmitter || m==kInterlock || m==kPlanet || m==kDawn || m==kStarfield || m==kCoolant || m==kPortal || m==kLava;}
// Integrate only the part of each particle between this ray origin and its next surface.
// Bounds reject entire plumes before touching their particles, also on reflected and refracted paths.
vec4 fireVolume(vec3 o,vec3 d,float surfaceT) {
    float limit=surfaceT<0.?140.:surfaceT;
    float opticalDepth=0.,moment=0.;
    vec3 radiance=vec3(0),scatter=vec3(0);
    for(uint group=0u;group<hud.cloudCount;group++) {
        Cloud cloud=hud.clouds[group];
        vec3 rel=cloud.bounds.xyz-o;
        vec3 miss=rel-d*clamp(dot(rel,d),0.,limit);
        if(dot(miss,miss)>cloud.bounds.w*cloud.bounds.w)continue;
        uint kind=cloud.particles.z;
        uint stop=cloud.particles.x+cloud.particles.y;
        for(uint i=cloud.particles.x;i<stop;i++) {
            vec4 sphere=hud.puffSphere[i];
            vec3 delta=sphere.xyz-o;
            float r=sphere.w,along=dot(delta,d);
            vec3 offset=delta-d*along;
            float chord2=r*r-dot(offset,offset);
            if(chord2<=0.)continue;
            float chord=sqrt(chord2);
            float start=max(0.,along-chord),end=min(limit,along+chord);
            if(start>=end)continue;
            float age=hud.puffStage[i],t=mix(start,end,.32);
            vec3 local=(d*t-delta)/r;
            vec3 q=local*(1.55+.48*r)+vec3(0.,-frame.effects.x*1.6,0.)+sphere.xyz*.43;
            // Advect the same stretched noise through successive particles for continuous tongues of flame.
            if(kind==kFireCloud)q=(o+d*t)*vec3(6.5,2.1,6.5)-vec3(0.,frame.effects.x*3.2,0.);
            float turbulence=noise3(q)*.57+noise3(q*2.35+7.1)*.29+noise3(q*5.2+3.3)*.14;
            float density=smoothstep(.04,.69,chord/r+(turbulence-.56)*1.95);
            float depth=(end-start)/r*density*(.28+1.25*turbulence)*(1.-smoothstep(.48,1.,age));
            if(kind!=kBurstCloud)depth*=smoothstep(0.,.09,age);
            vec3 albedo;
            if(kind==kSteamCloud) {
                depth*=.42;
                albedo=vec3(.55,.65,.74);
            } else {
                float hot=clamp(1.13-1.68*age+(turbulence-.5)*1.26-.36*dot(local,local),0.,1.);
                if(kind==kFireCloud) {
                    depth*=mix(.18,.84,smoothstep(.22,.62,turbulence))*(1.-.55*age);
                    hot=clamp(1.02-1.45*age+(turbulence-.5)*2.1-.18*dot(local,local),0.,1.);
                }
                float glow=hot*hot;
                radiance+=depth*glow*(vec3(4.6,.47,.026)+glow*glow*vec3(10.,4.7,1.08));
                albedo=vec3(.105,.099,.094)*(.36+1.3*turbulence+.33*local.y);
                if(kind==kFireCloud)albedo*=.32;
            }
            scatter+=depth*albedo;
            moment+=depth*t;
            opticalDepth+=depth;
        }
    }
    if(opticalDepth<.0001)return vec4(0);
    // One shadow ray per occupied segment, not one per particle. A bright moving flash can
    // take over from a fixture as the dominant source of light scattered towards the eye.
    vec3 p=o+d*(moment/opticalDepth);
    vec3 best=vec3(0),toLight=vec3(0);
    float score=0.;
    int endLamp=int(frame.counters.w);
    for(int i=int(frame.effects.y);i<endLamp+int(hud.counts.z);i++) {
        Lamp light=lampAt(i,endLamp);
        vec3 delta=light.position.xyz-p;
        vec3 energy=lampEnergy(light)/(1.5+dot(delta,delta));
        float strength=luminance(energy);
        if(strength>score){best=energy;score=strength;toLight=delta;}
    }
    vec3 incident=vec3(.21,.23,.26);
    if(score>.01 && seesLamp(p,toLight)) {
        float forward=max(0.,dot(d,toLight)*inversesqrt(max(.001,dot(toLight,toLight))));
        incident+=best*(.28+.58*forward*forward*forward*forward);
    }
    float opacity=1.-exp(-opticalDepth);
    return vec4((radiance+scatter*incident)*(opacity/opticalDepth),opacity);
}
// ---- Brick, wood, rusty plate, cobbles and plaster ----
// These are worked out from the position alone, as a height above the face and a colour; the height gives
// the relief its shading, the joints their shadow and the wet or worn parts their shine.
bool earthen(uint m){return (m>=kBrick && m<=kPlaster) || (m>=kSandstone && m<=kMossy) || (m>=kSnow && m<=kFlesh);}
float cellHash(vec2 cell,int salt){return float(hash3(ivec3(floor(cell),salt))>>8u)/16777216.;}
// x: height 0..1; y: a number that differs from brick to brick, plank to plank, stone to stone;
// z: 1 in a joint, 0 on the face.
vec3 earthProfile(uint m,vec2 uv) {
    if(m==kBrick) {
        const vec2 brick=vec2(.31,.105);
        float course=floor(uv.y/brick.y);
        vec2 q=vec2(uv.x/brick.x+.5*mod(course,2.),uv.y/brick.y);
        vec2 f=fract(q),edge=min(f,1.-f)*brick;
        float face=smoothstep(.004,.014,min(edge.x,edge.y));
        float tone=cellHash(q,5);
        float pits=noise3(vec3(uv*38.,tone*9.));
        return vec3(face*(.72+.2*tone+.08*pits)+(1.-face)*.18*noise3(vec3(uv*70.,1.)),tone,1.-face);
    }
    if(m==kWood) {
        const float width=.19;
        float plank=floor(uv.x/width),tone=cellHash(vec2(plank,0.),9);
        float along=uv.y+tone*3.7;
        float f=fract(uv.x/width),gap=smoothstep(.0,.022,min(f,1.-f));
        float butt=smoothstep(.0,.004,abs(fract(along/2.6)-.5)*2.6-.002);
        // The grain runs along the plank and bends around knots.
        float knots=noise3(vec3(uv.x*5.,along*.7,plank*3.1));
        float grain=noise3(vec3((uv.x+knots*.06)*95.,along*2.2,plank))*.6+noise3(vec3(uv.x*210.,along*5.,plank))*.4;
        float face=gap*butt;
        return vec3(face*(.62+.3*grain+.08*knots),tone*.6+.4*grain,1.-face);
    }
    if(m==kRust) {
        const float plate=1.22;
        vec2 q=uv/plate,f=fract(q),edge=min(f,1.-f)*plate;
        float seamed=smoothstep(.003,.012,min(edge.x,edge.y));
        // A row of rivets along every edge of a plate.
        vec2 r=vec2(mod(uv.x,.2)-.1,mod(uv.y,.2)-.1);
        float nearEdge=min(edge.x,edge.y);
        float rivet=(nearEdge>.04&&nearEdge<.16)?1.-smoothstep(.014,.026,length(vec2(min(edge.x,edge.y)-.1,edge.x<edge.y?r.y:r.x))):0.;
        float scale=noise3(vec3(uv*3.1,4.))+.5*noise3(vec3(uv*11.,7.));
        float pits=noise3(vec3(uv*46.,2.));
        return vec3(clamp(seamed*(.55+.12*scale-.14*pits*smoothstep(.7,1.1,scale))+.4*rivet,0.,1.),scale/1.5,1.-seamed);
    }
    if(m==kCobble) {
        // Rounded stones: the nearest of the scattered middles owns the point.
        vec2 q=uv/.21,cell=floor(q);
        float nearest=9.,second=9.,tone=0.;
        for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++) {
            vec2 c=cell+vec2(i,j);
            vec2 middle=c+.5+.36*(vec2(cellHash(c,3),cellHash(c,4))-.5)*2.;
            float d=length(q-middle);
            if(d<nearest){second=nearest;nearest=d;tone=cellHash(c,6);}else if(d<second)second=d;
        }
        float joint=second-nearest; // 0 where two stones meet
        float dome=smoothstep(0.,.34,joint)*(1.-.35*nearest*nearest);
        return vec3(dome*(.8+.2*tone)+.05*noise3(vec3(uv*60.,3.)),tone,1.-smoothstep(.0,.12,joint));
    }
    if(m==kSandstone) {
        // Dressed blocks in courses; every fifth course is carved with a row of squares within squares.
        const vec2 block=vec2(1.24,.62);
        float course=floor(uv.y/block.y);
        vec2 q=vec2(uv.x/block.x+.5*mod(course,2.),uv.y/block.y);
        vec2 f=fract(q),edge=min(f,1.-f)*block;
        float face=smoothstep(.006,.03,min(edge.x,edge.y));
        float tone=cellHash(q,15);
        float strata=noise3(vec3(uv.x*1.3,uv.y*17.,tone*5.))*.6+noise3(vec3(uv*31.,3.))*.4;
        float carved=1.;
        if(mod(course,5.)==3.) {
            vec2 c=abs(vec2(fract(uv.x/.62),f.y)-.5);
            float ring=max(c.x,c.y);
            carved=.45+.55*smoothstep(.02,.045,abs(fract(ring*5.+.25)-.5)*.2);
        }
        return vec3(face*carved*(.7+.22*strata+.08*tone),.5*tone+.5*strata,max(1.-face,1.-carved));
    }
    if(m==kMarble) {
        // Polished slabs with veins that wander across them.
        const float slab=.92;
        vec2 q=uv/slab,f=fract(q),edge=min(f,1.-f)*slab;
        float face=smoothstep(.002,.008,min(edge.x,edge.y));
        float wander=noise3(vec3(uv*1.1,4.))*3.+noise3(vec3(uv*3.7,9.))*1.2;
        float vein=pow(1.-abs(sin((uv.x+uv.y*.6)*2.2+wander*2.4)),9.)+.6*pow(1.-abs(sin((uv.x*.7-uv.y)*3.1+wander*3.)),14.);
        return vec3(face*(.96-.05*vein),clamp(vein,0.,1.),1.-face);
    }
    if(m==kMossy) {
        // Rough masonry that moss has taken hold of.
        const vec2 stone=vec2(.58,.29);
        float course=floor(uv.y/stone.y);
        vec2 q=vec2(uv.x/stone.x+.37*course,uv.y/stone.y);
        vec2 f=fract(q),edge=min(f,1.-f)*stone;
        float face=smoothstep(.006,.035,min(edge.x,edge.y)+.012*noise3(vec3(uv*9.,2.)));
        float rough=noise3(vec3(uv*14.,6.))*.6+noise3(vec3(uv*47.,7.))*.4;
        float moss=smoothstep(.5,.72,noise3(vec3(uv*.8,31.))+.35*noise3(vec3(uv*4.3,32.))-.25*face+.2);
        return vec3(mix(face*(.6+.3*rough),.75+.25*noise3(vec3(uv*90.,8.)),moss),moss,(1.-face)*(1.-moss));
    }
    if(m==kSnow) {
        // Drifts, with a crust that glitters.
        float drift=noise3(vec3(uv*.7,41.))*.6+noise3(vec3(uv*2.9,42.))*.3+noise3(vec3(uv*13.,43.))*.1;
        float crust=noise3(vec3(uv*57.,44.));
        return vec3(clamp(drift+.05*crust,0.,1.),crust,0.);
    }
    if(m==kIce) {
        // Clear ice with cracks that wander through it and cloudy patches of trapped air.
        float wander=noise3(vec3(uv*.9,45.))*3.+noise3(vec3(uv*3.1,46.))*1.3;
        float crack=pow(1.-abs(sin((uv.x*.8+uv.y)*1.7+wander*2.6)),18.)+.7*pow(1.-abs(sin((uv.x-uv.y*.5)*2.9+wander*3.3)),26.);
        float cloudy=noise3(vec3(uv*1.9,47.))*.7+noise3(vec3(uv*8.,48.))*.3;
        return vec3(clamp(.9-.55*crack+.06*cloudy,0.,1.),cloudy,clamp(crack,0.,1.));
    }
    if(m==kBasalt || m==kFlesh) {
        // Both are cells around scattered middles: angular blocks of basalt, or soft swellings of flesh.
        bool stone=m==kBasalt;
        vec2 q=uv/(stone?.74:.46),cell=floor(q);
        float nearest=9.,second=9.,tone=0.;
        for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++) {
            vec2 c=cell+vec2(i,j);
            vec2 middle=c+.5+.4*(vec2(cellHash(c,stone?23:33),cellHash(c,stone?24:34))-.5)*2.;
            float dist=length(q-middle);
            if(dist<nearest){second=nearest;nearest=dist;tone=cellHash(c,stone?26:36);}else if(dist<second)second=dist;
        }
        float joint=second-nearest;
        if(stone) {
            float face=smoothstep(0.,.07,joint);
            float rough=noise3(vec3(uv*9.,51.))*.6+noise3(vec3(uv*37.,52.))*.4;
            return vec3(face*(.55+.25*tone+.2*rough),tone,1.-face);
        }
        float swell=smoothstep(0.,.5,joint)*(1.-.5*nearest*nearest);
        float veins=pow(1.-abs(sin((uv.x+uv.y*.7)*5.+noise3(vec3(uv*2.3,37.))*7.)),10.);
        return vec3(clamp(swell*(.8+.2*tone)+.1*veins,0.,1.),veins,1.-smoothstep(0.,.16,joint));
    }
    // Plaster: trowel marks, and patches where it has come away from the wall.
    float sweep=noise3(vec3(uv*vec2(2.2,7.),5.))*.5+noise3(vec3(uv*19.,6.))*.3+noise3(vec3(uv*64.,8.))*.2;
    float patchy=smoothstep(.97,1.04,noise3(vec3(uv*.9,12.))+.25*noise3(vec3(uv*5.,13.)));
    return vec3(mix(.55+.3*sweep,.2+.25*noise3(vec3(uv*30.,14.)),patchy),sweep,patchy);
}
// Physical 3D height profile for industrial and architectural finishes (`x`: height 0..1, `y`: polish boost, `z`: recessed joint).
bool industrial(uint m) {
    return m==kConcrete || m==kDeck || m==kSteel || m==kOxide || m==kPanel || m==kHazard || m==kCeramic || m==kBasinTile;
}
vec3 industrialProfile(uint m,vec2 uv,bool horizontal) {
    if(m==kConcrete) {
        vec2 panel=(uv+vec2(floor(uv.y/1.7)*1.43,0.))/vec2(3.66,1.7);
        vec2 pf=fract(panel),edge=min(pf,1.-pf)*vec2(3.66,1.7);
        float face=smoothstep(.005,.022,min(edge.x,edge.y));
        vec2 anchor=(abs(pf-.5)-vec2(.45,.402))*vec2(1.9,1.);
        float tieCone=smoothstep(.010,.032,length(anchor));
        float pores=noise3(vec3(uv*15.,3.))*.62+noise3(vec3(uv*46.,5.))*.38;
        return vec3(face*tieCone*(.74+.26*pores),pores,1.-face*tieCone);
    }
    if(m==kDeck) {
        if(horizontal) {
            vec2 plate=uv/vec2(1.7,2.4);
            vec2 pf=fract(plate),edge=min(pf,1.-pf)*vec2(1.7,2.4);
            float seamFace=smoothstep(.004,.018,min(edge.x,edge.y));
            vec2 d=fract(vec2(uv.x+uv.y,uv.x-uv.y)*6.5)-.5;
            float lug=smoothstep(.23,.42,abs(d.x)-abs(d.y)*.48);
            vec2 bolt=abs(pf-.5)-vec2(.456,.467);
            float boltHead=1.-smoothstep(.009,.022,length(bolt));
            float grain=noise3(vec3(uv*28.,7.));
            float h=seamFace*(.48+.42*lug+.10*grain)+.32*boltHead;
            return vec3(clamp(h,0.,1.),max(lug,boltHead),1.-seamFace);
        }
        float brush=noise3(vec3(uv*vec2(24.,5.),9.))*.65+noise3(vec3(uv*11.,10.))*.35;
        return vec3(.65+.35*brush,brush,0.);
    }
    if(m==kSteel || m==kOxide) {
        float brush=noise3(vec3(uv*vec2(28.,5.5),float(m)*3.+1.))*.6+noise3(vec3(uv*10.,float(m)*3.+2.))*.4;
        float patina=smoothstep(.58,.92,noise3(vec3(uv*2.6,float(m)*5.)));
        return vec3(clamp(.72+.28*brush-.24*patina,0.,1.),1.-patina,patina*.5);
    }
    if(m==kCeramic || m==kBasinTile) {
        vec2 tf=fract(uv*2.0),edge=min(tf,1.-tf);
        float cushion=smoothstep(.016,.065,min(edge.x,edge.y));
        float glaze=.92+.08*noise3(vec3(uv*9.,19.));
        return vec3(cushion*glaze,cushion,1.-cushion);
    }
    if(m==kPanel) {
        vec2 pf=fract(uv/vec2(2.4,1.45)),edge=min(pf,1.-pf)*vec2(2.4,1.45);
        float face=smoothstep(.003,.016,min(edge.x,edge.y));
        return vec3(face*(.9+.1*noise3(vec3(uv*14.,21.))),face,1.-face);
    }
    // Hazard paint: crisp slightly raised yellow lacquer stripes over dark primer.
    float stripe=smoothstep(.47,.53,fract((uv.x+uv.y)*1.75));
    float grain=noise3(vec3(uv*32.,25.));
    return vec3(.55+.35*stripe+.10*grain,stripe,0.);
}
// ---- Water that has seeped in and stands on the floor ----
// How much of it there is, by level: none in orbit, in the ice or over the lava.
const float seepage[9]=float[](.75,.85,0.,0.,0.,0.,1.,0.,.6);
// How low the floor lies at a place, about 0 .. 1.3.
float hollow(vec2 at) {return noise3(vec3(at*.23,31.))+.32*noise3(vec3(at*.61,13.));}
// Covers a hit with water to the share `pool`: a dark floor from above, a mirror from the side.
void flood(inout HitPayload h,vec3 p,vec3 d,float pool) {
    if(pool<=0.)return;
    float t=frame.effects.x*.55;
    vec2 ripple=.012*(vec2(noise3(vec3(p.xz*5.3,t)),noise3(vec3(p.zx*5.3,t+7.)))-.5);
    vec3 still=normalize(mix(h.normal,normalize(vec3(ripple.x,1.,ripple.y)),pool));
    if(dot(still,d)<0.)h.normal=still;
    h.albedo*=1.-.36*pool;
    // More than clear water returns, for the oil on it. The tracer takes its own share off at a steep look.
    float slant=1.-clamp(-dot(d,h.normal),0.,1.),share=.15+.85*pow(slant,4.);
    h.reflectivity=mix(h.reflectivity,min(.97,share/(.36+.64*pow(slant,2.6))),pool);
}
// Gives a hit on one of these materials its colour, relief and shine. The relief tilts the normal against the
// slope of the height, taken over a step that grows with the distance so that far walls do not sparkle.
void dress(inout HitPayload h,vec3 p,vec3 d) {
    if(h.material==kMirror) {
        float haze=.035+.085*smoothstep(.42,.82,noise3(p*2.7))+.025*noise3(p*vec3(17.,.8,17.));
        h.glow=haze;
        h.albedo*=1.-haze;
        return;
    }
    vec3 n=abs(h.normal);
    if(!earthen(h.material)) {
        if(industrial(h.material)) {
            bool horiz=n.y>.68;
            vec3 right=horiz?vec3(1,0,0):(n.x>n.z?vec3(0,0,1):vec3(1,0,0));
            vec3 up=horiz?vec3(0,0,1):vec3(0,1,0);
            vec2 uv=vec2(dot(p,right),dot(p,up));
            float reach=h.t*length(frame.up.xyz)*2./float(TRACE_HEIGHT)/max(.15,abs(dot(d,h.normal)));
            float step=max(.0022,reach*1.5);
            vec3 here=industrialProfile(h.material,uv,h.normal.y>.65);
            float du=industrialProfile(h.material,uv+vec2(step,0.),h.normal.y>.65).x-here.x;
            float dv=industrialProfile(h.material,uv+vec2(0.,step),h.normal.y>.65).x-here.x;
            float depth=h.material==kConcrete?.0075:h.material==kDeck?.0045:(h.material==kCeramic||h.material==kBasinTile)?.0045:
                        h.material==kPanel?.0038:(h.material==kSteel||h.material==kOxide)?.0020:.0016;
            vec3 slope=(right*du+up*dv)*(depth/step)*clamp(.028/max(reach,.0001),0.,1.);
            slope*=min(1.,1.15/max(length(slope),.00001));
            vec3 tilted=normalize(h.normal-slope);
            if(dot(tilted,d)<0.)h.normal=tilted;
            h.reflectivity*=mix(.85,1.25,here.y)*(1.-.72*here.z);
        }
        if(n.y>.85 && h.normal.y>.85 && (h.material==kSteel || h.material==kDeck || h.material==kCeramic || h.material==kBasinTile)) {
            float low=hollow(p.xz),damp=smoothstep(.58,.82,low);
            float baseScale=(h.material==kCeramic || h.material==kBasinTile)?.72:.58;
            h.reflectivity=mix(h.reflectivity*baseScale,max(h.reflectivity*1.35,.26),damp);
            vec3 flatUp=vec3(0.,sign(h.normal.y),0.);
            vec3 smoothed=normalize(mix(h.normal,flatUp,.76*damp));
            if(dot(smoothed,d)<0.)h.normal=smoothed;
            float wet=seepage[clamp(int(hud.portal.y),0,8)];
            if(wet>0. && h.normal.y>0.) {
                // The damp darkens the floor, and where that is lowest the water covers it, with a ragged edge.
                h.albedo*=1.-.2*damp;
                float edge=1.24-.32*wet;
                if(low>.7)flood(h,p,d,smoothstep(edge,edge+.04,low+.10*noise3(vec3(p.xz*2.3,5.))+.05*noise3(vec3(p.xz*9.,8.))));
            }
        }
        return;
    }
    vec3 right=n.y>.68?vec3(1,0,0):(n.x>n.z?vec3(0,0,1):vec3(1,0,0));
    vec3 up=n.y>.68?vec3(0,0,1):vec3(0,1,0);
    vec2 uv=vec2(dot(p,right),dot(p,up));
    if(h.material==kWood&&n.y<=.68&&n.x>n.z){uv=vec2(uv.y,uv.x);vec3 t=right;right=up;up=t;} // boards lie along a beam
    float reach=h.t*length(frame.up.xyz)*2./float(TRACE_HEIGHT)/max(.15,abs(dot(d,h.normal)));
    float step=max(.0025,reach*1.5);
    vec3 here=earthProfile(h.material,uv);
    float du=earthProfile(h.material,uv+vec2(step,0)).x-here.x,dv=earthProfile(h.material,uv+vec2(0,step)).x-here.x;
    // Metres between the lowest and the highest point of each material.
    float depth=h.material==kBrick?.011:h.material==kWood?.004:h.material==kRust?.006:h.material==kCobble?.03:
                h.material==kSandstone?.022:h.material==kMarble?.0015:h.material==kMossy?.02:
                h.material==kSnow?.05:h.material==kIce?.006:h.material==kBasalt?.03:h.material==kFlesh?.035:.005;
    vec3 slope=(right*du+up*dv)*(depth/step)*clamp(.03/max(reach,.0001),0.,1.);
    slope*=min(1.,1.4/max(length(slope),.00001));
    vec3 tilted=normalize(h.normal-slope);
    if(dot(tilted,d)<0.)h.normal=tilted;

    float height=here.x,tone=here.y,joint=here.z;
    vec3 c=h.albedo;
    float shine=.02,glow=0.,pool=0.;
    if(h.material==kBrick) {
        c=mix(c*(.5+.8*tone),vec3(.33,.31,.28),joint)*(.8+.3*noise3(vec3(uv*.7,3.)));
        c=mix(c,vec3(.05,.045,.04),.5*smoothstep(.55,.9,noise3(vec3(uv.x*.6,uv.y*.25,21.)))); // soot runs down
    } else if(h.material==kWood) {
        c*=(.42+.95*tone)*mix(1.,.22,joint);
        shine=.04+.08*(1.-joint)*tone;
    } else if(h.material==kRust) {
        float rust=smoothstep(.5,.85,tone+.25*noise3(vec3(uv*17.,9.)));
        c=mix(vec3(.21,.22,.23),c*vec3(.95,.55,.32),rust)*(.6+.5*height)*mix(1.,.3,joint);
        shine=mix(.075,.012,rust);
    } else if(h.material==kCobble) {
        c*=(.5+.75*tone)*mix(1.,.22,joint);
        shine=.03+.05*height*(1.-joint); // worn tops
        float wet=n.y>.85 && h.normal.y>0.?seepage[clamp(int(hud.portal.y),0,8)]:0.;
        if(wet>0.) {
            // Water fills the joints first, and only the highest stones stand out of a puddle.
            float low=wet*smoothstep(.45,1.05,hollow(p.xz));
            pool=smoothstep(-.10,.02,1.15*low-.18-height);
            c*=1.-.35*smoothstep(.1,.5,low);
            shine+=.10*smoothstep(.1,.6,low);
        }
    } else if(h.material==kSandstone) {
        c*=(.72+.45*tone)*mix(1.,.45,joint)*(.8+.3*noise3(vec3(uv*.4,23.)));
    } else if(h.material==kMarble) {
        // On a floor dark and light slabs alternate; both are polished enough to mirror the room.
        bool dark=n.y>.68&&mod(floor(uv.x/.92)+floor(uv.y/.92),2.)>.5;
        c=mix(dark?c*vec3(.16,.22,.2):c,dark?vec3(.75,.72,.6):c*vec3(.35,.33,.36),tone*.8)*mix(1.,.3,joint);
        shine=.28*(1.-joint);
    } else if(h.material==kMossy) {
        c=mix(c*(.55+.6*height)*mix(1.,.4,joint),vec3(.10,.19,.05)*(.6+.8*height),tone);
    } else if(h.material==kSnow) {
        // Blue in the hollows; here and there a crystal catches the light.
        c*=mix(vec3(.66,.76,.95),vec3(1.),height);
        shine=.03+.5*smoothstep(.9,.97,tone);
        height=1.;
    } else if(h.material==kIce) {
        c=mix(c*(.5+.6*tone),vec3(.86,.95,1.),joint*.75);
        shine=.34*(1.-.6*joint);
        height=1.;
    } else if(h.material==kBasalt) {
        // Something still burns in the joints, and breathes.
        float ember=joint*smoothstep(.4,.7,noise3(vec3(uv*.55,frame.effects.x*.12+53.)));
        c=mix(c*(.5+.7*tone)*mix(1.,.3,joint),vec3(1.,.3,.05),ember);
        glow=1.3*ember;
        shine=.05*(1.-joint);
        height=mix(height,1.,ember);
    } else if(h.material==kFlesh) {
        c=mix(c*(.55+.6*height)*mix(1.,.35,joint),vec3(.2,.02,.12),.7*tone);
        shine=.1+.1*height;
    } else {
        c=mix(c*(.8+.3*tone),vec3(.45,.21,.15),joint)*(.75+.35*noise3(vec3(uv*.5,17.)));
    }
    // Light does not reach the bottom of a joint.
    h.albedo=c*(.55+.45*smoothstep(0.,.5,height));
    h.reflectivity=shine*(n.y>.85?(h.material==kIce?.74:h.material==kMarble?.72:.45):1.);
    h.glow=glow;
    flood(h,p,d,pool);
}
// How tight the highlight of a material is.
float shininess(uint m){return m==kMarble||m==kIce?140.:m==kSnow?90.:m==kFlesh?55.:m==kBasalt?28.:m==kWood?70.:m==kCobble?48.:m==kRust?22.:m==kBrick||m==kPlaster||m==kSandstone||m==kMossy?9.:36.;}
vec3 finish(HitPayload h,vec3 p) {
    if(earthen(h.material))return h.albedo;
    vec3 n=abs(h.normal);
    vec2 uv=n.y>.68?p.xz:(n.x>n.z?p.zy:p.xy);
    float stains=noise3(p*1.43)+.46*noise3(p*4.6);
    // Filter subpixel grains, especially on walls seen at a grazing angle.
    vec3 toEye=frame.eye.xyz-p;
    float distance=max(length(toEye),.001);
    float footprint=2.*length(frame.up.xyz)*distance /
                    (float(TRACE_HEIGHT)*max(.12,abs(dot(toEye/distance,h.normal))));
    float grain=finishGrain(uv,footprint,h.material);
    vec3 base=h.albedo;
    if(h.material==kPanel){
        // Painted steel cassettes with a recessed lip, fasteners, runoff and chipped primer.
        vec2 size=vec2(2.4,1.45),panel=uv/size;
        vec2 edge=(.5-abs(fract(panel)-.5))*size;
        float lip=min(edge.x,edge.y);
        float tone=cellHash(panel,71);
        float runoff=noise3(vec3(uv*vec2(6.7,.34),31.));
        float soot=(1.-smoothstep(1.2,2.4,p.y))*(.33+.36*runoff);
        float wear=smoothstep(.76,1.14,stains+.34*runoff-.6*grain);
        float band=1.-smoothstep(.006,.018,abs(lip-.075));
        float bolt=1.-smoothstep(.012,.026,length(edge-.119));
        base=mix(vec3(.32,.385,.418),vec3(.61,.625,.58),tone*.65+.22);
        base*=.69+.17*grain+.21*stains+.11*runoff;
        base*=1.-.41*wear-soot*.57;
        base*=.42+.58*smoothstep(.008,.025,lip);
        base*=1.-.36*band-.72*bolt;
        base+=vec3(.09,.08,.063)*(1.-smoothstep(.002,.011,abs(lip-.089)));
    }else if(h.material==kConcrete) {
        vec2 panel=(uv+vec2(floor(uv.y/1.7)*1.43,0))/vec2(3.66,1.7);
        float joint=max(seam(panel.x,.003),seam(panel.y,.005));
        float run=noise3(vec3(uv.x*3.5,uv.y*.22,8.));
        base*= (.52+.42*stains+.16*grain)*mix(1.,.4,joint)*(.70+.42*run);
        vec2 anchor=abs(fract(panel)-.5)-vec2(.45,.402);
        base*=mix(.5,1.,smoothstep(.012,.025,length(anchor*vec2(1.9,1))));
    } else if(h.material==kDeck || h.material==kSteel || h.material==kOxide) {
        float joint=0.;
        if(h.material==kDeck && n.y>.65) {
            vec2 plate=uv/vec2(1.7,2.4);
            joint=max(seam(plate.x,.005),seam(plate.y,.006));
            vec2 d=fract(vec2(uv.x+uv.y,uv.x-uv.y)*6.5)-.5;
            base*=.86+.19*smoothstep(.23,.43,abs(d.x)-abs(d.y)*.48);
            vec2 bolt=abs(fract(plate)-.5)-vec2(.456,.467);
            base*=mix(.36,1.,smoothstep(.011,.025,length(bolt)));
        }
        base=mix(base,vec3(.30,.128,.044),smoothstep(.88,1.17,stains)*.62);
        base*=(.65+.39*stains+.11*grain)*(1.-.71*joint);
    } else if(h.material==kHazard) {
        base=mix(vec3(.046,.052,.047),base,step(.50,fract((uv.x+uv.y)*1.75)));
        base*=.62+.25*stains+.15*grain;
    } else if(h.material==kCeramic || h.material==kBasinTile) {
        vec2 tile=uv*2.0;
        base*=.63+.26*stains+.11*grain;
        base*=1.-.65*max(seam(tile.x,.018),seam(tile.y,.018));
    }
    return base;
}
float caustics(vec2 p) {
    float t=frame.effects.x*.62;
    p+=p.x<10.?simSlope(p)*.50:liquidNormal(p).xz*.42;
    vec2 q=p*2.3+.62*vec2(sin(p.y*1.7+t),sin(p.x*2.17-t));
    float a=sin(q.x+sin(q.y-t)),b=cos(q.y+sin(q.x+t));
    return pow(max(0.,1.-abs(a-b)*1.38),7.);
}
