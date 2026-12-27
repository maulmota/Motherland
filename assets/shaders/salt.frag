#version 330 core
// A low-resolution integral between the opaque surface and the top of the
// drifting silt. The sun uses the district depth map. Local lights scatter
// through the same wind field as the moving salt at street level.
in vec2 uv;
out vec4 outColor;
uniform sampler2D depthTex;
uniform sampler2D sunMap;
uniform vec3 eye;
uniform vec3 horizontal;
uniform vec3 vertical;
uniform vec3 viewAxis;
uniform mat4 sunProjection;
uniform float seconds;
uniform int climate;
uniform vec2 wind;
uniform vec3 shade;
uniform vec3 sunTint;
uniform int lightCount;
uniform vec4 lightPos[24];
uniform vec4 lightRGB[24];

float hash(vec2 p){
    vec3 q=fract(p.xyx*vec3(.1031,.11369,.13787));
    q+=dot(q,q.yzx+19.19);
    return fract((q.x+q.y)*q.z);
}
float noise(vec2 q){
    vec2 p=floor(q),f=fract(q);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(p),hash(p+vec2(1,0)),f.x),mix(hash(p+vec2(0,1)),hash(p+1.),f.x),f.y);
}
float density(vec3 p){
    vec2 q=p.xz-wind*seconds;
    if(climate==2)q=q.yx*vec2(.79,1.);
    if(climate==3)q.x+=sin(.89*p.y+.6*seconds+.31*q.y)*.42;
    vec2 a=mat2(.92,-.392,.392,.92)*q;
    float drift=noise(.29*q+.32*p.y);
    float wave=noise(a*vec2(.18,.79)+vec2(.036*seconds,1.35*drift+.83*p.y));
    float thin=noise(a*vec2(.39,1.24)+vec2(.24*seconds,1.93*wave-.6*p.y));
    float clump=smoothstep(.41,.87,.46*drift+.35*wave+.19*thin);
    float h=max(0.,p.y);
    if(climate==1)return (.18+1.22*clump)*(.18+.89*exp(-.98*h));
    if(climate==2)return (.14+.77*clump)*(.21+.79*exp(-.68*h));
    if(climate==3)return (.12+.91*clump)*(.38+.54*exp(-.29*h));
    return (.19+.81*clump)*(.23+.77*exp(-.63*h));
}
float sunlit(vec3 p){
    vec3 q=(sunProjection*vec4(p,1.)).xyz*.5+.5;
    return smoothstep(-.002,.002,texture(sunMap,q.xy).r-q.z+.0006);
}
void main(){
    float z=texture(depthTex,uv).r*149.95;
    vec3 world=eye+horizontal*(uv.x-.5)+vertical*(uv.y-.5)-viewAxis*(z+.05);
    float reach=clamp((5.7-world.y)/max(.1,viewAxis.y),0.,8.);
    if(reach<.02 || z>=149.){outColor=vec4(0.,0.,0.,z);return;}
    vec3 air=vec3(0.);
    float haze=0.;
    for(int i=0;i<6;i++){
        vec3 p=world+viewAxis*((float(i)+.5)*reach/6.);
        float rho=density(p)*reach/6.;
        float sun=sunlit(p);
        air+=rho*mix(shade,sunTint,sun);
        haze+=rho;
    }
    // Integrate the central chord of each emitter's sphere. The opaque
    // surface clips each chord so light behind a wall stays behind it.
    vec3 scatter=vec3(0.);
    for(int i=0;i<lightCount;i++){
        vec3 d=lightPos[i].xyz-world;
        float along=dot(d,viewAxis);
        float t=clamp(along,0.,reach);
        vec3 perp=d-t*viewAxis;
        float dr=dot(perp,perp);
        float falloff=max(0.,1.-dr*max(.081,lightPos[i].w));
        float lengthInAir=smoothstep(-.38,1.24,along)*smoothstep(-.38,1.24,reach-along);
        scatter+=lightRGB[i].rgb*(falloff*falloff*lengthInAir/(1.+1.47*dr));
    }
    air+=min(scatter*(.009+.016*haze),vec3(.19));
    outColor=vec4(air,z);
}
