#ifndef SOFTWARE_BVH
layout(set=0,binding=kBindingScene) uniform accelerationStructureEXT scene;
#endif
layout(set=0,binding=kBindingGuide,rgba32f) uniform writeonly image2D guide;
layout(set=0,binding=kBindingAccumulation,rgba32f) uniform image2D accumulation;
layout(set=0,binding=kBindingWaves,std430) readonly buffer Waves {vec2 cells[];};
layout(set=0,binding=kBindingLamps,std430) readonly buffer Lamps {Lamp lamps[];};
layout(std430,set=0,binding=kBindingHud) readonly buffer HudStatus {HudPacket hud;};
layout(push_constant) uniform Inputs {FrameConstants frame;};
layout(set=0,binding=kBindingLight,rgba16f) uniform writeonly image2DArray light;
#include "noise.glsl"
const float eps=.002;
const vec3 mist=vec3(.021,.031,.035);
uint pcgHash(uint v) {
    uint s=v*747796405u+2891336453u;
    uint w=((s>>((s>>28u)+4u))^s)*277803737u;
    return (w>>22u)^w;
}
float rnd(inout uint rng) {rng=pcgHash(rng); return float(rng>>8u)/16777216.;}
void basis(vec3 n,out vec3 t,out vec3 b) {
    float s=n.z>=0.?1.:-1., a=-1./(s+n.z), c=n.x*n.y*a;
    t=vec3(1.+s*n.x*n.x*a,s*c,-s*n.x); b=vec3(c,s+n.y*n.y*a,-n.y);
}
// Cosine-weighted BSDF sampling adapted from vulkan-rt-vs-pt-editor.
vec3 cosineBounce(vec3 n,inout uint rng) {
    float r=sqrt(rnd(rng)),phi=6.2831853*rnd(rng);
    vec3 t,b; basis(n,t,b);
    return normalize(t*(r*cos(phi))+b*(r*sin(phi))+n*sqrt(max(0.,1.-r*r)));
}
#ifdef SOFTWARE_BVH
#define TRACE_HEIGHT imageSize(accumulation).y
#else
#define TRACE_HEIGHT gl_LaunchSizeEXT.y
#endif
// Width of a primary ray per metre of its way.
float pixelSpread() {return 2.*length(frame.up.xyz)/float(TRACE_HEIGHT);}
Lamp lampAt(int i,int end);
float luminance(vec3 c);
bool seesLamp(vec3 origin,vec3 delta);
#include "surfaces.glsl"
HitPayload traceSurface(vec3 o,vec3 d,uint mask);
bool visible(vec3 o,vec3 d,float distance);
float luminance(vec3 c){return dot(c,vec3(.2126,.7152,.0722));}
vec3 fog(vec3 c,float distance){return mix(mist,c,exp(-max(0.,distance)*.012));}
const vec2 rim[8]=vec2[](
    vec2(1,0),vec2(.7071,.7071),vec2(0,1),vec2(-.7071,.7071),
    vec2(-1,0),vec2(-.7071,-.7071),vec2(0,-1),vec2(.7071,-.7071)
);
bool seesLamp(vec3 origin,vec3 delta) {
    float dist=max(length(delta),eps);
    return visible(origin,delta/dist,dist);
}
float diskVisibility(vec3 origin,vec3 delta,vec3 tangent,vec3 bitangent) {
    uint mask=0u;
    vec2 gradient=vec2(0);
    float center=seesLamp(origin,delta)?1.:0.;
    // Uniform regions need only the centre and four cardinal probes. Refine mixed visibility.
    for(int pass=0;pass<2;pass++) {
        for(int i=pass;i<8;i+=2) {
            if(seesLamp(origin,delta+tangent*rim[i].x+bitangent*rim[i].y)) {
                mask|=1u<<i;
                gradient+=rim[i];
            }
        }
        if(pass==0 && mask==0x55u && center==1.) return 1.;
        if(pass==0 && mask==0u && center==0.) return 0.;
    }

    // A single silhouette cutting the emitter produces a circular segment.
    // Locate the cut and integrate its area instead of quantizing the shadow to a ray count.
    uint shifted=((mask<<1u)|(mask>>7u))&255u;
    if(bitCount(mask^shifted)==2) {
        vec2 axis=normalize(gradient);
        vec3 diameter=tangent*axis.x+bitangent*axis.y;
        float low=center>0.?-1.:0., high=center>0.?0.:1.;
        for(int i=0;i<6;i++) {
            float mid=.5*(low+high);
            if(seesLamp(origin,delta+mid*diameter)) high=mid;
            else low=mid;
        }
        float cut=.5*(low+high);
        return (acos(cut)-cut*sqrt(max(0.,1.-cut*cut)))/3.14159265;
    }
    // Multiple silhouettes or a small blocker inside the disk: integrate along its spokes.
    float area=0.;
    for(int i=0;i<8;i++) {
        float tip=float((mask>>i)&1u);
        if(tip==center) {area+=tip;continue;}
        vec3 radius=tangent*rim[i].x+bitangent*rim[i].y;
        float low=0.,high=1.;
        for(int j=0;j<4;j++) {
            float mid=.5*(low+high);
            if(seesLamp(origin,delta+radius*mid)==(center>0.)) low=mid;
            else high=mid;
        }
        float edge=.5*(low+high);
        area+=mix(tip,center,edge*edge);
    }
    return area*.125;
}
// A microfacet highlight over a diffuse body. Seen at a glancing angle it draws out towards the lamp, as on any worn
// floor. `power` is the tightness of the highlight, and `size` the angular radius of the lamp.
vec3 lampResponse(vec3 delta,vec3 n,vec3 inDir,vec3 color,float gloss,float power,float size) {
    float d2=max(dot(delta,delta),eps*eps);
    vec3 l=delta*inversesqrt(d2),half_=normalize(l-inDir);
    float ndl=max(0.,dot(n,l)),ndv=max(.05,-dot(n,inDir)),ndh=max(0.,dot(n,half_));
    float sharp=sqrt(2./(power*(1.+50.*gloss*gloss)+2.)),a=min(1.,sharp+.3*size),a2=a*a,k=.5*a;
    float lobe=ndh*ndh*(a2-1.)+1.,f0=.015+.42*gloss;
    float spec=min(a2/(lobe*lobe),90.)*.25/((ndl*(1.-k)+k)*(ndv*(1.-k)+k))*(sharp/a);
    spec*=f0+(1.-f0)*min(1.,8.*gloss)*pow(1.-clamp(dot(l,half_),0.,1.),5.);
    // A polished surface mirrors the lamp itself, so there is less left for the highlight to stand for.
    spec*=1.-.75*smoothstep(.08,.26,gloss);
    return (color+spec)*(ndl/(1.5+d2));
}
// ---- The skins of characters: a microfacet highlight over a diffuse body ----
struct Finish {vec3 body,f0; float rough,open;};
Finish finishOf(HitPayload h,vec3 color) {
    vec4 f=unpackUnorm4x8(h.finish);
    return Finish(color*(1.-f.y),mix(vec3(.042),color,f.y),f.x,f.z);
}
vec3 fresnel(vec3 f0,float c) {float k=1.-clamp(c,0.,1.);return f0+(1.-f0)*(k*k*k*k*k);}
// `size` is the angular radius of the light: a near lamp makes a broader highlight.
vec3 facetResponse(Finish m,vec3 delta,vec3 n,vec3 inDir,float size) {
    float d2=max(dot(delta,delta),eps*eps);
    vec3 l=delta*inversesqrt(d2),half_=normalize(l-inDir);
    float ndl=max(0.,dot(n,l)),ndv=max(.06,-dot(n,inDir)),ndh=max(0.,dot(n,half_));
    float a=clamp(m.rough*m.rough+.35*size,.003,1.),a2=a*a,k=.5*a;
    float lobe=ndh*ndh*(a2-1.)+1.;
    float spec=min(a2/(lobe*lobe),60.)*.25/((ndl*(1.-k)+k)*(ndv*(1.-k)+k))*sqrt(m.rough*m.rough/a);
    return (m.body+fresnel(m.f0,dot(l,half_))*spec)*(ndl/(1.5+d2));
}
// How clearly a polished part mirrors the room, by colour.
vec3 mirrorShare(HitPayload h,vec3 inDir) {
    if(h.finish==0u) return vec3(h.reflectivity>.04?h.reflectivity*(.36+.64*pow(1.-clamp(dot(-inDir,h.normal),0.,1.),2.6)):0.);
    vec4 f=unpackUnorm4x8(h.finish);
    return fresnel(mix(vec3(.042),h.albedo,f.y),-dot(inDir,h.normal))*(smoothstep(.40,.12,f.x)*f.z);
}
Lamp lampAt(int i,int end){if(i<end)return lamps[i];return hud.flashes[i-end];}
// A flash is gone before light gathered over several frames could follow it.
bool passing(Lamp lamp,int i,int end){return i>=end && lamp.gate.y==0u;}
// What a surface returns of light that comes from all around.
vec3 returned(HitPayload h,vec3 color) {
    if(h.finish==0u)return color;
    Finish made=finishOf(h,color);
    return made.body*made.open;
}
// `gathered`: the light from all around is traced for this surface and added later, except that of flashes.
vec3 illuminate(HitPayload h,vec3 p,vec3 inDir,vec3 color,inout uint rng,bool soft,bool gathered) {
    vec3 n=h.normal;
    bool fine=h.finish!=0u;
    Finish made; vec3 mirrored=vec3(0),sheen=vec3(0),around=vec3(0); float tight=1.;
    if(fine){made=finishOf(h,color);mirrored=reflect(inDir,n);tight=mix(26.,2.5,sqrt(made.rough));}
    // Choose the three most influential lamps of the sector at the surface, including orientation. The
    // short-lived flashes of the fight are numbered after them and compete only among themselves: if one of
    // them could push a lamp out of the three, the light of that lamp would blink whenever a shot is fired.
    ivec3 ids=ivec3(-1); vec3 scores=vec3(0); vec3 fill=vec3(0);
    int first=int(frame.effects.y),end=int(frame.counters.w);
    int flash=-1; float flashScore=0.;
    for(int i=first;i<end+int(hud.counts.z);i++) {
        Lamp lamp=lampAt(i,end);
        if(lamp.gate.x!=0u && hud.transmission[lamp.gate.x-1u]<=0.)continue;
        vec3 delta=lamp.position.xyz-p;
        float d2=max(.35,dot(delta,delta)), ndl=max(0.,dot(n,delta)*inversesqrt(d2));
        vec3 irradiance=lampEnergy(lamp)*(ndl/(2.+d2));
        if(!gathered || passing(lamp,i,end))fill+=irradiance;
        if(fine) {
            // The floor and the walls throw light back at a figure from all sides, and every lamp of the room shows
            // in the polish of armour, not only the three that light it.
            vec3 passed=lampEnergy(lamp)/(2.+d2);
            around+=passed;
            sheen+=passed*pow(.5+.5*dot(mirrored,delta)*inversesqrt(max(dot(delta,delta),1e-6)),tight);
        }
        float s=luminance(lamp.energy.rgb)*(ndl/(2.+d2));
        if(lamp.gate.x!=0u)s*=smoothstep(0.,1.,hud.transmission[lamp.gate.x-1u]);
        if(i>=end){if(s>flashScore){flashScore=s;flash=i;}continue;}
        if(s>scores.x){scores=scores.xxy; ids=ids.xxy; scores.x=s; ids.x=i;}
        else if(s>scores.y){scores.z=scores.y; ids.z=ids.y; scores.y=s; ids.y=i;}
        else if(s>scores.z){scores.z=s;ids.z=i;}
    }
    // Secondary fill must not wash out the shadows of bright, partially hidden lamps.
    vec3 bounce=fill/(1.+.38*fill);
    vec3 lit=color*((gathered?vec3(0.):vec3(.040,.047,.058)*(1.+.34*n.y))+.086*bounce);
    if(fine) {
        vec3 near=around/(1.+.38*around);
        lit=made.body*((gathered?vec3(0.):vec3(.058,.067,.080)*(1.+.34*n.y)+.15*near*(1.-.3*n.y))+.10*bounce)*made.open;
        vec3 room=vec3(.070,.082,.098)*(1.+.5*mirrored.y)+.16*near*(1.-.3*mirrored.y)+.42*sheen/(1.+.42*sheen)*mix(.55,1.,made.rough);
        lit+=room*fresnel(made.f0,.35*made.rough-dot(inDir,n))*(made.open*made.open);
    }
    for(int i=0;i<4;i++) {
        int id=i<3?ids[i]:flash; // the fourth is the strongest flash, if there is one
        if(id<0) continue;
        Lamp lamp=lampAt(id,end);lamp.energy.rgb=lampEnergy(lamp);
        vec3 delta=lamp.position.xyz-p;
        float visibility;
        vec3 origin=p+n*eps;
        // Rays are what a frame costs. In real time only the strongest lamp casts a shadow with a soft edge,
        // and a lamp that adds less than a twentieth of what the strongest does casts none.
        bool traced=(frame.state.x&1u)!=0u;
        if(soft && (traced || i==0)) {
            vec3 t,b; basis(normalize(delta),t,b);
            if((frame.state.x&1u)!=0u) {
                float phi=6.28318*rnd(rng),r=sqrt(rnd(rng))*lamp.position.w;
                delta+=r*(t*cos(phi)+b*sin(phi));
                visibility=seesLamp(origin,delta)?1.:0.;
            } else {
                visibility=diskVisibility(origin,delta,t*lamp.position.w,b*lamp.position.w);
            }
        } else visibility=seesLamp(origin,delta)?1.:0.;
        if(i==3 && h.motionTag==1u)visibility*=.3; // its own flash would burn out the weapon that made it
        lit+=visibility*lamp.energy.rgb*(fine?facetResponse(made,delta,n,inDir,lamp.position.w/max(length(delta),.2))*mix(1.,made.open,.4)
                                             :lampResponse(delta,n,inDir,color,h.reflectivity,shininess(h.material),
                                                           lamp.position.w/max(length(delta),.2)));
    }
    if(p.y<kWaterY && abs(p.x)<kPoolHalfX && abs(p.z)<kPoolHalfZ)
        lit+=color*vec3(.06,.48,.33)*(.11+1.7*caustics(p.xz+p.y*.45));
    if(h.material==kBasinTile)lit+=color*vec3(.12,.68,.54)*(.22+2.4*caustics(p.xz));
    return lit;
}
// ---- Bounced light and lit haze: a ray or two per pixel, which light.comp smooths ----
// Number `dimension` of a pixel, 0..1: far from those of its neighbours and from those of the frames before.
float even(ivec2 pixel,int dimension) {
    const float turn[5]=float[](.75487767,.56984029,.61803399,.61803399,.75487767);
    ivec2 at=(pixel+ivec2(23,41)*dimension)&63;
    uint word=blueNoise[(at.y*64+at.x)>>2];
    return fract((float((word>>(8*(at.x&3)))&255u)+.5)/256.+float(frame.counters.y&1023u)*turn[dimension]);
}
// Draws one of the steady lamps by its share of the light, with a single random number for all of them.
struct Draw {float pick,total; vec3 colour; int lamp;};
bool drawn(inout Draw draw,vec3 light,int i) {
    float s=luminance(light);
    if(s<=0.)return false;
    draw.total+=s;
    float share=s/draw.total;
    if(draw.pick>=share) {draw.pick=(draw.pick-share)/max(1.-share,1e-5);return false;}
    draw.pick/=share;
    draw.colour=light/s;
    draw.lamp=i;
    return true;
}
bool shutOff(Lamp lamp) {return lamp.gate.x!=0u && hud.transmission[lamp.gate.x-1u]<=0.;}
// The light that one ray into the hemisphere over a surface brings back, and the length of that ray.
vec4 surroundings(vec3 p,vec3 n,ivec2 pixel) {
    float phi=6.2831853*even(pixel,0),spread=even(pixel,1),r=sqrt(spread);
    vec3 t,b; basis(n,t,b);
    vec3 d=normalize(t*(r*cos(phi))+b*(r*sin(phi))+n*sqrt(max(0.,1.-spread)));
    HitPayload h=traceSurface(p+n*(2.*eps),d,5u); // neither glass and water nor the player's own body
    if(h.t<0.)return vec4(2.*mist,30.);
    vec3 at=p+d*h.t;
    if(emissive(h.material))return vec4(min(emission(h,at,d),vec3(3.5)),h.t);
    if(h.material==kTerminal)return vec4(.05,.12,.09,h.t);
    // The pattern of the surface hardly matters here, only its colour as a whole.
    vec3 colour=h.finish!=0u || h.material==kPaint?h.albedo:h.material==kPanel?vec3(.31,.34,.33):
                h.material==kMirror?vec3(.30):h.material==kHazard?.5*h.albedo:.8*h.albedo;
    vec3 fill=vec3(0),to=vec3(0);
    Draw draw=Draw(even(pixel,2),0.,vec3(0),-1);
    int end=int(frame.counters.w);
    for(int i=int(frame.effects.y);i<end+int(hud.counts.z);i++) {
        Lamp lamp=lampAt(i,end);
        if(passing(lamp,i,end) || shutOff(lamp))continue;
        vec3 delta=lamp.position.xyz-at;
        float d2=dot(delta,delta),facing=dot(h.normal,delta);
        if(facing<=0.)continue;
        vec3 light=lampEnergy(lamp)*(facing*inversesqrt(max(d2,1e-6))/(1.5+d2));
        fill+=light;
        if(drawn(draw,light,i))to=delta;
    }
    // Further bounces are only estimated, as light.comp does not follow them.
    vec3 lit=vec3(.040,.047,.058)*(1.+.34*h.normal.y)+.086*fill/(1.+.38*fill);
    if(draw.lamp>=0 && seesLamp(at+h.normal*(2.*eps),to))lit+=draw.colour*draw.total;
    // The air of the base adds a cool shimmer wherever there is room for it.
    return vec4(min(colour*(lit+2.4*h.glow),vec3(3.5))+vec3(.019,.026,.038)*smoothstep(0.,3.,h.t),h.t);
}
// How much of the light a metre of air throws about, by level: thin in orbit, thick over the lava.
const float airDensity[9]=float[](.0020,.0027,.0020,.0014,.0010,.0023,.0025,.0021,.0022);
// The light that the haze scatters into the ray before its first surface, and how far away on average. Unshadowed it
// follows from the lamps in closed form; a shadow ray from a point where a lamp counts tells how much of it is real.
// A lamp lights the haze about it and hardly the rest of the room, or a big hall would look like milk: beyond some
// metres that light falls off with the fourth power of the distance.
vec4 litHaze(vec3 o,vec3 d,float far,ivec2 pixel) {
    const float around=18.; // square metres
    vec3 sum=vec3(0),to=vec3(0);
    float along=0.,reach=1.,excess=1.; vec2 span=vec2(0);
    far=min(far,70.);
    Draw draw=Draw(even(pixel,3),0.,vec3(0),-1);
    int end=int(frame.counters.w);
    for(int i=int(frame.effects.y);i<end+int(hud.counts.z);i++) {
        Lamp lamp=lampAt(i,end);
        if(shutOff(lamp))continue;
        vec3 delta=lamp.position.xyz-o;
        float nearest=dot(delta,d),off=max(0.,dot(delta,delta)-nearest*nearest),beyond=max(-nearest,nearest-far);
        if(off+beyond*max(beyond,0.)>484.)continue; // too far from the ray to show
        float h=sqrt(off+1.5),w=sqrt(off+around);
        vec2 ends=vec2(-nearest,far-nearest),angles=atan(ends/h),wide=atan(ends/w);
        float plain=(angles.y-angles.x)/h,column=max(1e-6,(plain-(wide.y-wide.x)/w)*around/(around-1.5));
        vec3 light=lampEnergy(lamp)*column;
        if(passing(lamp,i,end)) {sum+=light;continue;}
        if(drawn(draw,light,i)) {to=lamp.position.xyz;along=nearest;reach=h;span=angles;excess=plain/column;}
    }
    float t=min(far,6.);
    if(draw.lamp>=0) {
        t=clamp(along+reach*tan(mix(span.x,span.y,even(pixel,4))),0.,far);
        vec3 at=o+d*t,delta=to-at;
        if(seesLamp(at,delta)) {
            // Haze scatters light forwards most of all, and drifts.
            float forward=1.12-.70*dot(d,delta)*inversesqrt(max(dot(delta,delta),1e-4));
            float drift=.55+.9*noise3(at*.42+frame.effects.x*vec3(.07,-.03,.05));
            excess*=around/(around+dot(delta,delta));
            sum+=draw.colour*(draw.total*excess*drift*.88*exp(-.012*t)/(forward*sqrt(forward)));
        }
    }
    sum*=airDensity[clamp(int(hud.portal.y),0,8)];
    return vec4(sum/(1.+.9*luminance(sum)),t); // a torch at arm's length is not to hide the room
}
vec3 extinction(vec3 tint,float distance) {return exp(-(vec3(.035)+(1.-tint)*.92)*distance);}
float fresnelGlass(vec3 d,vec3 n){return .043+.957*pow(1.-clamp(dot(-d,n),0.,1.),5.);}
vec3 waterGlint(vec3 p,vec3 reflected) {
    vec3 glint=vec3(0);
    int end=int(frame.counters.w);
    for(int i=int(frame.effects.y);i<end+int(hud.counts.z);i++) {
        Lamp light=lampAt(i,end);
        vec3 delta=light.position.xyz-p;
        float d2=max(dot(delta,delta),.01);
        float lobe=pow(max(0.,dot(delta*inversesqrt(d2),reflected)),135.);
        glint+=lampEnergy(light)*lobe/(1.+d2)*1.8;
    }
    return glint;
}
// The first surface when the light thrown on it by its surroundings is traced: what share of that light reaches the
// eye, and the sample.
struct Gathered {bool wanted; vec3 share; vec4 light;};
// One shared loop for primary, reflected and transmitted rays keeps the water and
// glass paths from expanding into nested copies of the lighting shader on the GPU.
vec3 realtime(vec3 o,vec3 d,HitPayload h,inout uint rng,ivec2 pixel,inout Gathered around) {
    vec3 sum=vec3(0),weight=vec3(1);
    vec3 reflectionOrigin=vec3(0),reflectionDir=vec3(0),reflectionWeight=vec3(0);
    bool hasReflection=false,wet=false;
    for(int branch=0;branch<2;branch++) {
        if(branch==1) {
            if(!hasReflection)break;
            o=reflectionOrigin;d=reflectionDir;weight=reflectionWeight;wet=false;
            h=traceSurface(o,d,15u);
        }
        for(int depth=0;depth<12;depth++) {
            if((branch!=0 || depth!=0) && hud.cloudCount>0u) {
                vec4 gas=fireVolume(o,d,h.t);
                sum+=weight*gas.rgb;
                weight*=1.-gas.a;
            }
            if(h.t<0.){sum+=weight*mist;break;}
            vec3 p=o+h.t*d+h.lift,smooth_=h.normal;
            dress(h,p-h.materialOffset,d);
            vec3 n=h.normal;
            if(wet) {
                vec3 trans=exp(-h.t*vec3(1.05,.38,.27));
                sum+=weight*(1.-trans)*vec3(.008,.062,.058);
                weight*=trans;
            } else {
                float trans=exp(-h.t*.012);
                sum+=weight*(1.-trans)*mist;weight*=trans;
            }
            if(h.material==kTerminal) {
                compositeTerminal(h,p,sum,weight);
                o=p+d*(2.*eps);
            } else if(emissive(h.material)){sum+=weight*emission(h,p,d);break;}
            else if(h.material==kWater || h.material==kGlass) {
                bool water=h.material==kWater;
                bool entering=h.frontFace!=0u;
                bool topWater=water && abs(n.y)>.99;
                if(topWater)n=liquidNormal(p.xz)*(entering?1.:-1.);
                else if(!water && !entering)weight*=extinction(h.albedo,h.t);
                float ior=water?1.333:kGlassIor;
                vec3 transmitted=refract(d,n,entering?1./ior:ior);
                vec3 reflected=reflect(d,n);
                if(topWater && entering){reflected.y=max(.012,reflected.y);reflected=normalize(reflected);}
                if(water)sum+=weight*waterGlint(p,reflected);
                vec3 offset=topWater?vec3(0,entering?eps:-eps,0):n*eps;
                if(dot(transmitted,transmitted)<.0001) {o=p+offset;d=reflected;}
                else {
                    if(branch==0 && !hasReflection) {
                        float f=water?.025+.975*pow(1.-clamp(dot(-d,n),0.,1.),5.):fresnelGlass(d,n);
                        reflectionOrigin=p+offset;reflectionDir=reflected;reflectionWeight=weight*f;hasReflection=true;
                        weight*=1.-f;
                    }
                    o=p-offset;d=transmitted;
                    if(water)wet=entering;
                }
            } else if(h.material==kMirror) {
                sum+=weight*illuminate(h,p,d,vec3(.16)*h.glow,rng,false,false);
                weight*=h.albedo;o=p+n*eps;d=reflect(d,n);
            } else {
                bool first=branch==0 && depth==0,gathered=first && around.wanted;
                vec3 mirror=first && h.t<44.?mirrorShare(h,d):vec3(0.);
                vec3 surface=finish(h,p-h.materialOffset);
                sum+=weight*(1.-mirror)*(illuminate(h,p,d,surface,rng,first,gathered)+surface*h.glow*2.4);
                if(gathered) {
                    around.share=weight*(1.-mirror)*returned(h,surface);
                    around.light=surroundings(p,smooth_,pixel); // relief would only add noise
                }
                if(max(mirror.r,max(mirror.g,mirror.b))<.012)break;
                weight*=mirror;o=p+n*eps;d=reflect(d,n);
            }
            if(depth==11){sum+=weight*mist;break;}
            h=traceSurface(o,d,15u);
        }
    }
    return sum;
}
vec3 pathTrace(vec3 o,vec3 d,HitPayload h,inout uint rng) {
    vec3 sum=vec3(0),weight=vec3(1); bool submerged=false;
    int diffuseHits=0;
    for(int bounce=0;bounce<9;bounce++) {
        if(bounce!=0 && hud.cloudCount>0u) {
            vec4 gas=fireVolume(o,d,h.t);
            sum+=weight*gas.rgb;
            weight*=1.-gas.a;
        }
        if(h.t<0.){sum+=weight*mist;break;}
        vec3 p=o+d*h.t+h.lift;
        dress(h,p-h.materialOffset,d);
        vec3 n=h.normal;
        if(submerged) {
            vec3 trans=exp(-h.t*vec3(1.05,.38,.27));
            sum+=weight*(1.-trans)*vec3(.008,.062,.058);
            weight*=trans;
        }
        if(h.material==kTerminal) {
            compositeTerminal(h,p,sum,weight);
            o=p+d*(2.*eps);
        } else if(emissive(h.material)){sum+=weight*emission(h,p,d);break;}
        else if(h.material==kGlass || h.material==kMirror) {
            if(h.material==kMirror){sum+=weight*illuminate(h,p,d,vec3(.16)*h.glow,rng,false,false);d=reflect(d,n);weight*=h.albedo;}
            else {
                if(h.frontFace==0u)weight*=extinction(h.albedo,h.t);
                vec3 tr=refract(d,n,h.frontFace!=0u?1./kGlassIor:kGlassIor);
                d=dot(tr,tr)<.001 || rnd(rng)<fresnelGlass(d,n)?reflect(d,n):tr;
            }
            o=p+eps*d;
        } else if(h.material==kWater) {
            bool topWater=abs(n.y)>.99;
            if(topWater)n=liquidNormal(p.xz)*(h.frontFace!=0u?1.:-1.);
            float f=.025+.975*pow(1.-clamp(dot(-d,n),0.,1.),5.);
            vec3 tr=refract(d,n,submerged?1.333:1./1.333);
            if(dot(tr,tr)<.01 || rnd(rng)<f) d=reflect(d,n);
            else {d=tr;submerged=h.frontFace!=0u;}
            o=p+(topWater?vec3(0,submerged?-eps:eps,0):eps*d);
        } else {
            vec3 albedo=finish(h,p-h.materialOffset);
            sum+=weight*(1.-h.reflectivity)*(illuminate(h,p,d,albedo,rng,true,false)+albedo*h.glow*2.4);
            if(++diffuseHits>=4)break;
            if(h.finish!=0u) {
                Finish m=finishOf(h,albedo);
                vec3 f=fresnel(m.f0,-dot(d,n));
                float share=clamp(luminance(f)/max(luminance(f)+luminance(m.body),1e-4),.05,.95);
                if(rnd(rng)<share) {
                    // A facet from the distribution of the highlight.
                    float a=m.rough*m.rough,u=rnd(rng),c=sqrt((1.-u)/(1.+(a*a-1.)*u)),q=sqrt(max(0.,1.-c*c)),phi=6.2831853*rnd(rng);
                    vec3 t,b; basis(n,t,b);
                    d=reflect(d,normalize(t*(q*cos(phi))+b*(q*sin(phi))+n*c));
                    if(dot(d,n)<=0.)break;
                    weight*=f/share;
                } else {d=cosineBounce(n,rng);weight*=m.body/(1.-share);}
            }
            else if(rnd(rng)<h.reflectivity) {d=reflect(d,n);weight*=mix(vec3(1),albedo,.28);}
            else {d=cosineBounce(n,rng);weight*=albedo;}
            o=p+n*eps;
        }
        if(bounce==8) break;
        h=traceSurface(o,normalize(d),15u);
    }
    return min(sum,vec3(16));
}
// Approximate single scattering around the practicals; clip the integral at the first surface.
// Integrate a finite column only where the camera ray crosses the local bounding sphere.
// Trace the pendant through dusty air. A blocker between the light and the centre of
// the sampled column interrupts the shaft even when it is outside the camera ray.
float shaftDensity(vec3 o,vec3 d,float farT) {
    vec3 source=hud.shaft.xyz-vec3(0,.21,0);
    vec3 rel=source-o;
    vec3 mid=rel-vec3(0,1.9,0);
    float along=dot(mid,d);
    float disc=5.76-dot(mid,mid)+along*along;
    if(disc<=0.)return 0.;
    float begin=max(0.,along-sqrt(disc)),end=min(farT,along+sqrt(disc));
    if(end<=begin)return 0.;
    float stepT=(end-begin)/10.,sum=0.,moment=0.;
    for(int i=0;i<10;++i) {
        float t=begin+(float(i)+.5)*stepT;
        vec3 v=d*t-rel;
        float z=-v.y;
        if(z<=0.||z>3.85)continue;
        vec2 off=v.xz-vec2(.10,.04)*z;
        float width=.34+.24*z;
        float u=max(0.,1.-dot(off,off)/(width*width));
        float dust=u*u*(1.-z/3.85);
        sum+=dust;
        moment+=t*dust;
    }
    if(sum<=.001)return 0.;
    vec3 p=o+d*(moment/sum);
    if(!seesLamp(p,source-p))return 0.;
    float swirl=noise3((p-source)*vec3(4.,2.,4.)+frame.effects.x*vec3(.18,-.21,.09));
    return sum*stepT*(.45+1.2*swirl);
}
vec3 scattering(vec3 o,vec3 d,float farT) {
    vec3 sum=vec3(0);
    for(uint i=uint(frame.effects.y);i<frame.counters.w;i++){
        vec3 rel=lamps[i].position.xyz-o;
        float t=dot(rel,d);
        if(t<0. || t>farT+1.8) continue;
        vec3 off=rel-t*d;
        float d2=dot(off,off);
        vec3 energy=lampEnergy(lamps[i]);
        sum+=energy*(.0016*exp(-d2*1.5)+.00038*exp(-d2*.14))*smoothstep(-1.8,.9,farT-t);
        // Faint drifting dust in the cone directly below a hanging fixture.
        if(rel.y>1.8 && lamps[i].position.w>.3 && d2<13. && farT>t) {
            vec3 local=rel-vec3(0,1.8,0);
            float along=clamp(dot(local,d),0.,farT);
            vec3 v=along*d-rel;
            float radius=.28-.29*v.y;
            float cone=1.-smoothstep(.0,max(.08,radius),length(v.xz));
            float height=smoothstep(.15,.75,-v.y)*(1.-smoothstep(2.2,4.6,-v.y));
            if(cone*height>0.) {
                float dust=noise3(v*vec3(3.2,.9,3.2)+frame.effects.x*vec3(.12,.06,-.1));
                sum+=energy*(.0018*cone*height*(.45+dust)*smoothstep(0.,1.,farT-along));
            }
        }
    }
    return sum;
}
vec2 sampleLensDisk(inout uint rng) {
    float u1=2.*rnd(rng)-1., u2=2.*rnd(rng)-1.;
    if(u1==0. && u2==0.) return vec2(0.);
    float r, phi;
    if(abs(u1)>abs(u2)) { r=u1; phi=.78539816*(u2/u1); }
    else { r=u2; phi=1.57079633-.78539816*(u1/u2); }
    return r*vec2(cos(phi),sin(phi));
}
void renderPixel(ivec2 pixel, ivec2 extent) {
    uint rng=pcgHash(uint(pixel.x)+pcgHash(uint(pixel.y)+pcgHash(frame.counters.y)));
    bool pt=(frame.state.x&1u)!=0u;
    bool dof=hud.cameraFx.z>0.;
    bool taa=!pt && !dof && hud.temporal.z>1.5;
    vec2 jitter=(pt || dof)?vec2(rnd(rng),rnd(rng)):(vec2(.5)+(taa?hud.temporal.xy:vec2(0.)));
    vec2 ndc=(vec2(pixel)+jitter)/vec2(extent)*2.-1.;
    vec3 o=frame.eye.xyz, d=normalize(frame.forward.xyz+ndc.x*frame.right.xyz-ndc.y*frame.up.xyz);
    if(dof) {
        vec3 fwd=normalize(frame.forward.xyz);
        vec3 lensRight=normalize(frame.right.xyz);
        vec3 lensUp=normalize(frame.up.xyz);
        float focusDist=max(.35,hud.cameraFx.w);
        vec3 focalPoint=o+d*(focusDist/max(.15,dot(d,fwd)));
        vec2 lens=sampleLensDisk(rng)*hud.cameraFx.z;
        o+=lensRight*lens.x+lensUp*lens.y;
        d=normalize(focalPoint-o);
    }
    // In gameplay (mask 23) the eye sees the held weapon (bit 16) and not the player's body (bit 8); in Photo Mode
    // it sees the 3rd-person body from outside (mask 15, flag 32) or hides both when inside the head (mask 7, flag 64).
    uint primaryMask=(frame.state.x&32u)!=0u?15u:((frame.state.x&64u)!=0u?7u:23u);
    HitPayload first=traceSurface(o,d,primaryMask);
    vec4 gas=fireVolume(o,d,first.t);
    vec4 geometry=vec4(0.);
    if(first.t>0.) {
        if(pt) geometry=vec4(first.normal,first.t);
        else {
            // The sky enclosure is a background, not a corner that can cast contact shadows.
            bool reactive=first.material==kStarfield ||
                          first.material==kWater || first.material==kGlass || first.material==kMirror ||
                          first.material==kPortal || gas.a>.001 || first.material==kLava ||
                          first.material==kCoolant || first.material==kTerminal;
            float nScale=first.motionTag==1u?2.:(first.motionTag==2u?.5:1.);
            geometry=vec4(first.normal*nScale,reactive?-first.t:first.t);
        }
    }
    imageStore(guide,pixel,geometry);
    float visibleT=first.t<0.?120.:first.t;
    Gathered around=Gathered(false,vec3(0),vec4(0));
    // Stills with a lens gather the samples of light.comp in the picture itself, as path tracing does. As long as the
    // camera moves there is nothing to gather, and an estimate without noise looks better.
    around.wanted=!pt && (frame.state.x&8192u)!=0u && (!dof || frame.counters.x>3u);
    bool smoothed=around.wanted && !dof;
    vec3 color=pt?pathTrace(o,d,first,rng):realtime(o,d,first,rng,pixel,around);
    if(pt && first.t>0.)color=fog(color,first.t);
    if(pt || around.wanted) {
        vec4 haze=litHaze(o,d,visibleT,pixel);
        if(smoothed) {
            float clear=1.-gas.a;
            imageStore(light,ivec3(pixel,int(kLightRaw)),around.light);
            imageStore(light,ivec3(pixel,int(kLightShare)),vec4(around.share*clear,0.));
            imageStore(light,ivec3(pixel,int(kHazeRaw)),vec4(haze.rgb*clear,haze.w));
        } else color+=around.share*around.light.rgb+haze.rgb;
    } else color+=scattering(o,d,visibleT);
    if(hud.shaft.w>0.)color+=vec3(.09,.145,.20)*hud.shaft.w*shaftDensity(o,d,visibleT);
    color=gas.rgb+(1.-gas.a)*color;
    uint history=pt?min(frame.counters.x,8191u):(dof?min(frame.counters.x,around.wanted?1023u:63u):
                 (taa || smoothed?0u:min(frame.counters.x,4u)));
    if(history>0u) color=mix(imageLoad(accumulation,pixel).rgb,color,1./float(history+1u));
    imageStore(accumulation,pixel,vec4(color,1));
}
