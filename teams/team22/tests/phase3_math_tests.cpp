#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <glm/glm.hpp>

using V=glm::vec3;
using Patch=std::array<std::array<V,4>,4>;
static std::array<float,4> basis(float t) {
    const float s=1-t;
    return {s*s*s,3*t*s*s,3*t*t*s,t*t*t};
}
static V evaluate(const Patch& p,float u,float v) {
    V a(0);
    const auto bu=basis(u),bv=basis(v);
    for(int i=0;i<4;++i) for(int j=0;j<4;++j) a+=p[i][j]*bu[i]*bv[j];
    return a;
}
int main() {
    Patch p{},a{},b{};
    constexpr float outer[]={3.54f,4.31f,4.31f,3.54f};
    constexpr float inner[]={3.54f,4.94f,4.94f,3.54f};
    for(int i=0;i<4;++i) for(int j=0;j<4;++j)
        p[i][j]={12.f+4*j,(i==0||i==3)?outer[j]:inner[j],-20.f+2*i};
    for(int j=0;j<4;++j) {
        const auto ab=(p[0][j]+p[1][j])*.5f,bc=(p[1][j]+p[2][j])*.5f,cd=(p[2][j]+p[3][j])*.5f;
        const auto abc=(ab+bc)*.5f,bcd=(bc+cd)*.5f,mid=(abc+bcd)*.5f;
        a[0][j]=p[0][j];a[1][j]=ab;a[2][j]=abc;a[3][j]=mid;
        b[0][j]=mid;b[1][j]=bcd;b[2][j]=cd;b[3][j]=p[3][j];
        assert(glm::length(a[3][j]-b[0][j])<1e-6f);
        assert(glm::length((a[3][j]-a[2][j])-(b[1][j]-b[0][j]))<1e-6f);
    }
    assert(glm::length(evaluate(p,.5f,.5f)-V(18,4.471875f,-17))<1e-5f);
    for(int i=0;i<=10;++i) for(int j=0;j<=10;++j) {
        float u=i/10.f,v=j/10.f;
        assert(glm::length(evaluate(a,u,v)-evaluate(p,u*.5f,v))<1e-5f);
        assert(glm::length(evaluate(b,u,v)-evaluate(p,.5f+u*.5f,v))<1e-5f);
    }
    const float d=(-.03f+std::sqrt(.03f*.03f+4*.003f))/(2*.003f);
    assert(std::abs(1/(1+.03f*d+.003f*d*d)-.5f)<1e-6f);
    std::cout<<"phase 3 math reference checks: PASS; half intensity "<<d<<" m\n";
}
