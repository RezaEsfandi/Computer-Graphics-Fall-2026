#pragma once

#include <memory>

#include <citylab/Context.h>

namespace team22 {

class PhaseThree {
public:
    struct MeshData;
    PhaseThree();
    ~PhaseThree();
    void init(citylab::Context& ctx);

    void drawTexturedPlane(unsigned texture, float x, float y, float z,
                           float width, float depth, float repeatsPerMeter) const;
    void drawStaticGeometry(bool flatRoofNormals) const;
    void applyTextureFiltering(bool mipmapsEnabled) const;
    void configureLights(const citylab::Frame& frame, float evZ,
                         bool includeAmbient, int spotMode = 0) const;
    void drawShadows(const citylab::Frame& frame, float evZ) const;
    void drawNightFixtures(const citylab::Frame& frame, float evZ) const;
    void drawNormalOverlay(const citylab::Frame& frame) const;

    unsigned asphaltTexture() const { return asphalt_; }
    unsigned paverTexture() const { return pavers_; }
    unsigned woodTexture() const { return wood_; }
    unsigned steelTexture() const { return steel_; }

private:
    glm::vec3 roofMidpoint_{};
    unsigned roofLists_[2]{};
    mutable int mipmapState_ = -1;
    unsigned asphalt_ = 0;
    unsigned pavers_ = 0;
    unsigned roof_ = 0;
    unsigned steel_ = 0;
    unsigned sign_ = 0;
    unsigned wood_ = 0;

    std::unique_ptr<MeshData> roofMesh_;
    std::unique_ptr<MeshData> flatRoofMesh_;
    std::unique_ptr<MeshData> tankMesh_;
};

}  // namespace team22
