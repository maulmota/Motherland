#include "geo.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace ml {
namespace {
constexpr int MaxSides=64;
struct Circles {
    Vector2 unit[MaxSides+1][MaxSides+1]{};
    Circles() {
        for(int n=3;n<=MaxSides;n++) {
            for(int i=0;i<n;i++) {
                const float t=(2*PI*i)/n;
                unit[n][i]={std::cos(t), std::sin(t)};
            }
            unit[n][n]=unit[n][0];
        }
    }
};
const Circles circles;
inline void vertex(Geo& g,Vector3 pos,Vector3 normal,Mat m,uint8_t u,uint8_t v,uint8_t quad){
    g.vertices.push_back({pos,normal,m.color,m.emission,uint8_t(m.surface),u,v,quad});
}
inline void triangle(Geo& g,Vector3 a,Vector3 b,Vector3 c,Mat ma,Mat mb,Mat mc,int half=0){
    Vector3 n=Vector3CrossProduct(b-a,c-a);
    const float len2=Vector3LengthSqr(n);
    if(!(len2>1e-18f)) return;
    n*=1.0f/std::sqrt(len2);
    // Both triangles of a patch map the shared diagonal to the same UVs.
    const auto q=uint8_t(half!=0);
    vertex(g,a,n,ma,0,0,q);
    vertex(g,b,n,mb,255,half==2?255:0,q);
    vertex(g,c,n,mc,half==1?255:0,255,q);
}
}
void Geo::tri(Vector3 a,Vector3 b,Vector3 c,Mat m){ triangle(*this,a,b,c,m,m,m); }
void Geo::tri(Vector3 a,Vector3 b,Vector3 c,Mat ma,Mat mb,Mat mc){ triangle(*this,a,b,c,ma,mb,mc); }
void Geo::quad(Vector3 a,Vector3 b,Vector3 c,Vector3 d,Mat m){
    triangle(*this,a,b,c,m,m,m,1); triangle(*this,a,c,d,m,m,m,2);
}
void Geo::quad(Vector3 a,Vector3 b,Vector3 c,Vector3 d,Mat ma,Mat mb,Mat mc,Mat md){
    triangle(*this,a,b,c,ma,mb,mc,1); triangle(*this,a,c,d,ma,mc,md,2);
}
void Geo::box(Vector3 p,Vector3 size,Mat m,float a){
    const float c=std::cos(a)*.5f, s=std::sin(a)*.5f;
    obox(p,{size.x*c,0,size.x*s},{0,size.y*.5f,0},{-size.z*s,0,size.z*c},m);
}
void Geo::obox(Vector3 p,Vector3 x,Vector3 y,Vector3 z,Mat m){
    const auto a=p-x-y-z,b=p+x-y-z,c=p+x+y-z,d=p-x+y-z;
    const auto e=p-x-y+z,f=p+x-y+z,g=p+x+y+z,h=p-x+y+z;
    quad(a,d,c,b,m); quad(e,f,g,h,m);
    quad(a,e,h,d,m); quad(b,c,g,f,m);
    quad(a,b,f,e,m); quad(d,h,g,c,m);
}
void Geo::tube(Vector3 a,Vector3 b,float rA,float rB,Mat m,int n,bool caps){
    const Vector3 v=b-a;
    const float l2=Vector3LengthSqr(v);
    if(l2<1e-12f || (rA<=0 && rB<=0))return;
    const Vector3 axis=v*(1.f/std::sqrt(l2));
    const Vector3 u=Vector3Normalize(Vector3CrossProduct(axis,
        std::abs(axis.y)<.96f?Vector3{0,1,0}:Vector3{1,0,0}));
    const Vector3 w=Vector3CrossProduct(axis,u);
    n=std::clamp(n,3,MaxSides);
    const Vector2* ring=circles.unit[n];
    Vector3 ap=a+u*rA, bp=b+u*rB;
    for(int i=1;i<=n;i++){
        const Vector3 d=u*ring[i].x+w*ring[i].y;
        const Vector3 an=a+d*rA,bn=b+d*rB;
        if(rA>0) tri(ap,an,bn,m);
        if(rB>0) tri(ap,bn,bp,m);
        if(caps && rA>0) tri(a,an,ap,m);
        if(caps && rB>0) tri(b,bp,bn,m);
        ap=an; bp=bn;
    }
}
void Geo::sphere(Vector3 center,float radius,Mat m,int sides,int rings){
    ellipsoid(center,{radius,radius,radius},m,sides,rings);
}
void Geo::ellipsoid(Vector3 center,Vector3 r,Mat m,int sides,int rings,float yaw){
    sides=std::clamp(sides,3,MaxSides);
    rings=std::clamp(rings,2,MaxSides);
    const Vector2* ring=circles.unit[sides];
    const float c=std::cos(yaw),s=std::sin(yaw);
    const Vector3 x={c*r.x,0,s*r.x}, z={-s*r.z,0,c*r.z};
    std::array<Vector3,MaxSides+1> prev, next;
    std::fill_n(prev.begin(),sides+1,center-Vector3{0,r.y,0});
    for(int j=1;j<=rings;j++){
        const float a=PI*(float(j)/rings-.5f);
        const float cs=j==rings ? 0.f : std::cos(a);
        const Vector3 p=center+Vector3{0,std::sin(a)*r.y,0};
        for(int i=0;i<=sides;i++){
            next[i]=p+(x*ring[i].x+z*ring[i].y)*cs;
            if(i>0){
                if(j>1) tri(prev[i-1],next[i-1],prev[i],m);
                if(j<rings) tri(prev[i],next[i-1],next[i],m);
            }
        }
        std::copy_n(next.begin(),sides+1,prev.begin());
    }
}
} // namespace ml
