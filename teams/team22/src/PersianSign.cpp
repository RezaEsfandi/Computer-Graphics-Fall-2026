#include "PersianSign.h"
#include "Drawing.h"

#include <iterator>
#include <vector>
#include <array>

namespace team22 {
namespace {
struct Rect { int left, right, top, bottom; };
struct Label {
    const Rect* rectangles;
    std::size_t count;
    float width, height;
};

#include "PersianSignData.h"

constexpr Label labels[] = {
    noCardLabel, noRequestLabel, premiumLabel, tankerLabel, noParkingLabel,
    officeLabel, staffLabel
};
constexpr int atlasW=512, atlasH=512, stride=64, pad=4;
unsigned atlas=0;
}

void initPersianSigns(citylab::Context& ctx) {
    std::vector<unsigned char> rgba(atlasW*atlasH*4,255);
    for (std::size_t i=3;i<rgba.size();i+=4) rgba[i]=0;
    for (std::size_t i=0;i<std::size(labels);++i) {
        const auto& label=labels[i];
        for (std::size_t k=0;k<label.count;++k) {
            const auto& r=label.rectangles[k];
            for(int y=r.top;y<r.bottom;++y)
                for(int x=r.left;x<r.right;++x)
                    rgba[((int(i)*stride+pad+y)*atlasW+pad+x)*4+3]=255;
        }
    }
    atlas=ctx.createTexture(atlasW,atlasH,rgba.data(),{false,true,false});
}

void persianSign(Notice text, float x, float y, float z, float maxWidth,
                 float height, glm::vec3 shade) {
    const auto& label = labels[static_cast<std::size_t>(text)];
    const float scale = glm::min(maxWidth / label.width, height / label.height);
    const float originX = x - label.width * scale / 2;
    const float originY = y + label.height * scale / 2;

    const float right=originX + label.width*scale;
    const float bottom=originY - label.height*scale;
    const float u0=float(pad)/atlasW, u1=(pad+label.width)/atlasW;
    const float v0=(int(text)*stride+pad)/float(atlasH);
    const float v1=v0+label.height/atlasH;
    glPushAttrib(GL_CURRENT_BIT | GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_COLOR_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,atlas);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER,.38f);
    drawing::color(shade);
    glBegin(GL_QUADS);
    glNormal3f(0,0,1);
    glTexCoord2f(u0,v1); glVertex3f(originX,bottom,z);
    glTexCoord2f(u1,v1); glVertex3f(right,bottom,z);
    glTexCoord2f(u1,v0); glVertex3f(right,originY,z);
    glTexCoord2f(u0,v0); glVertex3f(originX,originY,z);
    glEnd();
    glPopAttrib();
}
}
