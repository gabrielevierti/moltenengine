// Jobs.hpp
// Work shared among the cores, in one place.
//
// Before this, every part of the engine that wanted more than one core made its own threads:
// the physics did it on every step (seven threads a step, more than once a frame, to save work
// often smaller than the making of them), and the light probe baking and the scene preloading
// each did it their own way. This is the one pool they all use: made once, as many threads as
// the machine has cores but one, and the thread that asks works too.
//
//   jobs::forEach(count, grain, [&](size_t from, size_t to) { for (size_t i = from; i < to; i++) ... });
//
// It returns when every piece is done. With fewer than `grain` things to do, or with one core,
// or when called from inside a job, it simply runs the work where it stands: a pool is only ever
// worth it above a size, and that size is the caller's to say.
//
// What it is not: a queue of things to do later. Everything here is finished before forEach
// returns, which is what a frame needs, and the pool holds one run at a time -- a second caller
// does its own work where it stands rather than wait for somebody else's.
//
// So this is for the work of a frame. Long work that must not hold a frame up keeps a thread of
// its own, as it had: reading a scene ahead (Scene/SceneAhead), baking the light probes
// (Rendering/LightProbes), making the clouds' noise at startup. Those run for seconds and would
// hold the pool for seconds; a thread each, once, is the right shape for them.
#pragma once

#include <cstddef>
#include <functional>

namespace molten::jobs {

/// A piece of the work: the things from `from` up to but not including `to`.
using Work = std::function<void(size_t from, size_t to)>;

/// Runs `work` over [0, count), split among the cores, and returns when all of it is done.
/// `grain` is the fewest things worth giving a core of its own; 0 means split as wide as it goes.
/// Pieces never overlap, so each may write to its own stretch of an array without a lock.
void forEach(size_t count, size_t grain, const Work& work);

/// How many pieces can run at once (the pool's threads and the one that asks). 1: everything
/// runs where it stands, and `forEach` is a plain loop.
int width();

/// Threads doing a job right now, over the whole pool: for the statistics, and for the tests.
int busy();

/// Stops the pool's threads for good: after it, every forEach runs where it stands. For an
/// orderly exit and for the tests; nothing else needs it.
void shutDown();

}  // namespace molten::jobs
