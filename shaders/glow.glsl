// How far the eye opens in the dark (above 1) and closes in glaring light (below 1) when the picture has a mean
// brightness of 2 to the power of `seen`. Only by so much: a dark hall stays one.
float iris(float seen) {return exp2(clamp(-.5*(seen+3.15),-.9,.45));}
// Where the levels of the glow lie in its image.
ivec2 glowTrace; // size of the trace
vec2 glowTexel;  // one over the size of the image
ivec4 glowRegion(int level) {
    ivec2 size=ivec2(glowSize(uint(glowTrace.x),uint(level)),glowSize(uint(glowTrace.y),uint(level))),corner=ivec2(0);
    if(level>0) {
        corner.x=int(glowSize(uint(glowTrace.x),0u))+2;
        for(int i=1;i<level;i++)corner.y+=int(glowSize(uint(glowTrace.y),uint(i)))+2;
    }
    return ivec4(corner,size);
}
// Texture coordinates of `at`, in pixels of a level, kept clear of the neighbouring level.
vec2 glowPoint(int level,vec2 at) {
    ivec4 r=glowRegion(level);
    return (vec2(r.xy)+clamp(at,vec2(.5),vec2(r.zw)-.5))*glowTexel;
}
