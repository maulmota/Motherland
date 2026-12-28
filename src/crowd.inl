#pragma once
#include "monsters.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <span>
#include <system_error>
#include <thread>

namespace ml::crowd {

// Cull in the same orthographic basis used by the world pass. The footprint
// spans the body, its inverted reflection and the shadow cast on the lowest
// street. Full attack extents allow weapons to lead a body into the frame.
struct View {
    Vector3 center,right,up;
    float halfX,halfY,floorScale,sunX,sunY;
    View(Camera3D cam,float aspect,Vector3 across,Vector3 vertical,Vector3 sun)
        :center(cam.target),right(across),up(vertical),halfX(cam.fovy*aspect*.5f),
         halfY(cam.fovy*.5f),floorScale(std::sqrt(vertical.x*vertical.x+vertical.z*vertical.z)) {
        Vector3 cast={-sun.x/sun.y,0,-sun.z/sun.y};
        sunX=Vector3DotProduct(cast,right);
        sunY=Vector3DotProduct(cast,up);
    }
    bool visible(const Enemy& e)const {
        if(e.kind==EnemyKind::Boss)return true;
        const bool tall=e.kind==EnemyKind::Brute||e.kind==EnemyKind::Elite||e.kind==EnemyKind::Breaker;
        const bool pack=e.kind==EnemyKind::Hound;
        const float radius=e.action==EnemyAction::Dead?6.f:tall?3.5f:pack?1.8f:2.3f;
        const float height=tall?4.6f:pack?1.8f:3.f;
        const auto delta=Vector3{e.pos.x,0,e.pos.z}-center;
        const float x=Vector3DotProduct(delta,right);
        const float y=Vector3DotProduct(delta,up);
        // Include a metre below the nominal plane for recessed water and
        // shadow filtering. Sun displacement grows in one direction only.
        const float dx=sunX*(height+1);
        const float dy=sunY*(height+1)-up.y;
        const float xPad=halfX+radius+.25f;
        const float yPad=halfY+radius*floorScale+.25f;
        const float span=height*up.y;
        return x>=-xPad-std::max(0.f,dx) && x<=xPad-std::min(0.f,dx)
            && y>=-yPad-std::max(span,dy) && y<=yPad-std::min(-span,dy);
    }
};

struct Range { int first{},count{}; };

inline Range append(Geo& dest,std::span<const Enemy> actors,float time,Theme theme,
                    float pressure=0.f,std::uint32_t operatorId=0,Tyrant tyrant=Tyrant::None) {
    Range boss{};
    for(const auto& e:actors) {
        const int start=int(dest.vertices.size());
        drawMonster(dest,e,time,theme,operatorId && operatorId==e.id?0.f:pressure,tyrant);
        if(e.kind==EnemyKind::Boss)boss={start,int(dest.vertices.size())-start};
    }
    return boss;
}

// One persistent worker per slice, started on demand. The worker owns its
// input snapshot and its vertex storage. Neither borrows from the live game
// state, even if another part of rendering throws before the frame joins.
class Batch {
    std::mutex mutex;
    std::condition_variable wake;
    std::thread worker;
    bool busy{},stop{},inlineOnly{};
    std::exception_ptr failure;
    std::array<Enemy,MaxEnemies> actors{};
    size_t count{};
    float clock{};
    Theme district{};
    float pressure{};
    std::uint32_t operatorId{};
    Tyrant tyrant{};

    void build() {
        mesh.clear();
        boss=append(mesh,{actors.data(),count},clock,district,pressure,operatorId,tyrant);
    }
    void run() {
        std::unique_lock lock(mutex);
        for(;;) {
            wake.wait(lock,[this]{return busy||stop;});
            if(stop)return;
            lock.unlock();
            std::exception_ptr error;
            try {build();} catch(...) {error=std::current_exception();}
            lock.lock();
            failure=error;
            busy=false;
            wake.notify_one();
        }
    }
public:
    Geo mesh;
    Range boss{};

    void start(std::span<const Enemy> slice,float time,Theme theme,
               float density=0.f,std::uint32_t marked=0,Tyrant encounter=Tyrant::None) {
        std::unique_lock lock(mutex);
        wake.wait(lock,[this]{return !busy;});
        std::copy(slice.begin(),slice.end(),actors.begin());
        count=slice.size();
        clock=time;
        district=theme;
        pressure=density;
        operatorId=marked;
        tyrant=encounter;
        if(!worker.joinable()&&!inlineOnly) {
            try {worker=std::thread(&Batch::run,this);}
            catch(const std::system_error&) {inlineOnly=true;}
        }
        if(inlineOnly){build();return;}
        busy=true;
        wake.notify_one();
    }
    void wait() {
        std::unique_lock lock(mutex);
        wake.wait(lock,[this]{return !busy;});
        if(failure)std::rethrow_exception(failure);
    }
    ~Batch() {
        if(!worker.joinable())return;
        {
            std::lock_guard lock(mutex);
            stop=true;
        }
        wake.notify_one();
        worker.join();
    }
};

} // namespace ml::crowd
