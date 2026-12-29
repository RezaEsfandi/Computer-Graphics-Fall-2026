#include "PhaseThree.h"

#include "Drawing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include <citylab/Shapes.h>

namespace team22 {

struct PhaseThree::MeshData {
    struct Vertex {
        glm::vec3 position{};
        glm::vec3 normal{0, 1, 0};
        glm::vec2 uv{};
    };
    std::vector<Vertex> triangles;
    std::vector<std::vector<Vertex>> strips;
    std::vector<std::pair<glm::vec3, glm::vec3>> normalSamples;
};

namespace {
using Color = glm::vec3;
using Vertex = PhaseThree::MeshData::Vertex;
constexpr float pi = 3.14159265358979323846f;

struct ControlSurface {
    std::array<std::array<glm::vec3, 4>, 4> points{};
};

std::uint32_t noise(int x, int y, std::uint32_t salt = 0) {
    std::uint32_t value = static_cast<std::uint32_t>(x) * 0x9e3779b9u;
    value ^= static_cast<std::uint32_t>(y) * 0x85ebca6bu;
    value ^= salt + 0xc2b2ae35u;
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

unsigned char channel(float value) {
    return static_cast<unsigned char>(std::clamp(value, 0.f, 255.f));
}

std::vector<unsigned char> texturePixels(int kind, int size = 64) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(size * size * 4));
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const auto random = noise(x, y, static_cast<std::uint32_t>(kind));
            const float grain = static_cast<float>(random & 31u) - 15.f;
            float r = 0, g = 0, b = 0;
            if (kind == 0) {  // Fine, dark asphalt aggregate.
                const float fleck = (random % 17u == 0u) ? 21.f : 0.f;
                r = 69.f + grain + fleck;
                g = 77.f + grain + fleck;
                b = 84.f + grain + fleck;
            } else if (kind == 1) {  // Large warm stone pavers with recessed joints.
                const bool joint = x % 16 < 2 || y % 16 < 2 ||
                                   ((y / 16) % 2 == 1 && (x + 8) % 16 < 2);
                const float shade = joint ? -31.f : grain * .32f;
                r = 191.f + shade;
                g = 184.f + shade;
                b = 164.f + shade;
            } else if (kind == 2) {  // Folded roof sheet with narrow ribs.
                const float rib = x % 8 < 2 ? -24.f : (x % 8 == 2 ? 10.f : 0.f);
                r = 171.f + grain * .28f + rib;
                g = 190.f + grain * .28f + rib;
                b = 190.f + grain * .28f + rib;
            } else if (kind == 3) {  // Brushed steel, fine vertical grain.
                const float streak = static_cast<float>(noise(x, y / 4, 97u) & 15u) - 7.f;
                r = 154.f + streak + grain * .15f;
                g = 172.f + streak + grain * .15f;
                b = 173.f + streak + grain * .15f;
            } else if (kind == 5) {  // Oiled timber, longitudinal grain.
                const float wave = std::sin(2*pi*y/size);
                const float fibre = std::sin(2*pi*(8.f*x/size+.14f*wave));
                const float grainLine = fibre*fibre*fibre*7.f + grain*.26f;
                r=163.f+grainLine; g=108.f+grainLine; b=65.f+grainLine;
            } else {  // Repeating wayfinding bands for the entrance sign.
                const bool stripe = y < 9 || (y >= 27 && y < 36) || (y >= 54);
                if (stripe) {
                    r = 34.f + grain * .12f;
                    g = 105.f + grain * .12f;
                    b = 112.f + grain * .12f;
                } else {
                    r = 226.f + grain * .18f;
                    g = 215.f + grain * .18f;
                    b = 181.f + grain * .18f;
                }
            }
            const auto offset = static_cast<std::size_t>((y * size + x) * 4);
            pixels[offset + 0] = channel(r);
            pixels[offset + 1] = channel(g);
            pixels[offset + 2] = channel(b);
            pixels[offset + 3] = 255;
        }
    }
    return pixels;
}

unsigned makeTexture(citylab::Context& ctx, int kind, bool repeat = true) {
    constexpr int size = 64;
    const auto pixels = texturePixels(kind, size);
    const unsigned texture=ctx.createTexture(size,size,pixels.data(),
                             citylab::TextureOptions{repeat,true,false});
    // Isolate mip selection from anisotropic filtering for the comparison.
    const auto* extensions=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (texture && extensions && std::strstr(extensions,"GL_EXT_texture_filter_anisotropic")) {
        GLint previous=0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
        glBindTexture(GL_TEXTURE_2D,texture);
        constexpr GLenum maxAnisotropy=0x84FE;
        glTexParameterf(GL_TEXTURE_2D,maxAnisotropy,1.f);
        glBindTexture(GL_TEXTURE_2D,static_cast<GLuint>(previous));
    }
    return texture;
}

constexpr Color matteSpecular{0.f};
constexpr Color satinSpecular{.36f,.39f,.40f};
constexpr float satinShininess = 12.f;

void setMaterial(Color specular, float shininess, Color emission = Color{0}) {
    const GLfloat spec[] = {specular.r, specular.g, specular.b, 1.f};
    const GLfloat glow[] = {emission.r, emission.g, emission.b, 1.f};
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, glow);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shininess);
}

void drawMesh(const PhaseThree::MeshData& mesh, unsigned texture) {
    glPushAttrib(GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor3f(1, 1, 1);
    if (!mesh.strips.empty()) {
        for (const auto& strip : mesh.strips) {
            glBegin(GL_TRIANGLE_STRIP);
            for (const auto& vertex : strip) {
                glNormal3f(vertex.normal.x, vertex.normal.y, vertex.normal.z);
                glTexCoord2f(vertex.uv.x, vertex.uv.y);
                glVertex3f(vertex.position.x, vertex.position.y, vertex.position.z);
            }
            glEnd();
        }
    } else {
        glBegin(GL_TRIANGLES);
        for (const auto& vertex : mesh.triangles) {
            glNormal3f(vertex.normal.x, vertex.normal.y, vertex.normal.z);
            glTexCoord2f(vertex.uv.x, vertex.uv.y);
            glVertex3f(vertex.position.x, vertex.position.y, vertex.position.z);
        }
        glEnd();
    }
    glPopAttrib();
}

void pushTriangle(PhaseThree::MeshData& mesh, const Vertex& a,
                  const Vertex& b, const Vertex& c) {
    mesh.triangles.push_back(a);
    mesh.triangles.push_back(b);
    mesh.triangles.push_back(c);
}

std::array<float, 4> bernstein(float t) {
    const float s = 1.f - t;
    return {s * s * s, 3.f * t * s * s, 3.f * t * t * s, t * t * t};
}

std::array<float, 4> bernsteinDerivative(float t) {
    const float s = 1.f - t;
    return {-3.f * s * s, 3.f * s * (1.f - 3.f * t),
            3.f * t * (2.f - 3.f * t), 3.f * t * t};
}

struct SurfaceSample {
    glm::vec3 point{};
    glm::vec3 du{};
    glm::vec3 dv{};
};

SurfaceSample evaluate(const ControlSurface& control, float u, float v) {
    const auto bu = bernstein(u);
    const auto bv = bernstein(v);
    const auto duWeights = bernsteinDerivative(u);
    const auto dvWeights = bernsteinDerivative(v);
    SurfaceSample result;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const auto p = control.points[i][j];
            result.point += p * (bu[i] * bv[j]);
            result.du += p * (duWeights[i] * bv[j]);
            result.dv += p * (bu[i] * dvWeights[j]);
        }
    }
    return result;
}

PhaseThree::MeshData makeRoofMesh(const ControlSurface& control, float offset) {
    constexpr int steps = 10;
    PhaseThree::MeshData mesh;
    std::array<std::array<Vertex, steps + 1>, steps + 1> grid{};
    for (int i = 0; i <= steps; ++i) {
        const float u = static_cast<float>(i) / steps;
        for (int j = 0; j <= steps; ++j) {
            const float v = static_cast<float>(j) / steps;
            const auto sample = evaluate(control, u, v);
            const auto rawNormal = glm::cross(sample.du, sample.dv);
            const auto normal = glm::length(rawNormal) > 1e-6f
                                    ? glm::normalize(rawNormal)
                                    : glm::vec3{0, 1, 0};
            grid[i][j] = {sample.point, normal, {v * 16.f, (offset + u * .5f) * 8.f}};
            if (i % 2 == 0 && j % 2 == 0)
                mesh.normalSamples.emplace_back(sample.point, normal);
        }
    }
    for (int i = 0; i < steps; ++i) {
        std::vector<Vertex> strip;
        strip.reserve((steps + 1) * 2);
        for (int j = 0; j < steps; ++j) {
            strip.push_back(grid[i][j]);
            strip.push_back(grid[i + 1][j]);
        }
        mesh.strips.push_back(std::move(strip));
    }
    return mesh;
}

PhaseThree::MeshData makeFlatRoofMesh(const ControlSurface& control, float offset) {
    constexpr int steps = 10;
    PhaseThree::MeshData mesh;
    for (int i = 0; i < steps; ++i) {
        const float u0 = static_cast<float>(i) / steps;
        const float u1 = static_cast<float>(i + 1) / steps;
        for (int j = 0; j < steps; ++j) {
            const float v0 = static_cast<float>(j) / steps;
            const float v1 = static_cast<float>(j + 1) / steps;
            const auto sample00 = evaluate(control, u0, v0);
            const auto sample10 = evaluate(control, u1, v0);
            const auto sample01 = evaluate(control, u0, v1);
            const auto sample11 = evaluate(control, u1, v1);
            const glm::vec2 uv00{v0 * 16.f, (offset + u0 * .5f) * 8.f};
            const glm::vec2 uv10{v0 * 16.f, (offset + u1 * .5f) * 8.f};
            const glm::vec2 uv01{v1 * 16.f, (offset + u0 * .5f) * 8.f};
            const glm::vec2 uv11{v1 * 16.f, (offset + u1 * .5f) * 8.f};
            const auto normalA = glm::normalize(glm::cross(
                sample10.point - sample00.point,
                sample01.point - sample00.point));
            const auto normalB = glm::normalize(glm::cross(
                sample10.point - sample01.point,
                sample11.point - sample01.point));
            pushTriangle(mesh, {sample00.point, normalA, uv00},
                         {sample10.point, normalA, uv10},
                         {sample01.point, normalA, uv01});
            pushTriangle(mesh, {sample01.point, normalB, uv01},
                         {sample10.point, normalB, uv10},
                         {sample11.point, normalB, uv11});
        }
    }
    return mesh;
}

struct ProfilePoint {
    float radius;
    float height;
};

PhaseThree::MeshData makeTankMesh() {
    constexpr int slices = 16;
    constexpr std::array<ProfilePoint, 7> profile{{
        {1.06f, 0.f}, {1.30f, .25f}, {1.34f, .62f},
        {1.34f, 2.50f}, {1.25f, 2.77f}, { .77f, 3.04f}, { .34f, 3.10f}
    }};
    PhaseThree::MeshData mesh;
    const auto point = [](ProfilePoint p, int slice) {
        const float angle = 2.f * pi * static_cast<float>(slice) / slices;
        return glm::vec3{p.radius * std::cos(angle), p.height,
                         -p.radius * std::sin(angle)};
    };
    for (int j = 0; j < static_cast<int>(profile.size()); ++j) {
        const int before = std::max(0, j - 1);
        const int after = std::min(static_cast<int>(profile.size()) - 1, j + 1);
        const float dr = profile[after].radius - profile[before].radius;
        const float dy = profile[after].height - profile[before].height;
        float distance = 0.f;
        for (int k = 1; k <= j; ++k) {
            const float drStep = profile[k].radius - profile[k - 1].radius;
            const float dyStep = profile[k].height - profile[k - 1].height;
            distance += std::sqrt(drStep * drStep + dyStep * dyStep);
        }
        for (int i = 0; i <= slices; ++i) {
            const float angle = 2.f * pi * static_cast<float>(i) / slices;
            const glm::vec3 normal = glm::normalize(glm::vec3{
                dy * std::cos(angle), -dr, -dy * std::sin(angle)});
            if (j % 2 == 0 && i % 2 == 0)
                mesh.normalSamples.emplace_back(point(profile[j], i), normal);
            if (j + 1 >= static_cast<int>(profile.size()) || i == slices) continue;
            const float nextDistance = distance + std::sqrt(
                std::pow(profile[j + 1].radius - profile[j].radius, 2.f) +
                std::pow(profile[j + 1].height - profile[j].height, 2.f));
            const float nextAngle = 2.f * pi * static_cast<float>(i + 1) / slices;
            const float u0 = 2.f * pi * static_cast<float>(i) / slices;
            const float u1 = 2.f * pi * static_cast<float>(i + 1) / slices;
            const Vertex a{point(profile[j], i), normal,
                           {u0 * (profile[j].radius + profile[j + 1].radius) / 1.15f,
                            distance / .65f}};
            const glm::vec3 upperNormal = glm::normalize(glm::vec3{
                dy * std::cos(nextAngle), -dr, -dy * std::sin(nextAngle)});
            const Vertex b{point(profile[j + 1], i), normal,
                           {u0 * (profile[j].radius + profile[j + 1].radius) / 1.15f,
                            nextDistance / .65f}};
            const Vertex c{point(profile[j + 1], i + 1), upperNormal,
                           {u1 * (profile[j].radius + profile[j + 1].radius) / 1.15f,
                            nextDistance / .65f}};
            const Vertex d{point(profile[j], i + 1), upperNormal,
                           {u1 * (profile[j].radius + profile[j + 1].radius) / 1.15f,
                            distance / .65f}};
            pushTriangle(mesh, a, d, c);
            pushTriangle(mesh, a, c, b);
        }
    }

    for (int cap = 0; cap < 2; ++cap) {
        const int row = cap == 0 ? 0 : static_cast<int>(profile.size()) - 1;
        const float sign = cap == 0 ? -1.f : 1.f;
        const auto center = glm::vec3{0, profile[row].height, 0};
        for (int i = 0; i < slices; ++i) {
            const auto a = point(profile[row], i);
            const auto b = point(profile[row], i + 1);
            const auto uv = [radius = profile[row].radius](glm::vec3 p) {
                return glm::vec2{.5f + p.x / (2.f * radius),
                                 .5f - p.z / (2.f * radius)};
            };
            const Vertex c{center, {0, sign, 0}, {.5f, .5f}};
            const Vertex va{a, {0, sign, 0}, uv(a)};
            const Vertex vb{b, {0, sign, 0}, uv(b)};
            if (cap == 0) pushTriangle(mesh, c, vb, va);
            else pushTriangle(mesh, c, va, vb);
        }
    }
    return mesh;
}

void drawPlaneQuad(float x, float y, float z, float width, float depth,
                   float uRepeat, float vRepeat) {
    const float halfW = width * .5f;
    const float halfD = depth * .5f;
    const int nx = std::max(1, int(std::ceil(width / 3.f)));
    const int nz = std::max(1, int(std::ceil(depth / 3.f)));
    for (int j = 0; j < nz; ++j) {
        glBegin(GL_TRIANGLE_STRIP);
        glNormal3f(0, 1, 0);
        for (int i = 0; i <= nx; ++i) {
            for (int row : {j, j + 1}) {
                const float u = float(i) / nx, v = float(row) / nz;
                glTexCoord2f(u * uRepeat, v * vRepeat);
                glVertex3f(x - halfW + width * u, y, z - halfD + depth * v);
            }
        }
        glEnd();
    }
}

using Quad = std::array<glm::vec3, 4>;
glm::vec3 fuelRoofCorner(float side,float z) {
    const float a=glm::radians(11.f);
    return {-15.f+side*(14.f*std::cos(a)-.64f*std::sin(a)),
            5.3f+14.f*std::sin(a)+.64f*std::cos(a),z};
}

void drawShadow(const std::vector<glm::vec3>& points, const Color& color,
                float alpha) {
    if (points.size() < 3) return;
    glColor4f(color.r, color.g, color.b, alpha);
    glBegin(GL_TRIANGLE_FAN);
    for (const auto& p : points) glVertex3f(p.x, .052f, p.z);
    glEnd();
}

std::vector<glm::vec3> clipPolygon(const std::vector<glm::vec3>& polygon,
                                   int axis, float boundary, bool greater) {
    std::vector<glm::vec3> clipped;
    if (polygon.empty()) return clipped;
    const auto coordinate = [axis](const glm::vec3& p) {
        return axis == 0 ? p.x : p.z;
    };
    const auto inside = [&](const glm::vec3& p) {
        return greater ? coordinate(p) >= boundary : coordinate(p) <= boundary;
    };
    glm::vec3 previous = polygon.back();
    bool previousInside = inside(previous);
    for (const auto& current : polygon) {
        const bool currentInside = inside(current);
        if (currentInside != previousInside) {
            const float a = coordinate(previous);
            const float b = coordinate(current);
            const float t = (boundary - a) / (b - a);
            clipped.push_back(previous + (current - previous) * t);
        }
        if (currentInside) clipped.push_back(current);
        previous = current;
        previousInside = currentInside;
    }
    return clipped;
}

std::vector<glm::vec3> clipToPlot(std::vector<glm::vec3> polygon) {
    polygon = clipPolygon(polygon, 0, -39.5f, true);
    polygon = clipPolygon(polygon, 0, 39.5f, false);
    polygon = clipPolygon(polygon, 1, -49.5f, true);
    return clipPolygon(polygon, 1, 49.5f, false);
}

glm::vec3 directionalShadowPoint(glm::vec3 p, glm::vec3 sun) {
    const float t = p.y / sun.y;
    return {p.x - sun.x * t, .052f, p.z - sun.z * t};
}

bool pointShadowPoint(glm::vec3 p, glm::vec3 source, glm::vec3& result) {
    const float dy = p.y - source.y;
    if (std::abs(dy) < 1e-4f) return false;
    const float t = -source.y / dy;
    if (t <= 1.f) return false;
    const auto hit = source + t * (p - source);
    result = {hit.x, .052f, hit.z};
    return true;
}

void setPointLight(GLenum light, glm::vec3 position, Color ambient,
                   Color diffuse, Color specular) {
    const GLfloat pos[] = {position.x, position.y, position.z, 1.f};
    const GLfloat amb[] = {ambient.r, ambient.g, ambient.b, 1.f};
    const GLfloat dif[] = {diffuse.r, diffuse.g, diffuse.b, 1.f};
    const GLfloat spec[] = {specular.r, specular.g, specular.b, 1.f};
    glLightfv(light, GL_POSITION, pos);
    glLightfv(light, GL_AMBIENT, amb);
    glLightfv(light, GL_DIFFUSE, dif);
    glLightfv(light, GL_SPECULAR, spec);
    glLightf(light, GL_CONSTANT_ATTENUATION, 1.f);
    glLightf(light, GL_LINEAR_ATTENUATION, .03f);
    glLightf(light, GL_QUADRATIC_ATTENUATION, .003f);
    glLightf(light, GL_SPOT_CUTOFF, 180.f);
}
}  // namespace

PhaseThree::PhaseThree() = default;
PhaseThree::~PhaseThree() = default;

void PhaseThree::init(citylab::Context& ctx) {
    asphalt_ = makeTexture(ctx, 0);
    pavers_ = makeTexture(ctx, 1);
    roof_ = makeTexture(ctx, 2);
    steel_ = makeTexture(ctx, 3);
    sign_ = makeTexture(ctx, 4, false);
    wood_ = makeTexture(ctx, 5);

    ControlSurface control;
    constexpr std::array<float, 4> height0{{3.54f, 4.31f, 4.31f, 3.54f}};
    constexpr std::array<float, 4> height1{{3.54f, 4.94f, 4.94f, 3.54f}};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const float z = -20.f + 2.f * i;
            const float x = 12.f + 4.f * j;
            const float y = (i == 0 || i == 3) ? height0[j] : height1[j];
            control.points[i][j] = {x, y, z};
        }
    }
    // Exact subdivision preserves the surface and C1 continuity at u = 0.5.
    ControlSurface left, right;
    for (int j = 0; j < 4; ++j) {
        const auto a = control.points[0][j], b = control.points[1][j];
        const auto c = control.points[2][j], d = control.points[3][j];
        const auto ab = (a+b)*.5f, bc = (b+c)*.5f, cd = (c+d)*.5f;
        const auto abc = (ab+bc)*.5f, bcd = (bc+cd)*.5f;
        const auto mid = (abc+bcd)*.5f;
        left.points[0][j]=a; left.points[1][j]=ab;
        left.points[2][j]=abc; left.points[3][j]=mid;
        right.points[0][j]=mid; right.points[1][j]=bcd;
        right.points[2][j]=cd; right.points[3][j]=d;
    }
    roofMesh_ = std::make_unique<MeshData>(makeRoofMesh(left, 0.f));
    auto other = makeRoofMesh(right, .5f);
    roofMesh_->strips.insert(roofMesh_->strips.end(), other.strips.begin(), other.strips.end());
    roofMesh_->normalSamples.insert(roofMesh_->normalSamples.end(), other.normalSamples.begin(), other.normalSamples.end());
    flatRoofMesh_ = std::make_unique<MeshData>(makeFlatRoofMesh(left, 0.f));
    auto flatOther = makeFlatRoofMesh(right, .5f);
    flatRoofMesh_->triangles.insert(flatRoofMesh_->triangles.end(), flatOther.triangles.begin(), flatOther.triangles.end());
    roofMidpoint_ = evaluate(control, .5f, .5f).point;
    tankMesh_ = std::make_unique<MeshData>(makeTankMesh());
    for (int i=0;i<2;++i) {
        roofLists_[i]=glGenLists(1);
        glNewList(roofLists_[i],GL_COMPILE);
        drawMesh(i ? *flatRoofMesh_ : *roofMesh_, roof_);
        glEndList();
    }
}

void PhaseThree::drawTexturedPlane(unsigned texture, float x, float y, float z,
                                   float width, float depth,
                                   float repeatsPerMeter) const {
    glPushAttrib(GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    setMaterial(matteSpecular, 0.f);
    glColor3f(1, 1, 1);
    drawPlaneQuad(x, y, z, width, depth,
                  width * repeatsPerMeter, depth * repeatsPerMeter);
    glPopAttrib();
}

void PhaseThree::drawStaticGeometry(bool flatRoofNormals) const {
    glPushAttrib(GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT |
                 GL_LINE_BIT);
    glShadeModel(flatRoofNormals ? GL_FLAT : GL_SMOOTH);
    setMaterial(satinSpecular, satinShininess);
    glCallList(roofLists_[flatRoofNormals ? 1 : 0]);
    glDisable(GL_TEXTURE_2D);
    glColor3f(.22f, .29f, .30f);
    glLineWidth(3.f);
    glBegin(GL_LINES);
    for (float x : {12.4f, 23.6f}) {
        for (float z : {-19.73f, -14.27f}) {
            glNormal3f(0, 0, 1);
            glVertex3f(x, 3.53f, z);
            glVertex3f(x, 3.64f, z);
        }
    }
    glEnd();
    glPopAttrib();
}

void PhaseThree::applyTextureFiltering(bool mipmapsEnabled) const {
    if (mipmapState_ == int(mipmapsEnabled)) return;
    mipmapState_ = int(mipmapsEnabled);
    GLint priorBinding=0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&priorBinding);
    const unsigned textures[] = {asphalt_, pavers_, roof_, steel_, sign_, wood_};
    const GLint minFilter = mipmapsEnabled ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST;
    for (const unsigned texture : textures) {
        if (texture == 0) continue;
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
    }
    glBindTexture(GL_TEXTURE_2D,static_cast<GLuint>(priorBinding));
}

void PhaseThree::configureLights(const citylab::Frame& frame, float evZ,
                                 bool includeAmbient, int spotMode) const {
    setMaterial(matteSpecular, 0.f);
    const bool night = frame.daylight < .42f;
    const GLenum lights[] = {GL_LIGHT1, GL_LIGHT2, GL_LIGHT3, GL_LIGHT4};
    if (!night) {
        for (const auto light : lights) glDisable(light);
        return;
    }
    glEnable(GL_LIGHTING);
    for (const auto light : lights) glEnable(light);
    const auto ambient = [includeAmbient](Color color) {
        return includeAmbient ? color : Color{0.f};
    };
    setPointLight(GL_LIGHT1, {-15.f, 5.05f, 16.f}, ambient({.22f, .14f, .08f}),
                  {1.f, .61f, .34f}, {.50f, .36f, .22f});
    setPointLight(GL_LIGHT2, {21.f, 3.75f, -2.6f}, ambient({.06f, .18f, .20f}),
                  {.36f, .88f, 1.f}, {.32f, .62f, .72f});
    setPointLight(GL_LIGHT3, {0.f, 4.3f, -28.f}, ambient({.22f, .16f, .10f}),
                  {1.f, .82f, .58f}, {.56f, .46f, .34f});
    setPointLight(GL_LIGHT4, {21.f, .68f, evZ - 2.19f}, ambient({.10f, .12f, .14f}),
                  {.74f, .90f, 1.f}, {.42f, .54f, .68f});
    // Three isolated diagnostic overrides; normal mode is always the default.
    const GLfloat direction[] = {spotMode == 3 ? -.55f : 0.f, -.18f, -1.f};
    glLightfv(GL_LIGHT4, GL_SPOT_DIRECTION, direction);
    glLightf(GL_LIGHT4, GL_SPOT_CUTOFF, spotMode == 1 ? 65.f : 36.f);
    glLightf(GL_LIGHT4, GL_SPOT_EXPONENT, spotMode == 2 ? 2.f : 12.f);
}

void PhaseThree::drawShadows(const citylab::Frame& frame, float evZ) const {
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT |
                 GL_CURRENT_BIT | GL_TEXTURE_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    if (frame.daylight > .04f && frame.sunDirection.y > .10f) {
        const auto sun = glm::normalize(frame.sunDirection);
        const std::array<Quad,4> casters{{
            {{fuelRoofCorner(-1,6.5f),{-15.f,5.94f,6.5f},
              {-15.f,5.94f,25.5f},fuelRoofCorner(-1,25.5f)}},
            {{{-15.f,5.94f,6.5f},fuelRoofCorner(1,6.5f),
              fuelRoofCorner(1,25.5f),{-15.f,5.94f,25.5f}}},
            {{{-11.3f,8.35f,-40.65f},{11.3f,8.35f,-40.65f},
              {11.3f,8.35f,-29.35f},{-11.3f,8.35f,-29.35f}}},
            {{{-19.875f,4.215f,-6.61f},{-14.125f,4.215f,-6.61f},
              {-14.125f,4.215f,.61f},{-19.875f,4.215f,.61f}}}
        }};
        for (const auto& caster : casters) {
            std::vector<glm::vec3> shadow;
            shadow.reserve(caster.size());
            for (std::size_t i = 0; i < caster.size(); ++i)
                shadow.push_back(directionalShadowPoint(caster[i], sun));
            drawShadow(clipToPlot(std::move(shadow)), {.055f, .065f, .075f}, .27f);
        }
    }

    if (frame.daylight > .04f && frame.sunDirection.y > .10f) {
        std::vector<glm::vec3> shadow;
        for (float dx : {-1.02f, 1.02f}) {
            shadow.push_back(directionalShadowPoint({21.f+dx,1.42f,evZ-2.2f},frame.sunDirection));
            shadow.push_back(directionalShadowPoint({21.f+dx,1.42f,evZ+2.2f},frame.sunDirection));
        }
        std::swap(shadow[2],shadow[3]);
        drawShadow(clipToPlot(std::move(shadow)), {.055f,.065f,.075f}, .30f);
    }
    if (frame.daylight < .42f) {
        const glm::vec3 source{21.f, 3.75f, -2.6f};
        const std::array<glm::vec3, 4> carTop{{
            {21.f - 1.02f, 1.42f, evZ - 2.2f},
            {21.f + 1.02f, 1.42f, evZ - 2.2f},
            {21.f + 1.02f, 1.42f, evZ + 2.2f},
            {21.f - 1.02f, 1.42f, evZ + 2.2f}
        }};
        std::vector<glm::vec3> shadow;
        shadow.reserve(carTop.size());
        bool valid = true;
        for (const auto& corner : carTop) {
            glm::vec3 point{};
            valid = pointShadowPoint(corner, source, point) && valid;
            shadow.push_back(point);
        }
        if (valid)
            drawShadow(clipToPlot(std::move(shadow)), {.025f, .030f, .035f}, .42f);
    }
    glDepthMask(GL_TRUE);
    glPopAttrib();
}

void PhaseThree::drawNightFixtures(const citylab::Frame& frame, float evZ) const {
    const bool night = frame.daylight < .42f;
    const float level = night ? .92f : .035f;
    const Color emission = Color{.92f, .72f, .40f} * level;
    const Color coolEmission = Color{.40f, .77f, 1.f} * level;

    // A textured panel on the existing gate tower, plus canopy fixtures and an EV
    // canopy strip. Their emission falls to a low daytime value.
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT | GL_LIGHTING_BIT);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, sign_);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    setMaterial({.20f, .20f, .20f}, 16.f, emission);
    glColor3f(.95f, .91f, .80f);
    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);
    glTexCoord2f(0, 0); glVertex3f(-12.58f, 1.05f, 45.19f);
    glTexCoord2f(1, 0); glVertex3f(-11.22f, 1.05f, 45.19f);
    glTexCoord2f(1, 1); glVertex3f(-11.22f, 1.92f, 45.19f);
    glTexCoord2f(0, 1); glVertex3f(-12.58f, 1.92f, 45.19f);
    glEnd();
    glPopAttrib();

    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT);
    setMaterial(matteSpecular,0.f,emission*.85f);
    for (float side : {-1.f,1.f}) {
        for (float z : {34.f,26.f,16.f,5.f,-6.f,-18.f,-26.f})
            drawing::block(side*1.68f,.052f,z,.09f,.033f,.62f,{.88f,.76f,.48f});
        drawing::block(side*2.18f,2.4f,-29.12f,.09f,.68f,.025f,{1.f,.84f,.57f});
    }
    // Warm wayfinding bars aligned with the actual entrance pylon.
    for (float y : {5.14f,7.44f})
        drawing::block(-11.9f+.09f*(y-.44f),y,45.21f,1.65f,.11f,.038f,{1.f,.72f,.28f});
    glPopAttrib();

    const auto horizontal = [&](float x0, float x1, float z0, float z1,
                                Color glow) {
        glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT |
                     GL_TEXTURE_BIT);
        glDisable(GL_TEXTURE_2D);
        setMaterial({.17f, .17f, .17f}, 8.f, glow);
        glColor3f(1, .95f, .82f);
        glBegin(GL_QUADS);
        glNormal3f(0, -1, 0);
        glVertex3f(x0, 5.29f, z0);
        glVertex3f(x1, 5.29f, z0);
        glVertex3f(x1, 5.29f, z1);
        glVertex3f(x0, 5.29f, z1);
        glEnd();
        glPopAttrib();
    };
    horizontal(-25.f, -5.f, 10.1f, 10.34f, emission);
    glPushAttrib(GL_LIGHTING_BIT | GL_CURRENT_BIT);
    setMaterial(satinSpecular,satinShininess,emission);
    drawing::block(0.f,3.54f,-29.03f,4.35f,.075f,.055f,{1.f,.85f,.55f});
    glPopAttrib();
    horizontal(-25.f, -5.f, 21.65f, 21.89f, emission);

    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT | GL_TEXTURE_BIT);
    glDisable(GL_TEXTURE_2D);
    setMaterial({.12f, .18f, .20f}, 10.f, coolEmission);
    glColor3f(.84f, .94f, 1.f);
    glBegin(GL_QUADS);
    glNormal3f(0, -1, 0);
    for (float x : {6.f,16.f,26.f}) {
        glVertex3f(x-2.f,3.94f,-1.47f);
        glVertex3f(x+2.f,3.94f,-1.47f);
        glVertex3f(x+2.f,3.94f,-1.32f);
        glVertex3f(x-2.f,3.94f,-1.32f);
    }
    glEnd();
    glPopAttrib();

    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT | GL_LIGHTING_BIT);
    glDisable(GL_TEXTURE_2D);
    setMaterial({.20f, .25f, .30f}, 10.f, coolEmission);
    glColor3f(1.f, 1.f, 1.f);
    glBegin(GL_QUADS);
    glNormal3f(0, 0, -1);
    for (float x : {20.50f, 21.50f}) {
        glVertex3f(x - .18f, .50f, evZ - 2.18f);
        glVertex3f(x - .18f, .80f, evZ - 2.18f);
        glVertex3f(x + .18f, .80f, evZ - 2.18f);
        glVertex3f(x + .18f, .50f, evZ - 2.18f);
    }
    glEnd();
    glPopAttrib();
}

void PhaseThree::drawNormalOverlay(const citylab::Frame& frame) const {
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LINE_BIT | GL_TEXTURE_BIT |
                 GL_LIGHTING_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glColor3f(1.f, .90f, .12f);
    glLineWidth(1.f);
    glBegin(GL_LINES);
    const auto emit = [](const MeshData& mesh, glm::vec3 offset) {
        for (const auto& [p, n] : mesh.normalSamples) {
            glVertex3f(p.x + offset.x, p.y + offset.y, p.z + offset.z);
            const auto tip = p + n * .34f;
            glVertex3f(tip.x + offset.x, tip.y + offset.y,
                       tip.z + offset.z);
        }
    };
    emit(*roofMesh_, {0, 0, 0});
    emit(*tankMesh_, {-27.65f, .26f, -31.4f});
    glEnd();
    glPushMatrix();
    glTranslatef(roofMidpoint_.x, roofMidpoint_.y+.06f, roofMidpoint_.z);
    glColor3f(1,.36f,.04f);
    citylab::shapes::sphere(.12f,8,4);
    glPopMatrix();
    if (frame.daylight > .04f && frame.sunDirection.y > .10f) {
        const auto p=directionalShadowPoint(fuelRoofCorner(-1,6.5f),frame.sunDirection);
        if (std::abs(p.x)<39.4f && std::abs(p.z)<49.4f) {
            glPushMatrix(); glTranslatef(p.x,.17f,p.z);
            citylab::shapes::sphere(.12f,8,4);
            glPopMatrix();
        }
    }
    glPopAttrib();
}

}  // namespace team22
