// FrameDebugger.hpp
// One frame kept pass by pass: what each pass drew, what it cost the GPU, and the picture it
// left behind. Window > Frame Debugger asks for a frame; the next one is kept, and then shown
// as long as it is wanted. Nothing is recorded, and nothing costs anything, until it is asked for.
//
// Every render pass of the engine is made through Renderer::encoderFor, which is where the
// passes are noticed. A pass's result cannot be copied while it is still being drawn, so each
// is copied when the next one begins (and the last when the frame ends): a full-screen pass of
// its own that turns whatever the pass drew into -- bright colors, a depth map, one channel, a
// slice of an array -- into a small picture the editor can show (Shaders/Debug.metal).
//
// Some passes leave nothing to show: a compute pass has no picture; a target the GPU keeps only
// inside its own pass (memoryless: the multisampled color, the scene's depth) cannot be read
// afterwards; and what goes to the screen is only ever drawn into, never read. Those are listed
// with what they did and why there is no picture of them.
#pragma once

#include <Metal/Metal.hpp>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace molten {

struct RenderStats;

class FrameDebugger {
public:
    static constexpr int kWidest = 512;      // a kept picture is at most this wide
    static constexpr int kMostPasses = 64;   // a frame with more is cut off there (each kept picture is memory)

    /// What the picture of a pass has to be made out of.
    enum class Kind { None, Color, Grey, Normal, Depth, DepthArray };

    struct Pass {
        std::string name;
        std::string target;                  // "1920 x 1080 RGBA16Float", or why there is no picture
        Kind kind = Kind::None;
        int drawCalls = 0;                   // every kind of draw this pass made, together
        int instances = 0, triangles = 0;
        float milliseconds = 0;              // what it cost the GPU, from the GpuTimer, by name
        NS::SharedPtr<MTL::Texture> picture;  // BGRA8, at most kWidest across; none for a pass with nothing to show
        int slice = 0;                       // which slice of an array it drew into
    };

    /// Keeps the next frame. The one kept before is let go when it begins.
    void captureNextFrame() { wanted_ = true; }
    bool isCapturing() const { return capturing_; }
    bool hasFrame() const { return !passes_.empty(); }
    const std::vector<Pass>& passes() const { return passes_; }
    /// Lets the kept frame go (its pictures with it).
    void forget();

    /// How a pass's result is turned into its picture: set once by the renderer, which is the
    /// only place that can draw. Not called for a pass with nothing to show.
    std::function<void(MTL::CommandBuffer*, const Pass&, MTL::Texture* from)> copyPicture;

    // ---- the renderer's side

    /// The start of a frame. True if this one is being kept.
    bool beginFrame(MTL::Device* device);
    /// A render pass about to be drawn: what it draws into says what its picture will be made of.
    /// `now` is the renderer's running count of what it has drawn, for this pass's share of it.
    void beginPass(MTL::CommandBuffer* commandBuffer, const char* name, MTL::RenderPassDescriptor* descriptor, const RenderStats& now);
    /// A pass that draws nothing (skinning, the particles' kernels, a structure refitted): listed,
    /// with no picture.
    void notePass(MTL::CommandBuffer* commandBuffer, const char* name, const RenderStats& now);
    /// The end of the frame: the last pass's picture is taken, and the frame is closed.
    void endFrame(MTL::CommandBuffer* commandBuffer, const RenderStats& now);
    /// What the GPU timed, by pass name, once the frame has been read back.
    void addTimes(const std::vector<std::pair<std::string, float>>& times);

    /// What a texture of this format has to be shown as.
    static Kind kindOf(MTL::PixelFormat format, MTL::TextureType type);
    /// Its format as a word, for the panel.
    static const char* formatName(MTL::PixelFormat format);

private:
    /// Closes the pass begun last: its picture is copied and its share of the drawing worked out.
    void closeLast(MTL::CommandBuffer* commandBuffer, const RenderStats& now);

    bool wanted_ = false, capturing_ = false;
    std::vector<Pass> passes_;
    MTL::Device* device_ = nullptr;
    MTL::Texture* pending_ = nullptr;        // what the pass begun last drew into, to copy when it ends
    int beforeDraws_ = 0, beforeInstances_ = 0, beforeTriangles_ = 0;   // what had been drawn when it began
};

}  // namespace molten
