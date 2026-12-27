#version 330 core
in vec3 world;
in vec3 face;
in vec4 color;
in vec2 material;
in vec3 panel;
in vec3 shadowCoord;
uniform vec3 key, eye, rightAxis, tone, lamp;
uniform sampler2D sunMap;
out vec4 outColor;

float grain(vec2 p) {
    vec3 q=fract(vec3(p.xyx)*vec3(.1031,.11369,.13787));
    q+=dot(q,q.yzx+19.19);
    return fract((q.x+q.y)*q.z);
}
float sunlit(vec3 n){
    vec2 tc=shadowCoord.xy;
    float bias=.000033+.000063*(1.-max(0.,dot(n,key)));
    if(any(lessThan(tc,vec2(.003))) || any(greaterThan(tc,vec2(.997))))return 1.;
    float lit=0.;
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i)
        lit+=step(shadowCoord.z-bias,texture(sunMap,tc+vec2(i,j)/1024.).r);
    return lit/9.;
}
float spec(vec3 n,vec3 l,float rough){
    float h=max(0.,dot(n,normalize(eye+l)));
    return pow(h,mix(118.,9.,rough));
}

void main(){
    vec3 n=normalize(face);
    if(dot(n,eye)<0.)n=-n;
    float metal=float(abs(material.y-4.)<.35);
    float cloth=float(abs(material.y-7.)<.35);
    float glass=float(abs(material.y-6.)<.35);
    float rough=.48-.23*metal+.41*cloth-.33*glass;
    vec2 st=panel.xy;
    float edge=min(min(st.x,st.y),panel.z>.5?min(1.-st.x,1.-st.y):.71*(1.-st.x-st.y));
    float seam=1.-smoothstep(0.,.024,edge);
    float wear=grain(floor(st*vec2(86.,203.)));
    float raw=grain(floor(st*vec2(450.,390.)));
    float nick=seam*smoothstep(.19,.77,wear)*metal;
    vec3 paint=pow(color.rgb,vec3(2.15));
    vec3 albedo=mix(paint,vec3(.35,.31,.27),nick*.36);
    albedo*=.94+.08*wear+.09*raw;
    albedo*=1.+cloth*.075*sin(334.*(st.x+st.y));
    vec3 rim=normalize(rightAxis*.86+vec3(0,.48,0)-eye*.56);
    vec3 back=normalize(-eye*.71-rightAxis*.64+vec3(0,.55,0));
    float fresnel=pow(1.-max(.0,dot(eye,n)),2.6);
    float lit=sunlit(n);
    vec3 direct=vec3(1.17,.955,.791)*lit;
    vec3 blue=vec3(.26,.49,.74), orange=vec3(1.,.32,.085);
    vec3 bounce=mix(blue,vec3(.69,.78,.84),.29+.28*n.y);
    vec3 light=bounce*.17+direct*max(0.,dot(key,n));
    light+=blue*(.095+.82*max(0.,dot(rim,n)));
    light+=orange*.89*max(0.,dot(back,n));
    vec3 dl=lamp-world;
    light+=tone*(.19+1.42*max(0.,dot(n,normalize(dl))))/(1.+5.8*dot(dl,dl));
    vec3 shine=direct*spec(n,key,rough)+blue*spec(n,rim,rough)*1.88+orange*spec(n,back,rough)*1.5;
    vec3 rgb=albedo*light+shine*(.049+.22*metal+.32*glass-.032*cloth+nick*.19);
    rgb+=(blue*max(.0,dot(n,rim))+orange*max(.0,dot(n,back)))*(.018+fresnel*.62+nick*.29);
    rgb*=.68*(.24+.76*smoothstep(-.01,.33,world.y));
    rgb+=paint*(.76*material.x);
    outColor=vec4(rgb,1.);
}
