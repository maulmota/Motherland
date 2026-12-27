#version 330 core
// Light values and intermediate render targets are linear. The last pass fits them to the display.
in vec3 world;
in vec3 face;
in vec4 color;
in vec2 material;
in vec3 panel;
in vec3 shadowCoord;
in vec2 screenUV;
uniform vec3 viewAxis;
uniform vec3 center;
uniform vec3 focus;
uniform vec3 sunlight;
uniform int climate; // 0 Salt, 1 Brineworks, 2 Glass Reach, 3 Iron Wake
uniform vec3 keyLight;
uniform vec3 skyLight;
uniform vec3 bounceLight;
uniform vec3 farColor;
uniform mat4 viewProjection;
uniform sampler2D sunMap;
uniform sampler2D reflected;
uniform sampler2D gritMap;
uniform sampler2D crownDepth;
uniform sampler2D diverDepth;
uniform int veil;
uniform float mirror;
uniform float seconds;
uniform int mode; // 0 city, 1 actors, 2 additive
uniform int lightCount;
uniform vec4 lightPos[24]; // xyz, 1/radius^2
uniform vec4 lightRGB[24]; // scene-linear radiance
uniform int high;
uniform int bodyCount;
uniform vec4 blocker[36]; // ground x, z, physical radius, height
uniform vec3 edgeOrigin;
uniform float edgeFlux;
uniform int gunner;
out vec4 outColor;

float hash(vec2 p){
    vec3 p3=fract(vec3(p.xyx)*vec3(.1031,.11369,.13787));
    p3+=dot(p3,p3.yzx+19.19);
    return fract((p3.x+p3.y)*p3.z);
}
float noise(vec2 q){
    vec2 p=floor(q), f=fract(q);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(p),hash(p+vec2(1,0)),f.x),mix(hash(p+vec2(0,1)),hash(p+1.),f.x),f.y);
}
float castShadow(float ndl){
    if(any(lessThan(shadowCoord.xy,vec2(.003))) || any(greaterThan(shadowCoord.xy,vec2(.997)))) return 1.;
    vec2 px=1./vec2(textureSize(sunMap,0));
    float d=shadowCoord.z-(.00015+.00037*(1.-ndl));
    float s=0.;
    for(int i=-1; i<=1; ++i) for(int j=-1; j<=1; ++j){
        s+=step(d,texture(sunMap,shadowCoord.xy+vec2(i,j)*px).r);
    }
    return mix(.073,1.,s/9.);
}
vec3 silk(vec3 x){return x*x;}
// Soft analytic penumbrae from the moving blade. Published hit capsules stay
// independent of the shadow proxy dimensions. Only nearby street pixels need this.
float edgeShadow(vec3 p){
    vec2 ray=edgeOrigin.xz-p.xz;
    float len2=max(dot(ray,ray),.0001);
    if(len2>57. || edgeFlux<.1 || high==0)return 1.;
    float inv=1./len2;
    float shade=1.;
    for(int i=0;i<bodyCount;i++){
        vec4 b=blocker[i];
        vec2 delta=b.xy-p.xz;
        float t=clamp(dot(delta,ray)*inv,0.,.995);
        float y=mix(p.y,edgeOrigin.y,t);
        vec2 d=delta-ray*t;
        float radial=dot(d,d);
        if(radial>b.z*b.z*3.1 || y>b.w+.2)continue;
        float r=b.z*(.76+.26*smoothstep(0.,.6,y));
        float s=smoothstep(r*.47,r*(1.23+t*.5),sqrt(radial));
        shade=min(shade,mix(s,1.,smoothstep(b.w-.17,b.w+.12,y)));
    }
    return mix(.115,1.,shade);
}
float microfacet(float nh, float nl, float nv, float r){
    float a=max(.025,r*r);
    float a2=a*a;
    float base=nh*nh*(a2-1.)+1.;
    float D=a2/max(.00001,3.14159*base*base);
    float k=(r+1.)*(r+1.)*.125;
    float G=nl/max(.001,(nl*(1.-k)+k)*(nv*(1.-k)+k));
    return min(3.,D*.032*G);
}
// Crossing swells under the offshore decks. Coordinates remain stable while
// the camera follows a diver. Each swell contributes to the specular normal
// and to the displacement of the virtual image below the waterline.
vec2 tidalSlope(vec2 q,out float foam){
    vec2 drift=q+vec2(.12,-.08)*seconds;
    float swell=noise(.69*drift)-.5;
    float wind=noise(drift*vec2(3.65,6.4)+vec2(.16*seconds,.78*swell))-.5;
    vec3 phase=vec3(dot(q,vec2(2.86,1.31)),dot(q,vec2(-2.85,6.62)),
                    dot(q,vec2(14.8,3.22))) + vec3(1.16,-1.68,2.24)*seconds;
    phase+=vec3(1.84,-3.19,4.65)*swell+vec3(.0,.44,.84)*wind;
    vec3 k=cos(phase+vec3(.0,.46*sin(phase.x),.72*sin(phase.y)));
    vec2 slope=vec2(.32,.08)*k.x+vec2(-.17,.37)*k.y+vec2(.14,.065)*k.z;
    slope+=vec2(.18*wind+.22*swell,.31*wind);
    foam=smoothstep(.36,.68,abs(slope.y)+.23*swell)*smoothstep(-.03,.41,wind);
    vec2 cell=q*2.2;
    float progress=fract(.93*seconds+hash(floor(cell)));
    vec2 delta=fract(cell)-.5;
    float ring=1.-smoothstep(.0,.095,abs(length(delta)-progress*.49));
    return slope+.46*delta*ring*(1.-progress);
}

void main(){
    if(mode==4){
        // Draw the local suit once, without surrounding bodies. Only occluded
        // pixels are composited, so the orange scarf and helmet stay legible.
        vec3 n=normalize(face);
        float rim=pow(1.-abs(dot(n,viewAxis)),2.);
        float k=.58+.27*abs(dot(n,vec3(-.4,.81,-.42)));
        vec3 plate=color.rgb*(k+.28*min(material.x,1.));
        outColor=vec4(plate+vec3(.044,.165,.185)*(1.+1.35*rim),1.);
        return;
    }
    if(mode==5){
        // This draw is depth-free. Keep only rim samples that sit behind the
        // Choir itself. The diver and the weapon must remain uninterrupted.
        float z=texture(crownDepth,screenUV).r;
        if(z>.995 || z+.00046>=gl_FragCoord.z || texture(diverDepth,screenUV).r<.99)discard;
        // Suit brackets occupy the ground below a much taller occluder.
        float weight=abs(material.y-7.)<.5?.78:.26;
        outColor=vec4(silk(color.rgb)*max(.08,material.x),color.a*weight);
        return;
    }
    if(mirror<0. && world.y<(mode>=2?.165:.042)) discard;
    if(mode>=2){
        outColor=vec4(silk(color.rgb)*max(.08,material.x),color.a);
        return;
    }
    // Dither a tunnel through raised foreground scenery along the actual sight line.
    vec3 V=viewAxis;
    vec3 occluder=world-focus;
    float along=dot(occluder,V);
    float opacity=1.;
    if(veil==1){
        float z=texelFetch(crownDepth,ivec2(gl_FragCoord.xy),0).r;
        if(gl_FragCoord.z>z+.0000018)discard;
        float screenDistance=length(occluder-V*along);
        float behind=smoothstep(-.42,.72,along);
        float openView=1.-smoothstep(.88,2.08,screenDistance);
        float overDiver=1.-step(.99,texture(diverDepth,screenUV).r);
        // Keep enough of the shell to place the diver behind it. A separate
        // aperture down at the boots exposes their real contact with the road.
        vec3 footGap=occluder+vec3(0.,.96,0.);
        float sole=length(footGap-V*dot(V,footGap));
        float road=1.-smoothstep(.36,.96,sole);
        opacity=1.-max(max(.48*openView,.61*overDiver),.78*road)*behind;
    }
    if(mode==0 && mirror>0. && along>.15 && world.y>.24){
        float radius=length(occluder-V*along);
        float cut=1.-smoothstep(1.55,3.18,radius);
        cut*=smoothstep(.13,.76,along)*smoothstep(.24,1.03,world.y);
        if(cut>0. && cut>hash(floor(gl_FragCoord.xy))) discard;
    }
    int id=int(material.y+.5);
    vec3 N=normalize(face);
    if(mirror<0.)V.y=-V.y;
    if(dot(N,V)<0.)N=-N;
    vec3 albedo=silk(color.rgb);
    float emit=material.x;
    bool floorFace=N.y>.7 && world.y<.21 && world.y>-.6;
    bool wettable=floorFace && (id==1||id==3||id==4||id==6);
    float rough=id==4?.28:id==6?.15:id==7?.91:.59;
    float sandCover=id==2 ? 1. : ((mode==0 && floorFace)?1.-color.a:0.);
    float wet=0.;
    vec2 wave=vec2(0.);
    float grit=.4;
    vec2 uv=world.xz;
    // Only horizontal below-deck glass identifies a canal. Rain-wet deck
    // glass and the vertical faces of sluices retain their own materials.
    bool water=climate==1 && mode==0 && id==6 && emit<.06 && N.y>.98 && world.y>-.405 && world.y<-.345;
    vec3 coat=vec3(0.);
    if(water){
        float foam;
        wave=tidalSlope(uv,foam);
        wet=1.;
        rough=.21;
        grit=.29;
        N=normalize(N+vec3(wave.x*.12,.0,wave.y*.12));
        albedo*=.43;
        coat=vec3(.0011,.0076,.0112)*(.68+.45*wave.y);
        coat+=vec3(.012,.037,.046)*foam;
    }else if(mode==0 && id>=1 && id<=6 && emit<.06){
        vec3 a=abs(N);
        vec3 pigment=albedo;
        vec2 surfaceUV=uv;
        if(a.y<.55)surfaceUV=vec2(a.x>a.z?world.z:world.x,world.y);
        mat2 rot=mat2(.8,.6,-.6,.8);
        float stain=noise(surfaceUV*.79)+.41*noise(surfaceUV*2.7);
        vec2 tex=surfaceUV*.29;
        float coarse=texture(gritMap,tex).r;
        float fine=texture(gritMap,rot*tex*2.14+vec2(.26,.87)).r;
        grit=clamp(.69*coarse+.31*fine,.05,.95);
        float scar=noise(surfaceUV*.235+7.)*.47+.28*noise(surfaceUV*1.65+vec2(19.,1.))+.19*noise(surfaceUV*6.2)+.16*noise(surfaceUV*16.);
        float tooth=clamp(.88+4.5*(grit-.32)+.54*(stain-.7)+.84*(scar-.54),.19,1.65);
        albedo*=mix(1.,tooth,id==4?.73:id==2?.58:1.);
        albedo*=mix(vec3(.5,.48,.45),vec3(1.14,1.06,.98),smoothstep(.12,.71,scar));
        if(floorFace) {
            // Worn aggregate catches both the sky key and a grazing reflection.
            vec2 gritUV=tex+vec2(.0063,0.);
            vec2 g=vec2(texture(gritMap,gritUV).r-coarse,texture(gritMap,gritUV.yx).r-fine);
            N=normalize(N+vec3(g.x,0.,g.y)*.6);
        }
        if(sandCover>.01){
            vec2 sand=rot*surfaceUV;
            float drift=noise(sand*vec2(1.5,.83));
            float ridge=sin(31.*sand.x+9.*drift+4.1*stain);
            float fog=smoothstep(.01,.71,sandCover);
            albedo*=mix(1.,.77+.021*ridge+.31*(stain-.55),fog);
            N=normalize(N+vec3(.013*ridge,0.,-.005*ridge)*fog);
            if(climate==2){
                // The wind cuts shallow scallops into the fine silica. Only
                // one side of a ridge catches the low amber key.
                float hill=dot(surfaceUV,vec2(2.65,-.45))+6.9*noise(.26*sand)+.76*drift;
                float scallop=sin(hill+.55*sin(hill));
                float wind=dot(surfaceUV,vec2(19.37,3.11))+7.04*drift+2.22*scallop+.38*ridge;
                float ripple=cos(wind+.51*sin(wind))*(.36+.64*smoothstep(.24,1.13,stain));
                float dune=smoothstep(.09,.82,sandCover);
                vec3 silica=pigment*vec3(.50,.79,1.14);
                albedo=mix(albedo,silica*(.73+.035*scallop+.125*ripple),.73*dune);
                if(floorFace)N=normalize(mix(N,vec3(0.,1.,0.),.56*dune));
                N=normalize(N+(vec3(.135,0.,-.051)*scallop+vec3(.075,0.,.014)*ripple)*fog);
                coat+=vec3(.22,.16,.075)*dune*smoothstep(.53,.75,grit)*max(0.,ripple);
            }
        }
        if(wettable){
            float basins=noise(.395*rot*uv)+.46*noise(.91*uv)+.19*noise(uv*4.2);
            float coverage=smoothstep(.847,1.095,basins+.26*(.34-grit)+.06*(.4-coarse));
            if(climate==1)coverage=.21+.79*smoothstep(.58,.956,basins+.16*(.34-grit));
            if(climate==2)coverage*=id==6?1.:.63;
            if(climate==3)coverage=smoothstep(.776,1.08,basins+.32*(scar-.52));
            wet=(.045+.955*coverage)*(id==3?.55:1.)*(1.-smoothstep(.0,.67,sandCover));
            rough=mix(.82,.099,wet);
            float micro=noise(uv*vec2(6.,10.)+vec2(seconds*.05,0.))-.5;
            wave=vec2(grit-.32+.28*micro,(fine-.35)*.93+.29*micro);
            vec2 slope=vec2(dFdx(coarse),dFdy(coarse));
            N=normalize(N+vec3(wave.x+1.8*slope.x,0.,wave.y+1.8*slope.y)*mix(.34,.14,wet));
            albedo*=1.-.52*wet;
        }
        if(climate==1 && id==4){
            // A narrow line of dry salt remains above wet, pitted steel.
            float tide=abs(world.y-.31-.105*(scar-.55));
            float salt=(1.-smoothstep(.015,.109,tide))*(1.-abs(N.y));
            albedo=mix(albedo,vec3(.195,.229,.196),salt*smoothstep(.18,.74,stain)*.51);
        }
        if(climate==3 && (id==1 || id==4)){
            // Orange oxide breaks along seams of cold rolled steel. Keep
            // markings and the exposed metal of weapons out of this path.
            float rust=smoothstep(.55,.94,scar+.22*(stain-.67));
            float grain=noise(surfaceUV*vec2(2.24,16.59)+vec2(stain,.83*scar));
            float flake=rust*(.76+.24*grain)*(id==4?.51:.34);
            albedo=mix(albedo,vec3(.158,.045,.012),flake);
            rough=mix(rough,.82,flake);
            if(id==4)coat+=vec3(.0026,.0061,.0104)*grain*(1.-rust);
        }
    }
    if(climate==2 && mode==0 && id==6 && emit<.86){
        // Sample an implied sky where the reflected ray crosses the thin
        // cloud deck. A sharp gold edge falls against a colder secondary band.
        vec3 skyRay=reflect(-V,N);
        vec2 skyUV=world.xz*.19+skyRay.xz*min(5.,1.32/max(.1,skyRay.y))-.027*seconds;
        float cloud=noise(skyUV*vec2(.78,1.17));
        float band=skyRay.y-.23+.23*skyRay.x+.48*(cloud-.5);
        float lobe=pow(max(0.,1.-abs(band)*1.28),5.);
        float fringe=1.-smoothstep(.0,.047,abs(band+.061));
        float sky=smoothstep(-.08,.56,skyRay.y);
        float reflectance=1.-smoothstep(.61,.86,emit);
        coat+=reflectance*(vec3(.016,.011,.053)*sky*(.21+cloud)+
              vec3(.131,.057,.018)*lobe+vec3(.014,.047,.089)*fringe);
        rough=.14;
    }
    vec3 radiance=albedo*emit+coat;
    if(mode==1 && emit<.9){
        // UVs are attached to each plate, regardless of the order actors enter
        // the draw list. Normals change with the rig and never seed the wear.
        vec2 st=panel.xy;
        vec2 dx=dFdx(st),dy=dFdy(st);
        float raster=max(length(dx),length(dy));
        float resolved=1.-smoothstep(.12,.48,raster);
        vec2 tile=vec2(.108,.089);
        vec2 offset=vec2(.116,.284)*float(id+1);
        float grain=textureGrad(gritMap,offset+st*tile,dx*tile,dy*tile).r;
        float pores=clamp((grain-.32)*5.,-1.,1.)*resolved;
        float border=min(st.x,st.y);
        border=min(border,panel.z>.5?min(1.-st.x,1.-st.y):.71*(1.-st.x-st.y));
        float lip=(1.-smoothstep(.006,.047+.26*raster,border))*resolved;
        float wear=lip*smoothstep(.12,.42,grain);
        float height=.62+.38*smoothstep(.015,1.1,world.y);
        float relief=(.94+.47*pores)*height;
        if(id==4 || id==0 || id==6){
            // Coated ceramic and exposed metal carry narrow polished edges.
            float metal=id==4?1.:.33;
            rough=clamp(rough+.18*pores-.19*wear,.15,.81);
            relief*=1.-.21*lip;
            albedo=mix(albedo,vec3(.36,.32,.29),(.09+.29*metal)*wear);
            vec3 refl=reflect(-V,N);
            float strip=pow(max(0.,1.-abs(refl.y-.212)),10.);
            float skyGloss=smoothstep(.025,.88,refl.y);
            vec3 env=vec3(.022,.043,.063)*skyGloss+
                     mix(vec3(.064,.026,.012),vec3(.052,.105,.139),.5+.5*refl.z)*strip;
            radiance+=env*(.51+.49*height)*(.17+.39*metal+.64*wear)*
                      (.26+.9*pow(1.-clamp(dot(N,V),0.,1.),2.));
        }else if(id==8) {
            // Wet tissue carries a soft backlit edge and fine tendon striations.
            float fibres=sin(6.283*(st.x*4.+.42*st.y+.24*pores));
            float tissue=resolved*(1.-smoothstep(.06,.23,raster));
            relief*=.80+.12*tissue*fibres;
            rough=clamp(.34+.20*pores+.1*fibres*tissue,.18,.68);
            float blood=.65*albedo.r+.002;
            radiance+=blood*vec3(.13,.014,.009)*pow(1.-clamp(dot(N,V),0.,1.),2.);
        }else if(id==7) {
            relief=mix(.96,relief,.4);
            rough=.9;
        }
        albedo*=relief;
        radiance*=.72;
    }
    if(id==9){ outColor=vec4(max(.04,emit)*albedo,1.); return; }
    float sky=clamp(.52+.48*N.y,0.,1.);
    // Separate the suit's fill from the district key. Preserve the weapon
    // palette, party markings and hostile telegraphs across all four skies.
    float response=mode==1?.23:1.;
    vec3 ambient=mix(vec3(.014,.013,.018),mix(vec3(.040,.059,.085),skyLight,response),sky);
    float nDotL=max(0.,dot(N,sunlight));
    float sh=nDotL>.005 && mirror>0.?castShadow(nDotL):1.;
    vec3 moon=mix(vec3(.19,.244,.292),keyLight,response)*sh;
    float nDotV=max(.001,dot(N,V));
    float rim=pow(1.-nDotV,3.);
    if(mode==1) {
        ambient+=vec3(.076,.069,.06);
        moon*=1.73;
        radiance+=vec3(.067,.137,.17)*rim*(.77+.34*sky);
    }
    float gloss=1.-rough;
    float spec=pow(max(dot(N,normalize(sunlight+V)),0.),mix(9.,144.,gloss*gloss));
    radiance+=albedo*(ambient+moon*nDotL)+moon*spec*(.022+.062*gloss);
    // Indirect light bounced from the district's southern structures.
    radiance+=mix(vec3(.075,.028,.013),bounceLight,response)*max(0.,dot(N,vec3(.09,.13,.98)))*albedo;
    for(int i=0;i<lightCount;i++){
        vec3 d=lightPos[i].xyz-world;
        float dd=dot(d,d);
        float t=1.-dd*lightPos[i].w;
        if(t<=0.)continue;
        float atten=t*t/(1.17+.47*dd);
        // Protect the hood and upper arms beside an active rail. The muzzle
        // still lights wet pavement and the row of enemies at full strength.
        if(gunner==1 && mode==1 && edgeFlux>.02 && i<8){
            float suit=1.-smoothstep(.43,1.17,length(world-focus));
            atten*=1.-.73*suit*smoothstep(.02,.62,edgeFlux);
        }
        vec3 L=d*inversesqrt(max(dd,.0001));
        float diffuse=max(0.,dot(N,L));
        float halfway=max(dot(normalize(L+V),N),.0001);
        if(i==0 && floorFace && edgeFlux>.05)atten*=edgeShadow(world);
        float glint=microfacet(halfway,diffuse,nDotV,rough);
        float peak=pow(halfway,10.+gloss*gloss*95.);
        vec3 hue=lightRGB[i].rgb;
        float hot=.045+.18*gloss*gloss+wet*.39;
        vec3 scattered=albedo*(.028+diffuse*1.19);
        if(id==8 && mode==1){
            float wrap=clamp((dot(N,L)+.33)*.75,0.,1.);
            scattered+=albedo*vec3(.37,.082,.064)*(wrap-.67*diffuse);
        }
        radiance+=hue*atten*(scattered+hot*peak*.47+glint*(.16+.37*wet)+(.004+.012*wet)*diffuse);
        if(wettable){
            // Anisotropic scatter broken up by the aggregate of the road.
            vec2 h=normalize(V.xz);
            float across=abs(dot(d.xz,vec2(h.y,-h.x)));
            float streak=exp(-across*(2.8+grit*10.))*smoothstep(.0,.96,-dot(L.xz,h));
            radiance+=hue*streak*wet*atten*.081;
        }
    }
    if(mirror>0. && wettable && high==1){
        vec2 xy=screenUV+wave*.012;
        float border=1.;
        if(water){
            // The city mirror is about Y=0. Reflecting about H instead moves
            // its image by 2H in world Y, or H * VP[1].xy in texture space.
            // Reuse that mirror at the lower water level without a second pass.
            xy=screenUV-world.y*viewProjection[1].xy+wave*(.097*length(viewProjection[0].xy));
            vec2 margin=min(xy,1.-xy);
            border=smoothstep(.0,.021,min(margin.x,margin.y));
        }
        vec2 px=vec2(.00052,.0014)*(1.+(1.-wet)*4.3);
        vec3 ref=texture(reflected,xy).rgb*.42;
        ref+=texture(reflected,xy+px).rgb*.2;
        ref+=texture(reflected,xy-px).rgb*.2;
        ref+=texture(reflected,xy+vec2(px.x,-2.4*px.y)).rgb*.18;
        float fresnel=.355+.52*pow(1.-nDotV,2.);
        radiance+=min(ref,vec3(7.))*(wet*fresnel)*(1.06-.29*grit)*border;
    }
    if(mode==0){
        float d=length((world-center).xz);
        float fog=smoothstep(6.,26.,d);
        float farDust=smoothstep(9.,20.,-dot(world-center,viewAxis));
        fog=clamp(fog*.52+.34*farDust,0.,.85);
        radiance=mix(radiance,farColor,fog);
    }
    outColor=vec4(max(radiance,vec3(0.)),opacity);
}
