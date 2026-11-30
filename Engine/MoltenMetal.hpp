// MoltenMetal.hpp
// Everything a game needs, in one include.
#pragma once

#include "Assets/Assets.hpp"
#include "Assets/Font.hpp"
#include "Assets/MeshData.hpp"
#include "Audio/Audio.hpp"
#include "Audio/AudioClip.hpp"
#include "Audio/Mixer.hpp"
#include "Core/Engine.hpp"
#include "Core/Game.hpp"
#include "Game/Component.hpp"
#include "Game/GameModule.hpp"
#include "Kit/Character.hpp"
#include "Kit/Effects.hpp"
#include "Kit/Navigation.hpp"
#include "Kit/Spline.hpp"
#include "Kit/Layout.hpp"
#include "Kit/Terrain.hpp"
#include "Kit/Foliage.hpp"
#include "Kit/WhenThen.hpp"
#include "Kit/Saveable.hpp"
#include "Kit/Sound.hpp"
#include "Kit/Ragdoll.hpp"
#include "Kit/Rope.hpp"
#include "Kit/LightProbeVolume.hpp"
#include "Animation/Timeline.hpp"
#include "Kit/Kit.hpp"
#include "Kit/Vehicles.hpp"
#include "Core/Log.hpp"
#include "Core/Time.hpp"
#include "Input/Input.hpp"
#include "Math/Math.hpp"
#include "Physics/Physics.hpp"
#include "Rendering/Canvas.hpp"
#include "Rendering/DebugDraw.hpp"
#include "Rendering/Material.hpp"
#include "Rendering/Particles.hpp"
#include "Rendering/Renderer.hpp"
#include "Scene/Components.hpp"
#include "Scene/Scene.hpp"
#include "Scene/SceneFile.hpp"
#include "Script/Convert.hpp"
#include "Script/Graph.hpp"
#include "Script/Runtime.hpp"
#include "UI/Gui.hpp"
#include "UI/Splash.hpp"

namespace molten {

/// How big the engine's parts are, as these headers describe them. The editor builds a project's
/// scripts with this number as it stands in the editor itself (-DMOLTEN_HOST_STAMP, see
/// Editor/GameBuild.cpp), so a script built against headers that have moved since the editor was
/// built does not compile. That is one line in the build log, instead of a dylib that reads and
/// writes the engine's own fields at the wrong offsets and brings the editor down later, somewhere
/// else, with nothing to say where it came from.
inline constexpr unsigned long long headerStamp() {
    return 1ull * sizeof(Engine) + 3ull * sizeof(Scene) + 5ull * sizeof(Transform)
         + 7ull * sizeof(RigidBody) + 11ull * sizeof(GameQuality) + 13ull * sizeof(Renderer)
         + 17ull * sizeof(Physics) + 19ull * sizeof(ParticleEmitter) + 23ull * sizeof(kit::Wheel)
         + 29ull * sizeof(kit::VehicleBody);
}

}  // namespace molten

#ifdef MOLTEN_HOST_STAMP
static_assert(molten::headerStamp() == MOLTEN_HOST_STAMP,
              "These engine headers are not the engine the editor is running. Build the engine again "
              "(cmake --build build) and open the project once more: a script built here would read and "
              "write the engine's own fields at the wrong places.");
#endif
