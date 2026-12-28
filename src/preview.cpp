#include "preview.hpp"
#include "hero.hpp"
#include "render_backend.hpp"
#include <cmath>
#include <memory>

namespace ml {
namespace {
using namespace gpu;
constexpr Vector3 up{0,1,0};

struct Portrait {
    std::string root;
    Program paint, sun, bloom, combine;
    explicit Portrait(const std::string& path)
        : root(path),paint(path,"world","portrait"),sun(path,"shadow","shadow"),
          bloom(path,"screen","portrait_blur"),combine(path,"screen","portrait_finish") {}
    GeometryBuffer body;
    SurfaceTarget depth, scene, tight, tmp, wide, soft;
    unsigned triangle=rlLoadVertexArray();
    Geo geo;

    ~Portrait(){ if(triangle)rlUnloadVertexArray(triangle); }

    void fullscreen() const { rlEnableVertexArray(triangle);rlDrawVertexArray(0,3); }
    void blur(const SurfaceTarget& input,const SurfaceTarget& dest,Vector2 delta,float floor){
        dest.begin(false);
        bloom.use();
        bloom.texture("source",0,input.color);
        bloom.set("spacing",delta);
        bloom.set("threshold",floor);
        fullscreen();
    }

    void draw(Diver d,Rectangle screen,float time,bool alternate) {
        const int outputW=std::max(1,GetRenderWidth()),outputH=std::max(1,GetRenderHeight());
        const float sx=float(outputW)/std::max(1,GetScreenWidth()),sy=float(outputH)/std::max(1,GetScreenHeight());
        const int w=std::max(1,int(std::round(screen.width*sx)));
        const int h=std::max(1,int(std::round(screen.height*sy)));
        const int x=int(std::round(screen.x*sx)),y=outputH-int(std::round(screen.y*sy))-h;
        const float aspect=float(w)/h;
        const bool rook=d==Diver::Rook, sable=d==Diver::Sable, mote=d==Diver::Mote;
        Player p;
        p.active=true; p.diver=d; p.showcase=true; p.alternate=alternate;
        p.hp=p.maxHp=diverHp(d);p.reach=diverReach(d);
        p.charge=d==Diver::Vesper?0:3;
        p.element=rook?Element::Fire:sable?Element::Corruption:Element::Arc;
        const Vector3 tint=mote?Vector3{.245f,.824f,1.f}:rook?Vector3{1.f,.205f,.036f}:
                           sable?Vector3{.51f,.145f,1.f}:Vector3{.027f,.73f,1.f};
        geo.clear();
        const auto weapon=drawHero(geo,p,time);
        // Look under the bent brim and keep a little air around the staff
        // and its moving counterweight, including the wider Trident.
        const float orbit=(mote?-.343f:rook?-.64f:sable?-.90f:-.52f)
                         +(mote?.058f:.075f)*std::sin(time*.49f);
        const Vector3 eye=Vector3Normalize({std::cos(orbit),mote?.13f:rook?.155f:.215f,std::sin(orbit)});
        const Vector3 right=Vector3Normalize(Vector3CrossProduct(up,eye));
        const float size=mote?std::max(2.78f,2.42f/aspect):rook?2.45f:sable?2.47f:2.43f;
        const Vector3 center=mote?Vector3{0,1.18f,0}-right*.16f:
            Vector3{0,(rook?.366f:.402f)*size,0}+right*(rook?.48f:sable?-.225f:.495f);
        const Camera3D view{center+eye*8.f,center,up,size,CAMERA_ORTHOGRAPHIC};
        const auto camera=ortho(view,aspect);
        const Vector3 key=Vector3Normalize(eye*.63f-right*.80f+up*.99f);
        const Vector3 pivot{0,1.f,0};
        const Matrix shadow=ortho({pivot+key*6.f,pivot,up,4.65f,CAMERA_ORTHOGRAPHIC},1.f);

        // Isolate HDR colour, the shadow map and bloom from the title artwork.
        // Supersampling is capped independently of the desktop's Retina scale.
        rlDrawRenderBatchActive();
        const unsigned previous=rlGetActiveFramebuffer();
        rlActiveTextureSlot(0);
        const int ww=std::min(1800,w*2),hh=std::max(1,int(std::round(ww/aspect)));
        depth.fit(1024,1024,true,RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
        scene.fit(ww,hh,true);
        tmp.fit(ww/3,hh/3,false);tight.fit(ww/3,hh/3,false);
        soft.fit(ww/10,hh/10,false);wide.fit(ww/10,hh/10,false);
        body.stream(geo);
        rlDisableBackfaceCulling();rlDisableColorBlend();
        rlEnableDepthMask();rlEnableDepthTest();
        depth.begin();
        sun.use();sun.set("viewProjection",shadow);body.draw();
        scene.begin(false);
        rlClearColor(0,0,0,0);rlClearScreenBuffers();
        paint.use();
        paint.texture("sunMap",0,depth.depth);
        paint.set("mirror",1.f);paint.set("viewProjection",camera);paint.set("sunProjection",shadow);
        paint.set("eye",eye);paint.set("key",key);paint.set("rightAxis",right);
        paint.set("tone",tint);
        paint.set("lamp",mote?weapon.tip:weapon.base+(weapon.tip-weapon.base)*(sable?.86f:rook?.91f:.44f));
        body.draw();
        rlDisableDepthTest();rlDisableDepthMask();
        blur(scene,tmp,{1.28f/tmp.w,0},.95f);blur(tmp,tight,{0,1.28f/tight.h},0);
        blur(tight,soft,{1.35f/soft.w,0},0);blur(soft,wide,{0,1.35f/wide.h},0);

        if(previous)rlEnableFramebuffer(previous);else rlDisableFramebuffer();
        rlViewport(x,y,w,h);
        rlEnableColorBlend();rlSetBlendMode(RL_BLEND_ALPHA);
        combine.use();
        combine.texture("actor",0,scene.color);
        combine.texture("tight",1,tight.color);combine.texture("wide",2,wide.color);
        combine.set("tone",tint);
        combine.set("pixel",Vector2{.255f/w,.255f/h});
        const auto rig=heroSkeleton(p,time);
        auto boot=[&](int index){
            const Vector3 foot=(rig.toe[index]+rig.heel[index])*.5f;
            const Vector3 clip=Vector3Transform({foot.x,0,foot.z},camera);
            return Vector2{.5f+.5f*clip.x,.5f+.5f*clip.y};
        };
        combine.set("bootL",boot(0));combine.set("bootR",boot(1));
        const Vector3 floor=Vector3Transform(Vector3{},camera);
        combine.set("floorAt",Vector2{.5f+.5f*floor.x,.5f+.5f*floor.y});
        const auto pad=Vector3Transform({weapon.tip.x,0,weapon.tip.z},camera);
        combine.set("hammerAt",rook?Vector2{.5f+.5f*pad.x,.5f+.5f*pad.y}:Vector2{-2,-2});
        combine.set("worldScale",Vector2{size*aspect,size});
        fullscreen();
        rlDisableVertexArray();rlDisableVertexBuffer();rlDisableShader();
        for(int unit=2;unit>=0;--unit){rlActiveTextureSlot(unit);rlDisableTexture();}
        rlEnableDepthMask();rlEnableColorBlend();rlEnableBackfaceCulling();
        rlViewport(0,0,outputW,outputH);
    }
};

std::unique_ptr<Portrait> stage;
} // namespace

void drawDiverPreview(Diver d,Rectangle screenPixels,float seconds,const std::string& assetRoot,bool alternate) {
    if(screenPixels.width<4||screenPixels.height<4)return;
    if(!stage || stage->root!=assetRoot)stage=std::make_unique<Portrait>(assetRoot);
    stage->draw(d,screenPixels,seconds,alternate);
}
void releaseDiverPreview() { stage.reset(); }
} // namespace ml
