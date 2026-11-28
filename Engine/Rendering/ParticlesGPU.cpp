#include "Rendering/ParticlesGPU.hpp"

#include "Core/Log.hpp"
#include "Rendering/FrameAllocator.hpp"
#include "Rendering/GraphicsDevice.hpp"
#include "Rendering/Particles.hpp"
#include "Rendering/ShaderLibrary.hpp"
#include "Physics/Physics.hpp"
#include "Scene/Components.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace molten {

namespace {

constexpr int kMostSlots = 1000000;        // a million particles in one emitter is already more than any frame can draw

/// A buffer for the kernels. `zeroed` makes it one the processor can see, and clears it: what a
/// buffer the GPU keeps to itself holds when it is new is not said anywhere, and an emitter's
/// slots must start empty (a whole life of 0).
NS::SharedPtr<MTL::Buffer> newBuffer(MTL::Device* device, size_t bytes, const char* name, bool zeroed = false) {
    if (!device || bytes == 0) return {};
    MTL::ResourceOptions options = zeroed ? MTL::ResourceStorageModeShared : MTL::ResourceStorageModePrivate;
    NS::SharedPtr<MTL::Buffer> buffer = NS::TransferPtr(device->newBuffer(bytes, options));
    if (!buffer) return {};
    buffer->setLabel(NS::String::string(name, NS::UTF8StringEncoding));
    if (zeroed) std::memset(buffer->contents(), 0, bytes);
    return buffer;
}

void dispatch(MTL::ComputeCommandEncoder* encoder, MTL::ComputePipelineState* pipeline, size_t threads) {
    if (threads == 0) return;
    // (A kernel of one thread gets one thread, not a group of them all writing the same thing.)
    const NS::UInteger group = std::min<NS::UInteger>(std::min<NS::UInteger>(pipeline->maxTotalThreadsPerThreadgroup(), 256), threads);
    encoder->setComputePipelineState(pipeline);
    encoder->dispatchThreadgroups(MTL::Size((threads + group - 1) / group, 1, 1), MTL::Size(group, 1, 1));
}

}  // namespace

std::vector<gpu::ParticleObstacle> particleObstacles(Scene& scene, Vec3 around, int most) {
    std::vector<std::pair<float, gpu::ParticleObstacle>> found;
    scene.each<Collider, Transform>([&](Entity, Collider& collider, Transform& transform) {
        if (!transform.isActiveInHierarchy || collider.isTrigger) return;
        float shape = collider.shape == ColliderShape::Box ? 0.0f : collider.shape == ColliderShape::Sphere ? 1.0f : collider.shape == ColliderShape::Capsule ? 2.0f : -1.0f;
        if (shape < 0) return;
        Vec3 position, scale;
        Quat rotation;
        decompose(transform.world, position, rotation, scale);
        Vec3 middle = position + rotate(rotation, collider.offset);
        gpu::ParticleObstacle obstacle{};
        obstacle.middle = Vec4{middle.x, middle.y, middle.z, shape};
        obstacle.rotation = Vec4{rotation.vector.x, rotation.vector.y, rotation.vector.z, rotation.vector.w};
        obstacle.size = Vec4{collider.shape == ColliderShape::Box ? collider.halfExtents.x : collider.radius,
                             collider.shape == ColliderShape::Box ? collider.halfExtents.y : collider.halfHeight,
                             collider.halfExtents.z, 0.0f};
        found.emplace_back(simd::distance_squared(middle, around), obstacle);
    });
    // The nearest come first: an emitter only ever meets what is near it, and there is room for a few.
    const size_t keep = std::min(found.size(), size_t(std::max(most, 0)));
    std::partial_sort(found.begin(), found.begin() + long(keep), found.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<gpu::ParticleObstacle> out;
    out.reserve(keep);
    for (size_t i = 0; i < keep; i++) out.push_back(found[i].second);
    return out;
}

const GpuParticles::State* GpuParticles::find(Entity entity) const {
    auto found = states_.find(entity.index);
    if (found == states_.end() || !found->second.particles || !found->second.hasRun) return nullptr;
    return &found->second;
}

int GpuParticles::alive() const {
    int total = 0;
    for (const auto& [index, state] : states_) total += state.alive;
    return total;
}

void GpuParticles::dropUnseen(const std::vector<uint32_t>& seen) {
    for (auto it = states_.begin(); it != states_.end();) {
        it = std::find(seen.begin(), seen.end(), it->first) != seen.end() ? std::next(it) : states_.erase(it);
    }
}

GpuParticles::State* GpuParticles::ensure(Entity entity, const ParticleEmitter& emitter, GraphicsDevice& device, float share) {
    State& state = states_[entity.index];
    const int slots = std::clamp(int(float(emitter.maxParticles) * share), 1, kMostSlots);
    const int trailPoints = emitter.trailPoints >= 2 ? std::min(emitter.trailPoints, int(gpu::MMMaxTrailPoints)) : 0;
    if (state.particles && state.slots == slots && state.trailPoints == trailPoints) return &state;

    // Its first frame, or its size changed in the Inspector: new buffers, and it starts empty.
    state = State{};
    state.slots = slots;
    state.trailPoints = trailPoints;
    state.particles = newBuffer(device.device(), sizeof(gpu::GpuParticle) * size_t(slots), "Particles", true);
    state.living = newBuffer(device.device(), sizeof(uint32_t) * size_t(slots), "Particles alive");
    state.count = newBuffer(device.device(), sizeof(uint32_t), "Particles alive, how many", true);
    state.drawArguments = newBuffer(device.device(), sizeof(uint32_t) * 8, "Particle draw arguments");
    if (trailPoints > 0) {
        state.trails = newBuffer(device.device(), sizeof(Vec4) * size_t(slots) * size_t(trailPoints), "Particle trails");
    } else {
        // The kernels are given a buffer either way; one place is enough when there are no trails.
        state.trails = newBuffer(device.device(), sizeof(Vec4), "Particle trails");
    }
    if (!state.particles || !state.living || !state.count || !state.drawArguments || !state.trails) {
        logWarning("no room on the GPU for %d particles: this emitter shows none", slots);
        state = State{};
        return nullptr;
    }
    return &state;
}

void GpuParticles::simulate(MTL::CommandBuffer* commandBuffer, Scene& scene, GraphicsDevice& device, ShaderLibrary& shaders,
                            FrameAllocator& allocator, float dt, Vec3 wind, float gustiness, double time, float share) {
    share = std::clamp(share, 0.01f, 1.0f);
    // Is there anything to do at all? (Nothing is made, and no encoder opened, for a scene
    // whose emitters all run on the processor.)
    bool any = false;
    scene.each<ParticleEmitter, Transform>([&](Entity, ParticleEmitter& emitter, Transform& transform) {
        any = any || (emitter.onGPU && transform.isActiveInHierarchy);
    });
    if (!any) {
        states_.clear();
        return;
    }

    MTL::ComputePipelineState* begin = shaders.computePipeline("particle_begin");
    MTL::ComputePipelineState* freeList = shaders.computePipeline("particle_free_list");
    MTL::ComputePipelineState* emit = shaders.computePipeline("particle_emit");
    MTL::ComputePipelineState* step = shaders.computePipeline("particle_simulate");
    MTL::ComputePipelineState* gather = shaders.computePipeline("particle_gather");
    MTL::ComputePipelineState* arguments = shaders.computePipeline("particle_draw_arguments");
    if (!begin || !freeList || !emit || !step || !gather || !arguments) {
        logWarning("no particle kernels in the shader library: emitters on the GPU show nothing");
        states_.clear();
        return;
    }

    std::vector<uint32_t> seen;
    MTL::ComputeCommandEncoder* encoder = commandBuffer->computeCommandEncoder();
    if (!encoder) return;
    encoder->setLabel(NS::String::string("Particles", NS::UTF8StringEncoding));

    scene.each<ParticleEmitter, Transform>([&](Entity entity, ParticleEmitter& emitter, Transform& transform) {
        if (!emitter.onGPU) return;
        if (!transform.isActiveInHierarchy || !emitter.isSimulated) {
            // Nobody is looking at it (an editor turns those off), or it is not in the scene now:
            // it keeps nothing, and starts afresh when it comes back.
            states_.erase(entity.index);
            return;
        }
        State* state = ensure(entity, emitter, device, share);
        if (!state) return;
        seen.push_back(entity.index);
        // An emitter that has never run starts with nothing: its slots were cleared when they
        // were made, and an empty slot is one whose particle has no life at all.
        if (!state->hasRun) emitter.isSeeded = false;
        if (!emitter.isSeeded) {
            emitter.isSeeded = true;
            emitter.pendingBurst += emitter.burstAtStart;
            emitter.age = 0;
            emitter.burstTimer = 0;
            emitter.hasLastOrigin = false;
            emitter.spawnAccumulator = 0;
            emitter.distanceAccumulator = 0;
        }

        const Vec3 origin = transform.worldPosition();
        const bool isLocal = emitter.space == ParticleEmitter::Space::Local;
        Vec3 position, scale;
        Quat rotation;
        decompose(transform.world, position, rotation, scale);
        const Quat toLocal = simd::conjugate(rotation);
        auto inSpace = [&](Vec3 v) { return isLocal ? rotate(toLocal, v) : v; };
        const Vec3 axis = safeNormalize(emitter.direction);
        const Vec3 orbitAxis = isLocal ? axis : safeNormalize(rotate(rotation, axis));
        const int frames = std::max(emitter.sheetColumns, 1) * std::max(emitter.sheetRows, 1);

        // What its particles bounce off: the colliders nearest this emitter, which is all its
        // particles can reach. (In its entity's own axes they do not bounce: the colliders are
        // in the world, and a system carried along with its entity is not.)
        obstacles_.clear();
        if (emitter.collides && !isLocal) obstacles_ = particleObstacles(scene, origin, int(gpu::MMMaxParticleObstacles));
        FrameAllocator::Allocation obstacleBuffer = allocator.copyArray(obstacles_.data(), obstacles_.size());

        // Everything that is the same for every particle of this step.
        gpu::ParticleSimUniforms sim{};
        sim.world = transform.world;
        sim.toLocal = Vec4{toLocal.vector.x, toLocal.vector.y, toLocal.vector.z, toLocal.vector.w};
        Vec3 gravity = inSpace(emitter.gravity), up = inSpace(Vec3{0, 1, 0});
        sim.gravityAndDrag = Vec4{gravity.x, gravity.y, gravity.z, std::max(emitter.drag, 0.0f)};
        sim.upAndBuoyancy = Vec4{up.x, up.y, up.z, emitter.buoyancy};
        sim.windAndInfluence = Vec4{wind.x, wind.y, wind.z, std::max(emitter.windInfluence, 0.0f)};
        sim.swirl = Vec4{std::max(emitter.turbulence, 0.0f), std::max(emitter.turbulenceSize, 0.01f), emitter.turbulenceSpeed,
                         float(std::clamp(emitter.turbulenceOctaves, 1, 3))};
        sim.driftAndRadial = Vec4{emitter.drift.x, emitter.drift.y, emitter.drift.z, emitter.radial};
        const Vec3 middle = isLocal ? Vec3{0, 0, 0} : origin;
        sim.middleAndOrbital = Vec4{middle.x, middle.y, middle.z, emitter.orbital};
        sim.axisAndGust = Vec4{orbitAxis.x, orbitAxis.y, orbitAxis.z, gustiness};
        sim.bounce = Vec4{std::clamp(emitter.bounciness, 0.0f, 1.0f), std::clamp(emitter.friction, 0.0f, 1.0f), emitter.floorHeight,
                          std::clamp(emitter.lifetimeLoss, 0.0f, 1.0f)};
        sim.flags = Vec4{isLocal ? 1.0f : 0.0f, emitter.bounces ? 1.0f : 0.0f,
                         obstacles_.empty() ? 0.0f : 1.0f, emitter.diesOnHit ? 1.0f : 0.0f};
        sim.trailShape = Vec4{float(state->trailPoints), std::max(emitter.trailSeconds, 0.01f), 0, 0};
        sim.bornDirection = Vec4{axis.x, axis.y, axis.z, std::max(emitter.spread, 0.0f)};
        sim.bornShape = Vec4{float(int(emitter.shape)), emitter.fromShell ? 1.0f : 0.0f, std::max(emitter.spawnRadius, 0.0f), float(frames)};
        sim.bornBox = Vec4{emitter.boxSize.x, emitter.boxSize.y, emitter.boxSize.z, 0};
        sim.bornSpeed = Vec4{emitter.speedMin, emitter.speedMax, std::max(emitter.lifetimeMin, 0.01f), std::max(emitter.lifetimeMax, 0.01f)};
        sim.bornTurn = Vec4{emitter.randomRotation ? 1.0f : 0.0f, emitter.spinMin, emitter.spinMax, 0};
        sim.bornVary = Vec4{std::clamp(emitter.sizeVariation, 0.0f, 1.0f), std::clamp(emitter.shadeVariation, 0.0f, 1.0f),
                            emitter.randomFrame ? 1.0f : 0.0f, 0};

        // How many steps this frame: one, or, the first time for an emitter that should look as
        // if it had been running already, as many as its particles' lives are long.
        const float speed = std::max(emitter.simulationSpeed, 0.0f);
        std::vector<float> steps;
        if (!state->hasRun && emitter.prewarm) {
            // Thirty steps a second of its particles' lives, but fewer the more of them there
            // are: a million particles stepped sixty times would hold the first frame up.
            const float span = std::max(emitter.lifetimeMax, 0.1f) + emitter.startDelay;
            const int most = state->slots > 100000 ? 12 : state->slots > 10000 ? 30 : 60;
            const int count = std::min(int(span * 30.0f) + 1, most);
            steps.assign(size_t(count), span / float(count));
        }
        steps.push_back(dt * speed);

        for (float stepSeconds : steps) {
            const ParticleBirths births = particleBirths(emitter, origin, stepSeconds, state->alive > 0);
            sim.steps = Vec4{stepSeconds, float(time), float(state->slots), float(obstacles_.size())};
            sim.bornFrom = Vec4{births.from.x, births.from.y, births.from.z, births.knowsWhereItWas ? 1.0f : 0.0f};
            sim.bornMoved = Vec4{births.moved.x, births.moved.y, births.moved.z, 0};
            sim.bornVelocity = Vec4{births.velocity.x, births.velocity.y, births.velocity.z, emitter.inheritVelocity};
            // As many as this quality level's share of them asks for, the fraction left over
            // carried to the next step so that a share of a tenth still emits a tenth.
            float wanted = float(births.count) * share + state->bornCarry;
            const int born = std::min(int(wanted), state->slots);
            state->bornCarry = wanted - std::floor(wanted);
            sim.emit = simd::uint4{uint32_t(born), 0, 0x9e3779b9u * (state->step + 1u), 0};
            state->step++;

            FrameAllocator::Allocation uniforms = allocator.copy(sim);
            encoder->setBuffer(state->particles.get(), 0, 0);
            encoder->setBuffer(state->trails.get(), 0, 1);
            encoder->setBuffer(uniforms.buffer, uniforms.offset, 2);
            encoder->setBuffer(obstacleBuffer.buffer, obstacleBuffer.offset, 3);
            // The living first, so that the newborn are not moved on the step they are born in
            // (as the processor's are not), and so that a slot freed now can take one of them.
            dispatch(encoder, step, size_t(state->slots));
            if (born > 0) {
                // Which slots are empty, for the newborn to take: counted into `count`, listed in
                // `living`, which the gathering below only writes once they have been used up.
                encoder->setBuffer(state->count.get(), 0, 0);
                dispatch(encoder, begin, 1);
                encoder->setBuffer(state->particles.get(), 0, 0);
                encoder->setBuffer(state->living.get(), 0, 1);
                encoder->setBuffer(state->count.get(), 0, 2);
                encoder->setBuffer(uniforms.buffer, uniforms.offset, 3);
                dispatch(encoder, freeList, size_t(state->slots));
                encoder->setBuffer(state->particles.get(), 0, 0);
                encoder->setBuffer(state->trails.get(), 0, 1);
                encoder->setBuffer(uniforms.buffer, uniforms.offset, 2);
                encoder->setBuffer(obstacleBuffer.buffer, obstacleBuffer.offset, 3);
                encoder->setBuffer(state->living.get(), 0, 4);
                encoder->setBuffer(state->count.get(), 0, 5);
                dispatch(encoder, emit, size_t(born));
            }
        }

        // Which of them to draw, and the arguments of the draws: the GPU counts them itself.
        encoder->setBuffer(state->count.get(), 0, 0);
        dispatch(encoder, begin, 1);
        FrameAllocator::Allocation uniforms = allocator.copy(sim);
        encoder->setBuffer(state->particles.get(), 0, 0);
        encoder->setBuffer(state->living.get(), 0, 1);
        encoder->setBuffer(state->count.get(), 0, 2);
        encoder->setBuffer(uniforms.buffer, uniforms.offset, 3);
        dispatch(encoder, gather, size_t(state->slots));
        encoder->setBuffer(state->count.get(), 0, 0);
        encoder->setBuffer(state->drawArguments.get(), 0, 1);
        encoder->setBuffer(state->drawArguments.get(), sizeof(uint32_t) * 4, 2);
        encoder->setBuffer(uniforms.buffer, uniforms.offset, 3);
        dispatch(encoder, arguments, 1);

        // What the GPU counted the frame before: for the statistics only, never waited for.
        state->alive = int(*static_cast<const uint32_t*>(state->count->contents()));
        state->hasRun = true;
    });
    encoder->endEncoding();
    dropUnseen(seen);          // the emitters that are gone, turned off, or no longer on the GPU
}

}  // namespace molten
