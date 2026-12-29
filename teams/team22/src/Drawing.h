#pragma once

#include <citylab/CityLab.h>
#include <cmath>

namespace team22::drawing {
using Color = glm::vec3;

inline void color(Color c) {
    glColor3f(c.r, c.g, c.b);
}

// Caller provides outward CCW vertices inside GL_QUADS. Skip any
// degenerate face rather than submitting an undefined (NaN) normal.
inline void flatQuad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
    const auto cross = glm::cross(b-a,c-a);
    const float squared = glm::dot(cross,cross);
    if (!(squared > 1e-14f)) return;
    const auto n = cross / std::sqrt(squared);
    glNormal3f(n.x,n.y,n.z);
    for (const auto& v : {a,b,c,d}) glVertex3f(v.x,v.y,v.z);
}

inline void block(float x, float y, float z, float w, float h, float d, Color c) {
    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(w, h, d);
    color(c);
    citylab::shapes::box(1, 1, 1);
    glPopMatrix();
}

inline void paving(float x, float y, float z, float w, float d, Color c) {
    glPushMatrix();
    glTranslatef(x, y, z);
    color(c);
    citylab::shapes::plane(w, d);
    glPopMatrix();
}
inline void luminousPanel(float x, float y, float z, float w, float h, float d, Color c) {
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
    glDisable(GL_LIGHTING);
    block(x, y, z, w, h, d, c);
    glPopAttrib();
}

inline void tube(glm::vec3 from, glm::vec3 to, float radius, Color shade, int slices = 6) {
    const auto step = to - from;
    const float horizontal = std::hypot(step.x, step.z);
    glPushMatrix();
    glTranslatef(from.x, from.y, from.z);
    glRotatef(glm::degrees(std::atan2(step.x, step.z)), 0, 1, 0);
    glRotatef(glm::degrees(std::atan2(horizontal, step.y)), 1, 0, 0);
    color(shade);
    citylab::shapes::cylinder(radius, glm::length(step), slices, false);
    glPopMatrix();
}

}
