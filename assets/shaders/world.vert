#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 tint;
layout(location=3) in float emission;
layout(location=4) in vec4 coating;
uniform mat4 viewProjection;
uniform mat4 sunProjection;
uniform float mirror;
out vec3 world;
out vec3 face;
out vec4 color;
out vec2 material;
out vec3 panel;
out vec3 shadowCoord;
out vec2 screenUV;
void main(){
    world=position;
    face=normal;
    color=tint;
    material=vec2(emission,coating.x);
    panel=vec3(coating.yz/255.,coating.w);
    shadowCoord=(sunProjection*vec4(position,1)).xyz*.5+.5;
    gl_Position=viewProjection*vec4(position.x,mirror*position.y,position.z,1);
    screenUV=gl_Position.xy*.5+.5;
}
