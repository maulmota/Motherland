#pragma once
#include "geo.hpp"
#include <rlgl.h>
#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

// Shared by the district renderer and the live character selection view.
namespace ml::gpu {
constexpr float Near=.05f,Far=150.f;
inline Matrix ortho(Camera3D cam,float aspect) {
    const double h=cam.fovy*.5, w=h*aspect;
    return MatrixMultiply(MatrixLookAt(cam.position,cam.target,cam.up),MatrixOrtho(-w,w,-h,h,Near,Far));
}
inline std::string readShader(const std::string& name){
    std::ifstream f(name,std::ios::binary);
    if(!f) throw std::runtime_error("Missing shader "+name);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
struct Program {
    unsigned id=0;
    Program(const std::string& root,const char* base,const char* frag) {
        auto path=root+"/shaders/";
        auto vertCode=readShader(path+base+".vert"),fragCode=readShader(path+frag+".frag");
        id=rlLoadShaderCode(vertCode.c_str(),fragCode.c_str());
        if(!id || id==rlGetShaderIdDefault())
            throw std::runtime_error(std::string("GLSL program failed: ")+frag);
    }
    ~Program(){if(id)rlUnloadShaderProgram(id);}
    void use()const{rlEnableShader(id);}
    int loc(const char* name)const{return rlGetLocationUniform(id,name);}
    void set(const char* name,Matrix v)const{rlSetUniformMatrix(loc(name),v);}
    void set(const char* name,int v)const{rlSetUniform(loc(name),&v,RL_SHADER_UNIFORM_INT,1);}
    void set(const char* name,float v)const{rlSetUniform(loc(name),&v,RL_SHADER_UNIFORM_FLOAT,1);}
    void set(const char* name,Vector2 v)const{rlSetUniform(loc(name),&v,RL_SHADER_UNIFORM_VEC2,1);}
    void set(const char* name,Vector3 v)const{rlSetUniform(loc(name),&v,RL_SHADER_UNIFORM_VEC3,1);}
    void set(const char* name,Vector4 v)const{rlSetUniform(loc(name),&v,RL_SHADER_UNIFORM_VEC4,1);}
    void list(const char* name,const Vector4* v,int n)const{if(n)rlSetUniform(loc(name),v,RL_SHADER_UNIFORM_VEC4,n);}
    void texture(const char* name,int unit,unsigned textureId)const{
        rlActiveTextureSlot(unit); rlEnableTexture(textureId); set(name,unit);
    }
};
struct SurfaceTarget {
    int w{},h{};
    unsigned id{},color{},depth{};
    ~SurfaceTarget(){release();}
    void release(){
        if(id)rlUnloadFramebuffer(id); // owns the attached depth texture
        if(color)rlUnloadTexture(color);
        w=h=0;id=color=depth=0;
    }
    void fit(int width,int height,bool withDepth,int fmt=RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16) {
        if(width==w && height==h && id)return;
        release();
        w=std::max(width,1); h=std::max(height,1);
        id=rlLoadFramebuffer();
        color=rlLoadTexture(nullptr,w,h,fmt,1);
        rlTextureParameters(color,RL_TEXTURE_MIN_FILTER,RL_TEXTURE_FILTER_LINEAR);
        rlTextureParameters(color,RL_TEXTURE_MAG_FILTER,RL_TEXTURE_FILTER_LINEAR);
        rlTextureParameters(color,RL_TEXTURE_WRAP_S,RL_TEXTURE_WRAP_CLAMP);
        rlTextureParameters(color,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);
        rlFramebufferAttach(id,color,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
        if(withDepth) {
            depth=rlLoadTextureDepth(w,h,false);
            rlFramebufferAttach(id,depth,RL_ATTACHMENT_DEPTH,RL_ATTACHMENT_TEXTURE2D,0);
        }
        if(!id || !color || !rlFramebufferComplete(id))
            throw std::runtime_error("Unsupported framebuffer for Motherland");
        rlDisableFramebuffer();
    }
    void begin(bool clear=true)const{
        rlEnableFramebuffer(id);rlViewport(0,0,w,h);
        if(clear){rlClearColor(1,2,4,255);rlClearScreenBuffers();}
    }
};
struct GeometryBuffer {
    unsigned vao{},vbo{};
    int capacity{},count{};
    ~GeometryBuffer(){release();}
    GeometryBuffer()=default;
    GeometryBuffer(const GeometryBuffer&)=delete;
    GeometryBuffer& operator=(const GeometryBuffer&)=delete;
    void release(){
        if(vao)rlUnloadVertexArray(vao);
        if(vbo)rlUnloadVertexBuffer(vbo);
        vao=vbo=capacity=count=0;
    }
    void allocate(int n,bool dynamic){
        release();
        if(!n)return;
        vao=rlLoadVertexArray();
        if(!vao || !rlEnableVertexArray(vao))throw std::runtime_error("OpenGL vertex arrays unavailable");
        vbo=rlLoadVertexBuffer(nullptr,n*int(sizeof(Vertex)),dynamic);
        rlEnableVertexBuffer(vbo);
        auto attr=[](int at,int dim,int fmt,int offset,bool normalized=false){
            rlSetVertexAttribute(at,dim,fmt,normalized,int(sizeof(Vertex)),offset);
            rlEnableVertexAttribute(at);
        };
        attr(0,3,RL_FLOAT,offsetof(Vertex,pos));
        attr(1,3,RL_FLOAT,offsetof(Vertex,normal));
        attr(2,4,RL_UNSIGNED_BYTE,offsetof(Vertex,color),true);
        attr(3,1,RL_FLOAT,offsetof(Vertex,emission));
        attr(4,4,RL_UNSIGNED_BYTE,offsetof(Vertex,surface));
        rlDisableVertexArray();rlDisableVertexBuffer();
        capacity=n;
    }
    void write(const Geo& g,int start){
        const int n=int(g.vertices.size());
        if(n>0)rlUpdateVertexBuffer(vbo,g.vertices.data(),int(sizeof(Vertex))*n,int(sizeof(Vertex))*start);
        count=std::max(count,n+start);
    }
    void stream(const Geo& g){
        const int n=int(g.vertices.size()); count=0;
        if(n>capacity)allocate(std::max(n+n/2,16384),true);
        write(g,0);
    }
    void draw()const{
        if(!count)return;
        rlEnableVertexArray(vao);
        rlDrawVertexArray(0,count);
    }
};

} // namespace ml::gpu
