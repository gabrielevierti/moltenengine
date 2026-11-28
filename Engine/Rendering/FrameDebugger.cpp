#include "Rendering/FrameDebugger.hpp"

#include "Rendering/Renderer.hpp"

#include <algorithm>
#include <cstdio>

namespace molten {

namespace {

/// Everything the renderer counts as drawing, in one number: a pass does one kind of it.
int drawsIn(const RenderStats& stats) {
    return stats.drawCalls + stats.shadowDraws + stats.depthDraws + stats.passes + stats.overlayDraws;
}

}  // namespace

FrameDebugger::Kind FrameDebugger::kindOf(MTL::PixelFormat format, MTL::TextureType type) {
    const bool isArray = type == MTL::TextureType2DArray;
    switch (format) {
        case MTL::PixelFormatDepth32Float:
        case MTL::PixelFormatDepth16Unorm:
        case MTL::PixelFormatDepth32Float_Stencil8:
            return isArray ? Kind::DepthArray : Kind::Depth;
        case MTL::PixelFormatR8Unorm:
        case MTL::PixelFormatR16Float:
        case MTL::PixelFormatR32Float:
            return Kind::Grey;
        case MTL::PixelFormatRGBA8Unorm:
            // The only one of these the engine draws is the prepass's normals, in the view's axes.
            return Kind::Normal;
        default:
            return Kind::Color;
    }
}

const char* FrameDebugger::formatName(MTL::PixelFormat format) {
    switch (format) {
        case MTL::PixelFormatRGBA16Float: return "RGBA16Float";
        case MTL::PixelFormatRGBA8Unorm: return "RGBA8";
        case MTL::PixelFormatBGRA8Unorm: return "BGRA8";
        case MTL::PixelFormatBGRA8Unorm_sRGB: return "BGRA8 sRGB";
        case MTL::PixelFormatR8Unorm: return "R8";
        case MTL::PixelFormatR16Float: return "R16Float";
        case MTL::PixelFormatR32Float: return "R32Float";
        case MTL::PixelFormatDepth32Float: return "Depth32Float";
        case MTL::PixelFormatDepth16Unorm: return "Depth16";
        default: return "another format";
    }
}

void FrameDebugger::forget() {
    passes_.clear();
    pending_ = nullptr;
    capturing_ = false;
}

bool FrameDebugger::beginFrame(MTL::Device* device) {
    device_ = device;
    pending_ = nullptr;
    if (!wanted_) {
        capturing_ = false;
        return false;
    }
    // The frame kept before is let go only now, so that the panel had it to show until here.
    wanted_ = false;
    capturing_ = true;
    passes_.clear();
    return true;
}

void FrameDebugger::closeLast(MTL::CommandBuffer* commandBuffer, const RenderStats& now) {
    if (passes_.empty()) return;
    Pass& pass = passes_.back();
    pass.drawCalls = std::max(drawsIn(now) - beforeDraws_, 0);
    pass.instances = std::max(now.instances - beforeInstances_, 0);
    pass.triangles = std::max(now.triangles - beforeTriangles_, 0);
    if (pending_ && pass.picture && copyPicture) copyPicture(commandBuffer, pass, pending_);
    pending_ = nullptr;
}

void FrameDebugger::beginPass(MTL::CommandBuffer* commandBuffer, const char* name, MTL::RenderPassDescriptor* descriptor,
                              const RenderStats& now) {
    if (!capturing_) return;
    closeLast(commandBuffer, now);
    if (int(passes_.size()) >= kMostPasses || !device_ || !descriptor) return;

    // What it draws into, and what of that can be read once the pass is over: a color attachment
    // if it has one (the plain texture of a multisampled pair, which is what the pass leaves),
    // otherwise its depth.
    MTL::Texture* texture = nullptr;
    int slice = 0;
    if (MTL::RenderPassColorAttachmentDescriptor* color = descriptor->colorAttachments()->object(0)) {
        texture = color->resolveTexture() ? color->resolveTexture() : color->texture();
        slice = int(color->resolveTexture() ? color->resolveSlice() : color->slice());
    }
    if (!texture) {
        if (MTL::RenderPassDepthAttachmentDescriptor* depth = descriptor->depthAttachment()) {
            texture = depth->texture();
            slice = int(depth->slice());
        }
    }

    Pass pass;
    pass.name = name ? name : "a pass";
    pass.slice = slice;
    char text[96] = "";
    if (!texture) {
        pass.target = "nothing kept";
    } else if (texture->storageMode() == MTL::StorageModeMemoryless) {
        // The GPU holds it inside the pass only and never writes it out: there is nothing to read.
        std::snprintf(text, sizeof(text), "%d x %d %s, kept only inside the pass", int(texture->width()), int(texture->height()),
                      formatName(texture->pixelFormat()));
        pass.target = text;
    } else if ((texture->usage() & MTL::TextureUsageShaderRead) == 0) {
        // What goes to the screen is only ever drawn into, never read back (the layer's
        // framebufferOnly): there is no way to make a picture of it. It is on the screen anyway.
        std::snprintf(text, sizeof(text), "%d x %d %s, the screen's own", int(texture->width()), int(texture->height()),
                      formatName(texture->pixelFormat()));
        pass.target = text;
    } else if (texture->textureType() != MTL::TextureType2D && texture->textureType() != MTL::TextureType2DArray) {
        std::snprintf(text, sizeof(text), "%d x %d %s, not a flat picture", int(texture->width()), int(texture->height()),
                      formatName(texture->pixelFormat()));
        pass.target = text;                  // the sky's cube, and anything else that is not flat
    } else {
        std::snprintf(text, sizeof(text), "%d x %d %s", int(texture->width()), int(texture->height()), formatName(texture->pixelFormat()));
        pass.target = text;
        pass.kind = kindOf(texture->pixelFormat(), texture->textureType());
        // Its picture: the same shape, no wider than kWidest.
        const int width = std::max(1, std::min(int(texture->width()), kWidest));
        const int height = std::max(1, int(double(texture->height()) * double(width) / double(std::max<NS::UInteger>(texture->width(), 1))));
        auto wanted = NS::TransferPtr(MTL::TextureDescriptor::texture2DDescriptor(MTL::PixelFormatBGRA8Unorm, NS::UInteger(width),
                                                                                 NS::UInteger(height), false));
        wanted->setUsage(MTL::TextureUsageShaderRead | MTL::TextureUsageRenderTarget);
        wanted->setStorageMode(MTL::StorageModePrivate);
        pass.picture = NS::TransferPtr(device_->newTexture(wanted.get()));
        if (pass.picture) pass.picture->setLabel(NS::String::string(pass.name.c_str(), NS::UTF8StringEncoding));
        pending_ = pass.picture ? texture : nullptr;
    }
    beforeDraws_ = drawsIn(now);
    beforeInstances_ = now.instances;
    beforeTriangles_ = now.triangles;
    passes_.push_back(std::move(pass));
}

void FrameDebugger::notePass(MTL::CommandBuffer* commandBuffer, const char* name, const RenderStats& now) {
    if (!capturing_) return;
    closeLast(commandBuffer, now);
    if (int(passes_.size()) >= kMostPasses) return;
    Pass pass;
    pass.name = name ? name : "a pass";
    pass.target = "the GPU worked, and drew nothing";
    beforeDraws_ = drawsIn(now);
    beforeInstances_ = now.instances;
    beforeTriangles_ = now.triangles;
    passes_.push_back(std::move(pass));
}

void FrameDebugger::endFrame(MTL::CommandBuffer* commandBuffer, const RenderStats& now) {
    if (!capturing_) return;
    closeLast(commandBuffer, now);
    capturing_ = false;
}

void FrameDebugger::addTimes(const std::vector<std::pair<std::string, float>>& times) {
    // The GpuTimer has one entry per pass, in the order they ran, with the same names: the
    // passes that share a name (a view of the editor drawn twice) are matched in that order.
    size_t from = 0;
    for (Pass& pass : passes_) {
        for (size_t i = from; i < times.size(); i++) {
            if (times[i].first != pass.name) continue;
            pass.milliseconds = times[i].second;
            from = i + 1;
            break;
        }
    }
}

}  // namespace molten
