#version 330 core
in vec2 uv;
uniform sampler2D source;
uniform vec2 spacing;
uniform float threshold;
out vec4 outColor;
vec3 firefly(vec3 x) {
    float mx=max(x.r,max(x.g,x.b));
    float a=max(0.,mx-threshold);
    return min(x,vec3(18))*(a/max(mx,.0001));
}
void main(){
    vec3 s=texture(source,uv).rgb*.252;
    s+=(texture(source,uv+spacing*1.3846).rgb+texture(source,uv-spacing*1.3846).rgb)*.302;
    s+=(texture(source,uv+spacing*3.2307).rgb+texture(source,uv-spacing*3.2307).rgb)*.072;
    outColor=vec4(threshold>0.?firefly(s):s,1.);
}
