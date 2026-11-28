// ParticleSim.metal
// Particles simulated on the GPU: three kernels a frame for each emitter that asks for it
// (ParticleEmitter::onGPU, Rendering/ParticlesGPU.hpp).
//
//   particle_simulate   every slot: aged, pushed by the forces, moved, bounced off what it meets
//   particle_free_list  the slots nothing lives in, into a list
//   particle_emit       the newborn of this step, each into one slot of that list
//   particle_gather     the slots that hold a living particle, into the list the drawing reads,
//                       and how many there are into the arguments of its draw
//
// The free list and the list of the living share one buffer: the first is used up before the
// second is written, and neither outlives the frame.
//
// The particles themselves never leave the GPU. What the processor still does is count how many
// are born this step (the rate, the bursts, the meters moved) and say where the emitter is.
// The arithmetic is the same as Rendering/Particles.cpp does for the processor's particles, so
// that an effect looks the same whichever simulates it.

#include "Common.metal"

// ---------------------------------------------------------------- numbers that differ

// Every particle needs numbers of its own and no two the same. They come from the slot it is
// born in, the step, and what it is asking for, mixed well enough that nothing lines up.
static uint scramble(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float nextNumber(thread uint &state) {
    state = state * 1664525u + 1013904223u;
    return float(scramble(state) >> 8) * (1.0 / 16777216.0);
}

static float between(thread uint &state, float low, float high) {
    return low + (high - low) * nextNumber(state);
}

static float3 onBall(thread uint &state) {
    float z = between(state, -1.0, 1.0);
    float angle = between(state, 0.0, 2.0 * kPi);
    float r = sqrt(max(0.0, 1.0 - z * z));
    return float3(r * cos(angle), r * sin(angle), z);
}

static float3 inBall(thread uint &state) {
    float3 way = onBall(state);
    return way * pow(nextNumber(state), 1.0 / 3.0);
}

static float3 safeWay(float3 v, float3 fallback) {
    float length2 = dot(v, v);
    return length2 > 1e-12 ? v * rsqrt(length2) : fallback;
}

// A way within `halfAngle` of `direction`.
static float3 inCone(thread uint &state, float3 direction, float halfAngle) {
    float cosTheta = between(state, cos(halfAngle), 1.0);
    float sinTheta = sqrt(max(0.0, 1.0 - cosTheta * cosTheta));
    float phi = between(state, 0.0, 2.0 * kPi);
    float3 w = safeWay(direction, float3(0.0, 1.0, 0.0));
    float3 helper = abs(w.y) < 0.99 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
    float3 u = normalize(cross(helper, w));
    float3 v = cross(w, u);
    return u * (sinTheta * cos(phi)) + v * (sinTheta * sin(phi)) + w * cosTheta;
}

// ---------------------------------------------------------------- the air

// The scene's wind where a particle is: stronger and weaker in gusts that travel with it
// (the same as Particles.cpp's windAt).
static float3 windAt(float3 wind, float gustiness, float3 position, float time) {
    float speed = length(wind);
    if (speed < 1e-4 || gustiness <= 0.0) return wind;
    // Two waves of different length travelling downwind, so that gusts arrive in an irregular
    // rhythm and pass over neighbouring things one after the other.
    float3 direction = wind / speed;
    float along = dot(position, direction) - speed * time;
    float across = position.x * direction.z - position.z * direction.x;
    float gust = 0.6 * sin(along * 0.35 + across * 0.11) + 0.4 * sin(along * 0.83 - across * 0.27 + 1.7);
    return wind * max(0.0, 1.0 + gustiness * gust);
}

static float3 potentialAt(float3 q, float t) {
    return float3(sin(q.y * 1.7 + t * 1.3) + cos(q.z * 1.3 - t), sin(q.z * 1.9 - t * 0.9) + cos(q.x * 1.1 + t * 1.1),
                  sin(q.x * 1.5 + t) + cos(q.y * 1.2 - t * 1.2));
}

// How the air swirls: the curl of that field, which neither gathers nor spreads what it carries.
static float3 swirlAt(float3 p, float size, float time, int octaves) {
    float3 sum = float3(0.0);
    float amplitude = 0.5, scale = 1.0 / max(size, 0.01);
    float t = time * 0.35;
    for (int octave = 0; octave < clamp(octaves, 1, 3); octave++) {
        float3 q = p * scale + float3(float(octave) * 17.3, float(octave) * 9.1, float(octave) * 4.7);
        const float e = 0.15;
        float3 dx = (potentialAt(q + float3(e, 0.0, 0.0), t) - potentialAt(q - float3(e, 0.0, 0.0), t)) / (2.0 * e);
        float3 dy = (potentialAt(q + float3(0.0, e, 0.0), t) - potentialAt(q - float3(0.0, e, 0.0), t)) / (2.0 * e);
        float3 dz = (potentialAt(q + float3(0.0, 0.0, e), t) - potentialAt(q - float3(0.0, 0.0, e), t)) / (2.0 * e);
        sum += float3(dy.z - dz.y, dz.x - dx.z, dx.y - dy.x) * amplitude;
        amplitude *= 0.5;
        scale *= 2.1;
        t *= 1.4;
    }
    return sum;
}

// ---------------------------------------------------------------- what they meet

static float3 turnedBy(float4 q, float3 v) {        // a quaternion (xyz, w) applied to a way
    float3 u = q.xyz;
    return v + 2.0 * cross(u, cross(u, v) + q.w * v);
}

static float4 theOtherWay(float4 q) { return float4(-q.xyz, q.w); }

// Out of anything it went into: put back on the surface, its speed into it turned back (by
// `keep`), and along it slowed (by `lose`). True if it hit something.
static bool bounceOff(thread float3 &position, thread float3 &velocity, device const ParticleObstacle *obstacles,
                      uint count, float keep, float lose) {
    bool hit = false;
    for (uint i = 0; i < count; i++) {
        ParticleObstacle o = obstacles[i];
        float3 middle = o.middle.xyz;
        float3 local = turnedBy(theOtherWay(o.rotation), position - middle);
        float3 normal = float3(0.0), surface = local;
        bool inside = false;
        if (o.middle.w < 0.5) {
            float3 h = o.size.xyz;
            if (abs(local.x) < h.x && abs(local.y) < h.y && abs(local.z) < h.z) {
                inside = true;
                float3 gap = h - abs(local);                  // out by the nearest face
                if (gap.x <= gap.y && gap.x <= gap.z) {
                    normal = float3(local.x < 0.0 ? -1.0 : 1.0, 0.0, 0.0);
                    surface.x = h.x * normal.x;
                } else if (gap.y <= gap.z) {
                    normal = float3(0.0, local.y < 0.0 ? -1.0 : 1.0, 0.0);
                    surface.y = h.y * normal.y;
                } else {
                    normal = float3(0.0, 0.0, local.z < 0.0 ? -1.0 : 1.0);
                    surface.z = h.z * normal.z;
                }
            }
        } else {
            // A sphere, or a capsule: the nearest place of its line, and a sphere round that.
            float halfHeight = o.middle.w > 1.5 ? o.size.y : 0.0;
            float3 onAxis = float3(0.0, clamp(local.y, -halfHeight, halfHeight), 0.0);
            float3 away = local - onAxis;
            float distance = length(away);
            if (distance < o.size.x) {
                inside = true;
                normal = distance > 1e-5 ? away / distance : float3(0.0, 1.0, 0.0);
                surface = onAxis + normal * o.size.x;
            }
        }
        if (!inside) continue;
        hit = true;
        float3 worldNormal = turnedBy(o.rotation, normal);
        position = middle + turnedBy(o.rotation, surface) + worldNormal * 0.002;
        float into = dot(velocity, worldNormal);
        if (into < 0.0) {
            float3 along = velocity - worldNormal * into;
            velocity = along * (1.0 - saturate(lose)) - worldNormal * (into * keep);
        }
    }
    return hit;
}

// ---------------------------------------------------------------- born

// The slots nothing lives in, so that each newborn below takes one of its own. A slot freed by
// the step just run is in here: the dead make room for the living in the same frame.
kernel void particle_free_list(device const GpuParticle *particles [[buffer(0)]],
                               device uint *free [[buffer(1)]],
                               device atomic_uint *count [[buffer(2)]],
                               constant ParticleSimUniforms &sim [[buffer(3)]],
                               uint slot [[thread_position_in_grid]]) {
    if (slot >= uint(sim.steps.z)) return;
    if (particles[slot].velocity.w > 0.0) return;
    uint place = atomic_fetch_add_explicit(count, 1u, memory_order_relaxed);
    free[place] = slot;
}

kernel void particle_emit(device GpuParticle *particles [[buffer(0)]],
                          device float4 *trails [[buffer(1)]],
                          constant ParticleSimUniforms &sim [[buffer(2)]],
                          device const uint *free [[buffer(4)]],
                          device const uint *freeCount [[buffer(5)]],
                          uint born [[thread_position_in_grid]]) {
    if (born >= sim.emit.x) return;
    // One empty slot each, out of the list of them. When the emitter is full there are none
    // left, and the newborn past them are simply not born (as the processor's are not).
    if (born >= freeCount[0]) return;
    uint slot = free[born];
    uint trailPoints = uint(sim.trailShape.x);

    uint state = scramble(sim.emit.z ^ scramble(slot * 2654435761u + born * 40503u));
    const bool isLocal = sim.flags.x > 0.5;
    float3 axis = safeWay(sim.bornDirection.xyz, float3(0.0, 1.0, 0.0));
    float spread = sim.bornDirection.w;
    int shape = int(sim.bornShape.x + 0.5);
    bool fromShell = sim.bornShape.y > 0.5;
    float radius = sim.bornShape.z;

    // Where in its shape it starts, and the way it leaves (the same shapes as bornAt).
    float3 offset = float3(0.0), direction = axis;
    if (shape == 1) {               // a box
        float3 inBox = float3(between(state, -0.5, 0.5), between(state, -0.5, 0.5), between(state, -0.5, 0.5));
        if (fromShell) {
            float3 a = abs(inBox);              // onto the face it is nearest
            if (a.x >= a.y && a.x >= a.z) inBox.x = inBox.x < 0.0 ? -0.5 : 0.5;
            else if (a.y >= a.z) inBox.y = inBox.y < 0.0 ? -0.5 : 0.5;
            else inBox.z = inBox.z < 0.0 ? -0.5 : 0.5;
        }
        offset = inBox * sim.bornBox.xyz;
        direction = inCone(state, axis, spread);
    } else if (shape == 2 || shape == 5) {      // a ring across the way out, or a line across it
        float3 side = safeWay(cross(axis, abs(axis.y) < 0.9 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0)), float3(1.0, 0.0, 0.0));
        if (shape == 2) {
            float3 other = cross(axis, side);
            float angle = between(state, 0.0, 2.0 * kPi);
            offset = (side * cos(angle) + other * sin(angle)) * radius;
        } else {
            offset = side * (between(state, -0.5, 0.5) * sim.bornBox.x);
        }
        direction = inCone(state, axis, spread);
    } else if (shape == 3 || shape == 4) {      // a ball, or half of one: outward from its middle
        float3 unit = inBall(state);
        if (length(unit) < 1e-4) unit = axis * 0.01;
        if (shape == 4 && dot(unit, axis) < 0.0) unit -= axis * (2.0 * dot(unit, axis));
        offset = (fromShell ? safeWay(unit, axis) : unit) * radius;
        direction = spread > 0.0 ? inCone(state, safeWay(unit, axis), spread * 0.25) : safeWay(unit, axis);
    } else {                                    // a cone
        float3 unit = inBall(state);
        offset = (fromShell ? safeWay(unit, axis) : unit) * radius;
        direction = inCone(state, axis, spread);
    }

    float speed = between(state, sim.bornSpeed.x, sim.bornSpeed.y);
    // Spread along the way the emitter came this step, each as old as it would be had it been
    // born there: a moving emitter leaves a line, not a clump every frame.
    float along = sim.emit.x > 1u ? (float(born) + nextNumber(state)) / float(sim.emit.x) : 1.0;
    bool knowsWhereItWas = sim.bornFrom.w > 0.5;
    float early = (isLocal || !knowsWhereItWas) ? 0.0 : (1.0 - along) * sim.steps.x;

    GpuParticle particle;
    float3 position, velocity;
    if (isLocal) {
        position = offset;
        velocity = direction * speed;
    } else {
        float3 base = knowsWhereItWas ? sim.bornFrom.xyz + sim.bornMoved.xyz * along : sim.world[3].xyz;
        position = base + (sim.world * float4(offset, 0.0)).xyz;
        velocity = safeWay((sim.world * float4(direction, 0.0)).xyz, direction) * speed + sim.bornVelocity.xyz * sim.bornVelocity.w;
    }
    float life = between(state, sim.bornSpeed.z, sim.bornSpeed.w);
    position += velocity * early;
    particle.place = float4(position, early);
    particle.velocity = float4(velocity, max(life, 0.0001));
    float turn = sim.bornTurn.x > 0.5 ? between(state, 0.0, 2.0 * kPi) : 0.0;
    float spin = 0.0;
    if (sim.bornTurn.y != 0.0 || sim.bornTurn.z != 0.0) {
        spin = between(state, sim.bornTurn.y, sim.bornTurn.z) * (nextNumber(state) < 0.5 ? -1.0 : 1.0);
    }
    float size = sim.bornVary.x > 0.0 ? 1.0 + between(state, -1.0, 1.0) * saturate(sim.bornVary.x) : 1.0;
    float shade = sim.bornVary.y > 0.0 ? 1.0 + between(state, -1.0, 1.0) * saturate(sim.bornVary.y) : 1.0;
    particle.look = float4(turn, spin, size, shade);
    float frames = max(sim.bornShape.w, 1.0);
    particle.own = float4(sim.bornVary.z > 0.5 ? floor(between(state, 0.0, frames)) : 0.0, 0.0, 0.0, 0.0);
    particles[slot] = particle;
    // Its trail starts where it does: no streak out of nowhere on its first frame.
    for (uint k = 0; k < trailPoints; k++) trails[slot * trailPoints + k] = float4(position, 0.0);
}

// ---------------------------------------------------------------- a step of their lives

kernel void particle_simulate(device GpuParticle *particles [[buffer(0)]],
                              device float4 *trails [[buffer(1)]],
                              constant ParticleSimUniforms &sim [[buffer(2)]],
                              device const ParticleObstacle *obstacles [[buffer(3)]],
                              uint slot [[thread_position_in_grid]]) {
    if (slot >= uint(sim.steps.z)) return;
    GpuParticle particle = particles[slot];
    float life = particle.velocity.w;
    if (life <= 0.0) return;                         // an empty slot

    const float dt = sim.steps.x;
    const float time = sim.steps.y;
    const bool isLocal = sim.flags.x > 0.5;
    float age = particle.place.w + dt;
    if (age >= life) {
        particles[slot].velocity.w = 0.0;            // gone: the slot is free for a newborn
        return;
    }
    float t = age / life;
    float3 position = particle.place.xyz;
    float3 velocity = particle.velocity.xyz;

    velocity += sim.gravityAndDrag.xyz * dt;
    float buoyancy = sim.upAndBuoyancy.w;
    if (buoyancy != 0.0) velocity += sim.upAndBuoyancy.xyz * (buoyancy * (1.0 - t) * (1.0 - t) * dt);
    float3 worldPosition = isLocal ? (sim.world * float4(position, 1.0)).xyz : position;
    float influence = sim.windAndInfluence.w;
    if (influence > 0.0) {
        // The air drags a particle toward its own speed: light things (smoke) follow it almost
        // at once, heavy ones (embers) only lean.
        float3 air = windAt(sim.windAndInfluence.xyz, sim.axisAndGust.w, worldPosition, time);
        if (isLocal) air = turnedBy(sim.toLocal, air);          // the forces as the entity's own axes feel them
        velocity += (air - velocity) * min(influence * 2.5 * dt, 1.0);
    }
    if (sim.swirl.x > 0.0) {
        float3 swirl = swirlAt(worldPosition, sim.swirl.y, time * sim.swirl.z, int(sim.swirl.w + 0.5));
        if (isLocal) swirl = turnedBy(sim.toLocal, swirl);
        velocity += swirl * (sim.swirl.x * 4.0 * dt);
    }
    velocity *= 1.0 / (1.0 + sim.gravityAndDrag.w * dt);

    // What moves it without being a speed it keeps: the drift, outward, round the axis.
    float3 extra = sim.driftAndRadial.xyz;
    float3 fromMiddle = position - sim.middleAndOrbital.xyz;
    if (sim.driftAndRadial.w != 0.0) extra += safeWay(fromMiddle, float3(0.0, 1.0, 0.0)) * sim.driftAndRadial.w;
    if (sim.middleAndOrbital.w != 0.0) extra += cross(sim.axisAndGust.xyz, fromMiddle) * sim.middleAndOrbital.w;
    position += (velocity + extra) * dt;

    bool hit = false;
    if (sim.flags.z > 0.5 && !isLocal && uint(sim.steps.w) > 0u) {
        hit = bounceOff(position, velocity, obstacles, uint(sim.steps.w), sim.bounce.x, sim.bounce.y);
    }
    if (sim.flags.y > 0.5 && !isLocal && position.y < sim.bounce.z && velocity.y < 0.0) {
        // It lands: back up with a share of its speed, and slower along the floor.
        position.y = sim.bounce.z;
        float keep = 1.0 - saturate(sim.bounce.y);
        velocity = float3(velocity.x * keep, -velocity.y * sim.bounce.x, velocity.z * keep);
        hit = true;
    }
    if (hit && (sim.flags.w > 0.5 || sim.bounce.w > 0.0)) {
        age += sim.flags.w > 0.5 ? life : life * sim.bounce.w;
        if (age >= life) {
            particles[slot].velocity.w = 0.0;
            return;
        }
    }

    // Its trail: the places it has been, newest first, a new one every so often. Between them
    // the newest is moved along with the particle, so the ribbon follows it without a gap.
    uint trailPoints = uint(sim.trailShape.x);
    if (trailPoints > 1u) {
        float every = max(sim.trailShape.y, 0.0001) / float(trailPoints - 1u);
        float since = particle.own.y + dt;
        device float4 *trail = trails + slot * trailPoints;
        for (uint k = 0; k < trailPoints; k++) trail[k].w += dt;          // every place it kept is older
        if (since >= every) {
            for (uint k = trailPoints - 1u; k > 0u; k--) trail[k] = trail[k - 1u];
            since -= every;
        }
        // The newest is where it is now, so that the ribbon's head follows it with no gap.
        trail[0] = float4(isLocal ? (sim.world * float4(position, 1.0)).xyz : position, 0.0);
        particle.own.y = since;
    }

    particle.place = float4(position, age);
    particle.velocity = float4(velocity, life);
    particle.look.x += particle.look.y * dt;
    particles[slot] = particle;
}

// ---------------------------------------------------------------- the ones to draw

// Which slots hold a living particle, in the list the drawing reads, and how many: the draw's
// own arguments, so that the processor never has to be told (and never has to wait to ask).
kernel void particle_gather(device const GpuParticle *particles [[buffer(0)]],
                            device uint *living [[buffer(1)]],
                            device atomic_uint *count [[buffer(2)]],
                            constant ParticleSimUniforms &sim [[buffer(3)]],
                            uint slot [[thread_position_in_grid]]) {
    if (slot >= uint(sim.steps.z)) return;
    if (particles[slot].velocity.w <= 0.0) return;
    uint place = atomic_fetch_add_explicit(count, 1u, memory_order_relaxed);
    living[place] = slot;
}

// The arguments of the two draws, from that count: four vertices a particle for the squares,
// two for each place of a trail. One thread. (The four numbers are what Metal reads out of an
// indirect buffer: how many vertices, how many instances, where the vertices start, the first
// instance -- MTLDrawPrimitivesArguments, written here as plain numbers so that this file needs
// nothing of the command buffer headers.)
kernel void particle_draw_arguments(device const uint *count [[buffer(0)]],
                                    device uint4 *quads [[buffer(1)]],
                                    device uint4 *ribbons [[buffer(2)]],
                                    constant ParticleSimUniforms &sim [[buffer(3)]]) {
    uint living = min(count[0], uint(sim.steps.z));
    uint trailPoints = uint(sim.trailShape.x);
    quads[0] = uint4(4u, living, 0u, 0u);
    ribbons[0] = trailPoints > 1u ? uint4(trailPoints * 2u, living, 0u, 0u) : uint4(0u, 0u, 0u, 0u);
}

// Nothing is in the list yet: before the free slots are gathered, and before the living are.
kernel void particle_begin(device uint *count [[buffer(0)]]) { count[0] = 0u; }
