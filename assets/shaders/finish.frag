#version 330 core
in vec2 uv;
out vec4 outColor;
uniform sampler2D scene;
uniform sampler2D depthTex;
uniform sampler2D playerDepth;
uniform float suitEdge;
uniform vec3 suitTint;
uniform sampler2D salt;
uniform sampler2D suit;
uniform sampler2D nearGlow;
uniform sampler2D haze;
uniform sampler2D halation;
uniform vec2 pixel;
uniform vec4 art; // seconds, hit, pain, fringe
uniform float exposure;
uniform float cameraHeight;
uniform int high;
uniform int duel;
float hash(vec2 uv0){
    vec3 v=fract(uv0.xyx*vec3(.1031,.103,.0973));
    v+=dot(v,v.yxz+33.33);
    return fract((v.x+v.y)*v.z);
}
float value(vec3 c){return dot(c,vec3(.299,.587,.114));}
vec3 filtered(vec2 q){
    vec3 a=texture(scene,q).rgb;
    vec3 tl=texture(scene,q+pixel*vec2(-1,-1)).rgb;
    vec3 tr=texture(scene,q+pixel*vec2(1,-1)).rgb;
    vec3 bl=texture(scene,q+pixel*vec2(-1,1)).rgb;
    vec3 br=texture(scene,q+pixel*vec2(1,1)).rgb;
    float l=value(a), m=value(tl), n=value(tr),o=value(bl),p=value(br);
    float lo=min(l,min(min(m,n),min(o,p))), hi=max(l,max(max(m,n),max(o,p)));
    if(hi-lo<max(.032,.125*hi))return a;
    vec2 dir=vec2(-m-n+o+p,m-n+o-p);
    float reduce=max((m+n+o+p)*.025,.002);
    dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+reduce),vec2(-6.),vec2(6.))*pixel;
    vec3 b=(texture(scene,q+dir*.16667).rgb+texture(scene,q-dir*.16667).rgb)*.5;
    vec3 c=b*.5+.25*(texture(scene,q+dir*.5).rgb+texture(scene,q-dir*.5).rgb);
    return mix(a,(value(c)<lo || value(c)>hi)?b:c,.73);
}
float depthAt(vec2 q){return texture(depthTex,q).r*149.95;}
float contact(vec2 q){
    float z=depthAt(q);
    if(z>130.)return 1.;
    float stepM=pixel.y*cameraHeight;
    vec2 grad=vec2(dFdx(z),dFdy(z));
    grad=clamp(grad,vec2(-2.*stepM),vec2(2.*stepM));
    float r=hash(floor(gl_FragCoord.xy)*.1)*6.283;
    vec2 v=vec2(cos(r),sin(r));
    float sum=0.;
    for(int i=0;i<10;i++){
        vec2 delta=round(v*((.043+float(i)*.036)/stepM));
        float dz=z-depthAt(q+pixel*delta);
        float d=length(delta)*stepM;
        float h=dz+dot(delta,grad);
        sum+=smoothstep(.014,.065+d*.65,h)*(1.-smoothstep(.14,.95,abs(dz)));
        v=mat2(-.7374,.6755,-.6755,-.7374)*v;
    }
    return 1.-.060*sum;
}
vec3 tone(vec3 c){
    c=max(c-.001,vec3(0.));
    vec3 film=(c*(2.51*c+.03))/(c*(2.43*c+.59)+.14);
    // Deep blue shadow toe with a soft shoulder on the brightest filaments.
    return clamp(film,0.,1.);
}
void main(){
    vec2 d=uv-.5;
    float edge=dot(d,d);
    vec2 shift=d*(.00065+.0045*art.y)*art.w;
    vec3 raw=filtered(uv);
    if(art.w>.01){
        raw.r=mix(raw.r,texture(scene,uv+shift).r,.36);
        raw.b=mix(raw.b,texture(scene,uv-shift).b,.36);
    }
    float ao=high==1 ? contact(uv) : 1.;
    vec3 corona=texture(nearGlow,uv).rgb*.24+texture(haze,uv).rgb*.181+texture(halation,uv).rgb*.176;
    vec3 hdr=raw*ao+corona;
    if(high==1){
        vec4 dust=texture(salt,uv);
        float agree=1.-smoothstep(.22,1.74,abs(dust.a-depthAt(uv)));
        hdr+=dust.rgb*mix(.19,1.,agree);
    }
    hdr*=1.-smoothstep(.07,.55,edge)*.47;
    hdr*=exposure*(1.+art.y*.135);
    hdr+=vec3(.11,.006,.007)*art.z*smoothstep(.14,.40,edge);
    vec3 c=tone(hdr);
    c=mix(vec3(value(c)),c,1.06);
    c=pow(max(c,vec3(0.)),vec3(.45455));
    c+=vec3(.009,.015,.022)*(1.-smoothstep(0.,.37,value(c)));
    // The tracking edge marks an occluded suit. Rook also gets a narrow
    // warm key against the center of his own expanding impact.
    // The mask uses the same depth projection as the opaque pass.
    float pz=texture(playerDepth,uv).r;
    if(pz<.99){
        float behind=smoothstep(.07,.36,pz*149.95-depthAt(uv));
        vec2 t=pixel*clamp(.024/(pixel.y*cameraHeight),1.,3.);
        float rim=max(max(texture(playerDepth,uv+vec2(t.x,0.)).r,texture(playerDepth,uv-vec2(t.x,0.)).r),
                      max(texture(playerDepth,uv+vec2(0.,t.y)).r,texture(playerDepth,uv-vec2(0.,t.y)).r));
        float stroke=step(.99,rim);
        vec3 rescue=texture(suit,uv).rgb;
        if(suitEdge>0.) {
            float blown=smoothstep(.46,.91,max(c.r,max(c.g,c.b)));
            c=mix(c,rescue,suitEdge*blown*.56);
            c=mix(c,suitTint,stroke*suitEdge*.93);
        }
        c=mix(c,rescue,behind*(duel==1?.15:.79));
        // Ivory stays distinct from the ice blades. The dark keyline
        // lives inside the suit mask, keeping the extra taps local.
        if(behind>0.){
            vec2 k=t*2.22;
            float farEdge=max(max(texture(playerDepth,uv+vec2(k.x,0.)).r,texture(playerDepth,uv-vec2(k.x,0.)).r),
                              max(texture(playerDepth,uv+vec2(0.,k.y)).r,texture(playerDepth,uv-vec2(0.,k.y)).r));
            c=mix(c,vec3(.037,.044,.064),step(.99,farEdge)*behind*.81);
            c=mix(c,vec3(1.,.97,.83),behind*stroke*(duel==1?.78:.97));
        }
    }
    float grit=hash(gl_FragCoord.xy+mod(floor(art.x*24.),1024.))-.5;
    c+=grit*.016;
    outColor=vec4(c,1.);
}
