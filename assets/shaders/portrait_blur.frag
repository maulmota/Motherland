#version 330 core
in vec2 uv;
uniform sampler2D source;
uniform vec2 spacing;
uniform float threshold;
out vec4 outColor;

// When decimating, the short axis must also cover the distance between
// adjacent destination texels or a pin light becomes a vertical streak.
vec3 bright(vec3 x) {
    x=min(x,vec3(16.));
    float m=max(x.r,max(x.g,x.b));
    return x*max(0.,m-threshold)/max(.0001,m);
}
vec3 tap(vec2 st) {
    if(spacing.x==0.)return texture(source,st).rgb;
    vec2 sub=.67/vec2(textureSize(source,0));
    vec3 a=bright(texture(source,st+sub).rgb);
    vec3 b=bright(texture(source,st-sub).rgb);
    vec3 c=bright(texture(source,st+vec2(-sub.x,sub.y)).rgb);
    vec3 d=bright(texture(source,st+vec2(sub.x,-sub.y)).rgb);
    return (a+b+c+d)*.25;
}
void main(){
    vec3 s=tap(uv)*.1621;
    s+=(tap(uv+spacing*.64)+tap(uv-spacing*.64))*.1533;
    s+=(tap(uv+spacing*1.28)+tap(uv-spacing*1.28))*.1226;
    s+=(tap(uv+spacing*1.92)+tap(uv-spacing*1.92))*.0833;
    s+=(tap(uv+spacing*2.56)+tap(uv-spacing*2.56))*.0395;
    s+=(tap(uv+spacing*3.20)+tap(uv-spacing*3.20))*.02025;
    outColor=vec4(s,1.);
}
