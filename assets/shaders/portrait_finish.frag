#version 330 core
in vec2 uv;
uniform sampler2D actor,tight,wide;
uniform vec2 pixel,floorAt,worldScale,bootL,bootR,hammerAt;
uniform vec3 tone;
out vec4 outColor;
float contact(vec2 place){
    vec2 d=(uv-place)*worldScale*vec2(4.,12.);
    return exp(-dot(d,d));
}
vec3 film(vec3 x) {
    return pow(clamp(x*(2.24*x+.19)/(x*(2.26*x+.64)+.165),0.,1.),vec3(.45455));
}
void main(){
    vec4 a=.25*(texture(actor,uv+pixel)+texture(actor,uv-pixel)
               +texture(actor,uv+vec2(-pixel.x,pixel.y))+texture(actor,uv+vec2(pixel.x,-pixel.y)));
    vec3 halo=texture(tight,uv).rgb*.34+texture(wide,uv).rgb*.63;
    float cover=clamp(a.a,0.,1.);
    vec3 body=film(a.rgb/max(cover,.0001)+halo);
    // Contact penumbra and the diffuse return of the suit's light on the sand.
    vec2 q=(uv-floorAt)*worldScale;
    q.y*=4.76;
    float radius=length(q);
    float penumbra=exp(-dot(q,q)*1.85);
    float ao=clamp(contact(bootL)+contact(bootR),0.,1.);
    float sheen=exp(-abs(q.y)*2.9)*(1.-smoothstep(.0,1.25,abs(q.x)));
    float line=abs(radius-.869);
    float paint=(1.-smoothstep(.001,.011,line))*.25*smoothstep(.07,.48,abs(q.x));
    paint+=.12*(1.-smoothstep(.0,.022,abs(radius-.823)))*smoothstep(.51,.73,abs(q.x));
    vec3 ground=(vec3(.072,.079,.088)+tone*(.32*sheen+.33*paint))*(1.-ao*.99);
    float pad=contact(hammerAt);
    vec2 foot=(uv-hammerAt)*worldScale*vec2(2.1,10.6);
    float die=exp(-dot(foot,foot));
    ground=mix(ground+tone*.12*pad,vec3(.009,.005,.008),.94*die);
    float patch=clamp(.93*penumbra+sheen*.37+paint+.91*ao+pad+.96*die,0.,1.);
    vec3 glow=film(halo);
    float alpha=clamp(max(max(glow.r,glow.g),glow.b)*1.1,0.,.92);
    vec3 surface=ground*patch+glow*.85;
    float k=clamp(patch+alpha,0.,1.);
    float soft=smoothstep(0.,.055,min(min(uv.x,1.-uv.x),min(uv.y,1.-uv.y)));
    float opacity=mix(k*soft,1.,cover);
    outColor=vec4((surface*soft*(1.-cover)+body*cover)/max(opacity,.0001),opacity);
}
