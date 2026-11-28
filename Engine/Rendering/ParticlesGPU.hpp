// ParticlesGPU.hpp
// Particles simulated on the GPU: the state each emitter keeps between frames, and the kernels
// that move it (Shaders/ParticleSim.metal).
//
// The processor's particles (Rendering/Particles.hpp) are the right default: a few hundred
// sparks or puffs, which a script can read and act on. An emitter with `onGPU` on hands its
// particles to the GPU instead, and may then have hundreds of thousands of them: rain over a
// whole town, a sandstorm, the spray behind a boat, sparks off a grinder. They live in buffers
// the processor never reads, are drawn straight from them with the count the GPU itself worked
// out (an indirect draw), and may draw a ribbon behind each (`trailPoints`).
//
// What the processor still does for them is the bookkeeping that is not per particle: how many
// are born this step (the rate, the bursts, the meters moved, the delay and the duration, all
// in `particleBirths`), where the emitter is, and what they bounce off.
#pragma once

#include "Rendering/GPUTypes.hpp"
#include "Scene/Scene.hpp"

#include <Metal/Metal.hpp>

#include <unordered_map>
#include <vector>

namespace molten {

class GraphicsDevice;
class ShaderLibrary;
class FrameAllocator;
struct ParticleEmitter;

class GpuParticles {
public:
    /// What one emitter keeps on the GPU. Everything here is written by the kernels and read by
    /// the drawing; the processor only ever sees `alive`, and that a frame late.
    struct State {
        NS::SharedPtr<MTL::Buffer> particles;    // GpuParticle[slots]
        NS::SharedPtr<MTL::Buffer> trails;       // float4[slots * trailPoints], where each has been
        NS::SharedPtr<MTL::Buffer> living;       // uint[slots]: the slots that hold a living particle (and, earlier in the frame, the empty ones)
        NS::SharedPtr<MTL::Buffer> count;        // one uint: how many that is (shared, so the statistics can read it)
        NS::SharedPtr<MTL::Buffer> drawArguments;// two sets of draw arguments: the squares, then the ribbons
        int slots = 0;
        int trailPoints = 0;
        uint32_t step = 0;                       // counts the steps: what makes each one's numbers differ
        int alive = 0;                           // what the GPU counted, read a frame later
        float bornCarry = 0;                     // the fraction of a particle a share of less than all leaves over
        bool hasRun = false;
    };

    /// Moves every emitter of the scene that asks for the GPU, one step of `dt` seconds, in one
    /// compute encoder. Needs up-to-date Transform::world matrices. `share` is how many of the
    /// particles an emitter asks for this quality level gives it (GameQuality::gpuParticleShare).
    void simulate(MTL::CommandBuffer* commandBuffer, Scene& scene, GraphicsDevice& device, ShaderLibrary& shaders,
                  FrameAllocator& allocator, float dt, Vec3 wind, float gustiness, double time, float share = 1.0f);

    /// The state of an entity's emitter, or nullptr if it has none (it is not on the GPU, it was
    /// turned off, or no buffer could be made for it).
    const State* find(Entity entity) const;

    /// Particles alive on the GPU, over every emitter, as the GPU counted them last frame.
    int alive() const;

private:
    State* ensure(Entity entity, const ParticleEmitter& emitter, GraphicsDevice& device, float share);
    /// Frees what every emitter stepped this frame did not claim: those gone from the scene,
    /// turned off, or no longer on the GPU.
    void dropUnseen(const std::vector<uint32_t>& seen);
    std::unordered_map<uint32_t, State> states_;
    std::vector<gpu::ParticleObstacle> obstacles_;      // what one emitter's particles bounce off, while it is stepped
};

/// What the colliders of a scene look like to particles: the nearest `most` to `around`, which
/// is where the emitter is (an emitter only ever meets what is near it).
std::vector<gpu::ParticleObstacle> particleObstacles(Scene& scene, Vec3 around, int most);

}  // namespace molten
