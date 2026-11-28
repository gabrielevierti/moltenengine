// The frame debugger: one frame of the renderer kept pass by pass. Capture a Frame keeps the
// next one; the list is then every pass in the order the GPU ran it, with what it drew and what
// it cost, and the picture of the chosen one -- what the renderer had on hand at that moment.
// It is where to look when something is drawn wrong rather than slowly: the pass where the
// picture first goes wrong is the one at fault.
#include "Editor.hpp"
#include "Panels/Widgets.hpp"

#include "Rendering/FrameDebugger.hpp"

#include <algorithm>
#include <cstdio>

namespace molten::editor {

namespace {

const char* kindName(FrameDebugger::Kind kind) {
    switch (kind) {
        case FrameDebugger::Kind::Color: return "colors";
        case FrameDebugger::Kind::Grey: return "one channel";
        case FrameDebugger::Kind::Normal: return "normals";
        case FrameDebugger::Kind::Depth: return "how far";
        case FrameDebugger::Kind::DepthArray: return "how far, a slice";
        case FrameDebugger::Kind::None: break;
    }
    return "nothing";
}

class FrameDebuggerPanel final : public Panel {
public:
    FrameDebuggerPanel() {
        title = "Frame Debugger";
        isOpen = false;                 // Window > Frame Debugger
        firstBeside = "Profiler";
    }

    ImVec2 firstSize() const override { return ImVec2(760, 560); }

    void draw(EditorContext& editor) override {
        FrameDebugger& frames = editor.engine.renderer().frames;
        const std::vector<FrameDebugger::Pass>& passes = frames.passes();

        if (ImGui::Button(frames.hasFrame() ? "Capture Another Frame" : "Capture a Frame")) frames.captureNextFrame();
        ui::tooltip("Keeps every pass of the next frame drawn, with the picture each left behind. Nothing is recorded until this is pressed.");
        if (frames.hasFrame()) {
            ImGui::SameLine();
            if (ImGui::Button("Let It Go")) {
                frames.forget();
                selected_ = 0;
            }
            ui::tooltip("Frees the pictures of the kept frame");
        }
        if (passes.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("No frame kept. Capture a Frame keeps the next one: every pass of the renderer in the order it runs, "
                               "what each drew, what it cost the graphics chip, and the picture it left behind.");
            ImGui::PopStyleColor();
            return;
        }
        selected_ = std::clamp(selected_, 0, int(passes.size()) - 1);

        float total = 0;
        int draws = 0;
        for (const FrameDebugger::Pass& pass : passes) {
            total += pass.milliseconds;
            draws += pass.drawCalls;
        }
        char heading[128];
        std::snprintf(heading, sizeof(heading), "%d passes, %d draws, %.2f ms on the GPU", int(passes.size()), draws, double(total));
        ImGui::SeparatorText(heading);
        ui::tooltip("The times are the graphics chip's own, averaged over the last frames: a pass that is slow here is slow every frame.");

        // The passes on the left, the picture of the chosen one on the right.
        const float listWidth = std::min(330.0f, ImGui::GetContentRegionAvail().x * 0.5f);
        if (ImGui::BeginChild("##passes", ImVec2(listWidth, 0), ImGuiChildFlags_Borders)) {
            for (int i = 0; i < int(passes.size()); i++) {
                const FrameDebugger::Pass& pass = passes[i];
                ImGui::PushID(i);
                char row[160];
                std::snprintf(row, sizeof(row), "%2d  %s", i + 1, pass.name.c_str());
                if (ImGui::Selectable(row, i == selected_)) selected_ = i;
                // Under the name, in grey: what it drew and what it took.
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                char what[96] = "", took[32] = "";
                if (pass.drawCalls > 0 && pass.triangles > 0) {
                    std::snprintf(what, sizeof(what), "%d draws, %.1fk triangles", pass.drawCalls, double(pass.triangles) / 1000.0);
                } else if (pass.drawCalls > 0) {
                    std::snprintf(what, sizeof(what), "%s", pass.drawCalls == 1 ? "1 draw" : "");
                    if (pass.drawCalls != 1) std::snprintf(what, sizeof(what), "%d draws", pass.drawCalls);
                }
                // The GPU's counters time the passes it draws; a pass of its kernels has no time here.
                if (pass.milliseconds > 0) std::snprintf(took, sizeof(took), "%.2f ms", double(pass.milliseconds));
                char under[160];
                std::snprintf(under, sizeof(under), "      %s%s%s", what, what[0] && took[0] ? ", " : "", took);
                ImGui::TextUnformatted(under[6] ? under : "");
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        ImGui::SameLine();
        if (ImGui::BeginChild("##picture", ImVec2(0, 0), ImGuiChildFlags_Borders)) {
            const FrameDebugger::Pass& pass = passes[size_t(selected_)];
            ImGui::TextUnformatted(pass.name.c_str());
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("Drew into %s%s%s", pass.target.c_str(), pass.kind == FrameDebugger::Kind::None ? "" : ", shown as ",
                               pass.kind == FrameDebugger::Kind::None ? "" : kindName(pass.kind));
            ImGui::PopStyleColor();
            ImGui::Spacing();
            if (MTL::Texture* picture = pass.picture.get()) {
                // As wide as there is room for, in the picture's own shape.
                const float width = ImGui::GetContentRegionAvail().x;
                const float height = width * float(picture->height()) / float(std::max<NS::UInteger>(picture->width(), 1));
                ImVec2 at = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddImage(ImTextureID(reinterpret_cast<uintptr_t>(picture)), at,
                                                     ImVec2(at.x + width, at.y + height));
                ImGui::Dummy(ImVec2(width, height));
                if (pass.kind == FrameDebugger::Kind::Depth || pass.kind == FrameDebugger::Kind::DepthArray) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    ImGui::TextWrapped("What is near is bright, what is far dark.");
                    ImGui::PopStyleColor();
                }
            } else {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("This pass left no picture to show.");
                ImGui::PopStyleColor();
            }
        }
        ImGui::EndChild();
    }

private:
    int selected_ = 0;
};

}  // namespace

void registerFrameDebuggerPanel(EditorContext& editor) {
    editor.registry.addPanel(nullptr, std::make_unique<FrameDebuggerPanel>());
}

}  // namespace molten::editor
