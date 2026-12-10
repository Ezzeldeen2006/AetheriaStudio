#include "editor/InspectorUI.hpp"

#include "core/Log.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <ImGuizmo.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <initializer_list>
#include <glm/gtc/type_ptr.hpp>

namespace primordia::editor {

bool InspectorUI::Initialize(GLFWwindow* window) {
    if (initialized_ || !window) return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // Prevent dragging inside the 3D viewport content from moving the window/tab instead of ImGuizmo!
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.IniFilename = nullptr;

    // Load crisp TrueType Windows system fonts:
    //   - Constantia / Palatino / Georgia bold for carved primordial serif headers
    //   - Bahnschrift / Segoe UI for clean high-contrast tactical HUD body text
    //   - Consolas for monospace Inspector telemetry
    auto tryLoadFirst = [&](std::initializer_list<const char*> paths, float px) -> ImFont* {
        std::error_code ec;
        for (const char* path : paths) {
            if (std::filesystem::exists(path, ec)) {
                if (ImFont* f = io.Fonts->AddFontFromFileTTF(path, px)) return f;
            }
        }
        return nullptr;
    };
    fonts_.body = tryLoadFirst({"C:\\Windows\\Fonts\\bahnschrift.ttf", "C:\\Windows\\Fonts\\segoeui.ttf"}, 16.0f);
    if (!fonts_.body) fonts_.body = io.Fonts->AddFontDefault();
    fonts_.small = tryLoadFirst({"C:\\Windows\\Fonts\\bahnschrift.ttf", "C:\\Windows\\Fonts\\segoeui.ttf"}, 13.5f);
    if (!fonts_.small) fonts_.small = fonts_.body;
    fonts_.heading = tryLoadFirst({"C:\\Windows\\Fonts\\constanb.ttf", "C:\\Windows\\Fonts\\palab.ttf", "C:\\Windows\\Fonts\\georgiab.ttf", "C:\\Windows\\Fonts\\segoeuib.ttf"}, 21.0f);
    if (!fonts_.heading) fonts_.heading = fonts_.body;
    fonts_.title = tryLoadFirst({"C:\\Windows\\Fonts\\constanb.ttf", "C:\\Windows\\Fonts\\palab.ttf", "C:\\Windows\\Fonts\\georgiab.ttf", "C:\\Windows\\Fonts\\segoeuib.ttf"}, 48.0f);
    if (!fonts_.title) fonts_.title = fonts_.heading;
    fonts_.subtitle = tryLoadFirst({"C:\\Windows\\Fonts\\constanb.ttf", "C:\\Windows\\Fonts\\palab.ttf", "C:\\Windows\\Fonts\\georgiab.ttf", "C:\\Windows\\Fonts\\segoeui.ttf"}, 17.0f);
    if (!fonts_.subtitle) fonts_.subtitle = fonts_.body;
    fonts_.mono = tryLoadFirst({"C:\\Windows\\Fonts\\consola.ttf"}, 14.5f);
    if (!fonts_.mono) fonts_.mono = fonts_.body;
    io.FontDefault = fonts_.body;

    ApplyTheme();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 460");

    initialized_ = true;
    return true;
}

void InspectorUI::Shutdown() {
    if (!initialized_) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
}

void InspectorUI::ApplyTheme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 5.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 4.0f;
    style.WindowBorderSize = 1.0f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg]         = ImVec4(0.08f, 0.09f, 0.11f, 0.96f);
    c[ImGuiCol_TitleBg]          = ImVec4(0.06f, 0.07f, 0.09f, 1.00f);
    c[ImGuiCol_TitleBgActive]    = ImVec4(0.14f, 0.16f, 0.21f, 1.00f);
    c[ImGuiCol_Header]           = ImVec4(0.18f, 0.22f, 0.28f, 0.85f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.82f, 0.42f, 0.14f, 0.80f);
    c[ImGuiCol_HeaderActive]     = ImVec4(0.92f, 0.48f, 0.16f, 1.00f);
    c[ImGuiCol_Button]           = ImVec4(0.18f, 0.21f, 0.27f, 1.00f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.84f, 0.43f, 0.15f, 0.90f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.95f, 0.50f, 0.18f, 1.00f);
    c[ImGuiCol_SliderGrab]       = ImVec4(0.88f, 0.46f, 0.16f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.00f, 0.58f, 0.24f, 1.00f);
    c[ImGuiCol_CheckMark]        = ImVec4(0.95f, 0.55f, 0.20f, 1.00f);
    c[ImGuiCol_TabSelected]      = ImVec4(0.24f, 0.28f, 0.36f, 1.00f);
}

void InspectorUI::BeginFrame() {
    if (!initialized_) return;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();
}

InspectorActions InspectorUI::Draw(
    render::SceneRenderer& renderer,
    Camera& camera,
    RenderConfig& config,
    TimeStep& /*timeStep*/,
    const rhi::GLContext& glContext,
    const rhi::GpuProfiler& profiler,
    const rhi::ShaderManager& shaders,
    uint64_t currentSeed) {
    InspectorActions actions;
    if (!initialized_) return actions;

    if (lastSyncedSeed_ != currentSeed) {
        seedInput_ = static_cast<int>(currentSeed);
        lastSyncedSeed_ = currentSeed;
    }

    // When Tab Inspector is closed, GameHUD renders the player-facing Main Menu & In-Game HUD
    if (!config.inspectorOpen) {
        return actions;
    }

    // Tab-key Blender-grade Live Scene, Fluid Sim, & Render-Pass Inspector
    ImGuiViewport* mainVp = ImGui::GetMainViewport();
    ImGui::DockSpaceOverViewport(0, mainVp, ImGuiDockNodeFlags_None);

    // Re-anchor panels cleanly whenever the user resizes or maximizes the window!
    bool relayout = (std::abs(mainVp->WorkSize.x - lastLayoutW_) > 2.0f)
                 || (std::abs(mainVp->WorkSize.y - lastLayoutH_) > 2.0f);
    lastLayoutW_ = mainVp->WorkSize.x;
    lastLayoutH_ = mainVp->WorkSize.y;
    ImGuiCond layoutCond = relayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;

    const float leftW  = std::min(286.0f, mainVp->WorkSize.x * 0.24f);
    const float rightW = std::min(340.0f, mainVp->WorkSize.x * 0.27f);
    const float botH   = std::min(176.0f, mainVp->WorkSize.y * 0.25f);
    const float pad    = 8.0f;
    const float midX   = mainVp->WorkPos.x + leftW + pad * 2.0f;
    const float midW   = std::max(mainVp->WorkSize.x - leftW - rightW - pad * 4.0f, 240.0f);

    // Gizmo mode hotkeys when not typing into a text box (strictly inside Inspector mode)
    if (!ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_1)) config.debugView = DebugViewMode::FinalLit;
        if (ImGui::IsKeyPressed(ImGuiKey_Q)) gizmoOperation_ = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_E)) gizmoOperation_ = 1;
        if (ImGui::IsKeyPressed(ImGuiKey_R)) gizmoOperation_ = 2;
    }

    // 1. Docked 3D Viewport with locked window-move (prevents tab dragging during ImGuizmo axis drags!)
    ImGui::SetNextWindowPos(ImVec2(midX, mainVp->WorkPos.y + pad), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(midW, std::max(mainVp->WorkSize.y - botH - pad * 3.0f, 280.0f)), layoutCond);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGuiWindowFlags vpFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    if (gizmoLockWindowMove_) {
        vpFlags |= ImGuiWindowFlags_NoMove;
    }
    if (ImGui::Begin("3D Viewport (Tab to Exit)", nullptr, vpFlags)) {
        ImVec2 avail = ImGui::GetContentRegionAvail();
        int vpW = std::max(static_cast<int>(avail.x), 64);
        int vpH = std::max(static_cast<int>(avail.y), 64);
        actions.desiredViewportWidth = vpW;
        actions.desiredViewportHeight = vpH;

        ImVec2 imgMin = ImGui::GetCursorScreenPos();
        ImGui::Image(
            reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(renderer.LdrTextureId())),
            ImVec2(static_cast<float>(vpW), static_cast<float>(vpH)),
            ImVec2(0.0f, 1.0f),
            ImVec2(1.0f, 0.0f));

        actions.viewportHovered = ImGui::IsItemHovered();

        // ImGuizmo on selected editable entity (strictly using forward-Z GetStandardProj!)
        bool overOrUsingGizmo = false;
        render::SceneEntity* selected = renderer.FindEntityById(selectedEntityId_);
        if (selected && selected->editable && config.debugView <= DebugViewMode::QuadView) {
            ImGuizmo::Enable(true);
            ImGuizmo::SetOrthographic(false);
            ImGuizmo::SetDrawlist();
            ImGuizmo::SetRect(imgMin.x, imgMin.y, static_cast<float>(vpW), static_cast<float>(vpH));

            glm::mat4 view = camera.GetView();
            glm::mat4 stdProj = camera.GetStandardProj();
            glm::mat4 model = selected->transform;

            ImGuizmo::OPERATION op = ImGuizmo::TRANSLATE;
            if (gizmoOperation_ == 1) op = ImGuizmo::ROTATE;
            else if (gizmoOperation_ == 2) op = ImGuizmo::SCALE;

            if (ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(stdProj),
                                     op, ImGuizmo::WORLD, glm::value_ptr(model))) {
                selected->transform = model;
            }
            overOrUsingGizmo = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
            actions.gizmoUsing = ImGuizmo::IsUsing();
            actions.gizmoOverOrUsing = overOrUsingGizmo;
        }
        // Keep viewport NoMove locked whenever hovering the viewport image or manipulating the gizmo
        gizmoLockWindowMove_ = actions.viewportHovered || overOrUsingGizmo;

        // Click-to-pick via GL_R32UI entity buffer when clicking inside viewport outside gizmo
        if (actions.viewportHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !overOrUsingGizmo) {
            ImVec2 mousePos = ImGui::GetMousePos();
            int localX = static_cast<int>(mousePos.x - imgMin.x);
            int localY = static_cast<int>(mousePos.y - imgMin.y);
            int texX = static_cast<int>((static_cast<float>(localX) / static_cast<float>(vpW)) * static_cast<float>(renderer.RenderWidth()));
            int texY = static_cast<int>((static_cast<float>(localY) / static_cast<float>(vpH)) * static_cast<float>(renderer.RenderHeight()));
            uint32_t picked = renderer.PickEntityAtViewportPixel(texX, texY);
            if (picked != 0u) {
                selectedEntityId_ = picked;
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();

    // 2. Left Panel: Archipelago Generator, GPU Water Sim Controls, Sun & Scene Hierarchy
    ImGui::SetNextWindowPos(ImVec2(mainVp->WorkPos.x + pad, mainVp->WorkPos.y + pad), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(leftW, mainVp->WorkSize.y - pad * 2.0f), layoutCond);
    if (ImGui::Begin("Scene & Simulation")) {
        float halfBtn = (ImGui::GetContentRegionAvail().x - 8.0f) * 0.5f;
        if (ImGui::Button("Resume [Tab]", ImVec2(halfBtn, 0.0f))) actions.requestExitInspector = true;
        ImGui::SameLine();
        if (ImGui::Button("Hub Menu", ImVec2(halfBtn, 0.0f))) actions.requestReturnToHub = true;
        ImGui::Separator();

        if (ImGui::CollapsingHeader("Archipelago Generator", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::PushItemWidth(130.0f);
            ImGui::InputInt("Seed", &seedInput_);
            ImGui::PopItemWidth();
            if (seedInput_ < 1) seedInput_ = 1;
            if (ImGui::Button("Regenerate Island", ImVec2(-1.0f, 0.0f))) {
                actions.requestRegenerateIsland = true;
                actions.newSeed = static_cast<uint64_t>(seedInput_);
            }
            const auto& stats = renderer.Heightfield().stats;
            ImGui::Text("Range: %.1f..%.1f m | Land: %.0f%%", stats.minHeight, stats.maxHeight, stats.landFraction * 100.0f);
            ImGui::Text("Terrace Slopes: Vil=%.3f Tot=%.3f", stats.villageSlopeMax, stats.totemSlopeMax);
            if (ImGui::Button("Reset Hero Framing (F12)", ImVec2(-1.0f, 0.0f))) {
                actions.requestResetHeroView = true;
            }
        }

        if (ImGui::CollapsingHeader("GPU Elemental Sim (Water / Lava)", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Run Simulation", &config.waterSimRunning);
            ImGui::SameLine();
            ImGui::Checkbox("Particles", &config.enableParticles);
            ImGui::Checkbox("Water", &config.enableWater);
            ImGui::SameLine();
            ImGui::Checkbox("Molten Lava", &config.enableLava);
            ImGui::Checkbox("Highland Spring", &config.springEnabled);
            ImGui::SameLine();
            ImGui::Checkbox("Closed Basin", &config.closedBasinMode);
            ImGui::PushItemWidth(130.0f);
            ImGui::SliderFloat("Eruption Rate", &config.eruptionRate, 0.0f, 12.0f, "%.1f m/s");
            ImGui::SliderFloat("Pipe Area", &config.pipeArea, 0.4f, 4.0f, "%.2f");
            ImGui::PopItemWidth();

            if (ImGui::Button("Tsunami (West)", ImVec2(126.0f, 0.0f))) actions.requestTsunamiWest = true;
            ImGui::SameLine();
            if (ImGui::Button("Tsunami (South)", ImVec2(-1.0f, 0.0f))) actions.requestTsunamiSouth = true;
            if (ImGui::Button("Erupt Volcano (L)", ImVec2(126.0f, 0.0f))) {
                config.eruptionRate = (config.eruptionRate > 0.1f) ? 0.0f : 6.0f;
            }
            ImGui::SameLine();
            if (ImGui::Button("Lava Surge", ImVec2(-1.0f, 0.0f))) actions.requestLavaBurst = true;
            if (ImGui::Button("Flood Burst", ImVec2(126.0f, 0.0f))) actions.requestHighlandFlood = true;
            ImGui::SameLine();
            if (ImGui::Button("Reset Fluids", ImVec2(-1.0f, 0.0f))) actions.requestResetWater = true;
        }

        if (ImGui::CollapsingHeader("Orbital Sun & Render Passes", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::PushItemWidth(130.0f);
            int qIdx = static_cast<int>(config.quality);
            const char* qItems[] = {"Low (Integrated/Laptop)", "Medium (Balanced)", "High (Discrete GPU)", "Ultra (Max Fidelity)"};
            if (ImGui::Combo("Quality", &qIdx, qItems, 4)) {
                ApplyGraphicsQualityPreset(config, static_cast<GraphicsQuality>(qIdx));
            }
            float rsPct = config.renderScale * 100.0f;
            if (ImGui::SliderFloat("3D Scale", &rsPct, 55.0f, 100.0f, "%.0f%%")) {
                config.renderScale = std::clamp(rsPct * 0.01f, 0.55f, 1.0f);
            }
            ImGui::TextDisabled("Internal: %dx%d | CSM: %dpx", renderer.RenderWidth(), renderer.RenderHeight(), config.csmResolution);
            ImGui::SliderFloat("Sun Azimuth", &config.sunAzimuthDeg, -180.0f, 180.0f, "%.1f deg");
            ImGui::SliderFloat("Sun Elevation", &config.sunElevationDeg, -14.0f, 85.0f, "%.1f deg");
            ImGui::SliderFloat("Sun Intensity", &config.sunIntensity, 0.2f, 10.0f, "%.2f");
            ImGui::SliderFloat("Exposure", &config.exposure, 0.2f, 3.0f, "%.2f");
            ImGui::SliderFloat("Bloom Mix", &config.bloomMix, 0.0f, 0.20f, "%.3f");
            ImGui::PopItemWidth();
            ImGui::Checkbox("CSM", &config.enableCSM);
            ImGui::SameLine();
            ImGui::Checkbox("IBL", &config.enableIBL);
            ImGui::SameLine();
            ImGui::Checkbox("GTAO", &config.enableGTAO);
            ImGui::SameLine();
            ImGui::Checkbox("Bloom", &config.enableBloom);
            ImGui::Checkbox("AgX", &config.enableAgX);
            ImGui::SameLine();
            ImGui::Checkbox("SunShafts", &config.enableVolumetrics);
            ImGui::SameLine();
            ImGui::Checkbox("MDI", &config.enableFoliage);
            ImGui::SameLine();
            ImGui::Checkbox("Wire", &config.wireframe);

            const char* viewItems[] = {
                "Final Lit (AgX + Bloom)",
                "G-Buffer Albedo",
                "G-Buffer World Normals",
                "Linearized Reversed-Z Depth",
                "Entity ID (GL_R32UI)",
                "CSM Cascade Splits",
                "2x2 Quad (Lit/Water/GTAO/Norm)",
                "Sim: Water Depth",
                "Sim: Water Velocity",
                "Sim: Water Pipe Flux (RGBA32F)",
                "Sim: Terrain + Sand Height",
                "Sim: Lava & Temperature",
                "Sim: Obsidian Solidification",
                "Sim: Vegetation / Fire / Wetness",
                "Pass: GTAO Ambient Occlusion"
            };
            int viewIdx = static_cast<int>(config.debugView);
            ImGui::PushItemWidth(-1.0f);
            if (ImGui::Combo("##DebugViewCombo", &viewIdx, viewItems, IM_ARRAYSIZE(viewItems))) {
                config.debugView = static_cast<DebugViewMode>(viewIdx);
            }
            ImGui::PopItemWidth();
        }

        if (ImGui::CollapsingHeader("Hierarchy & ImGuizmo (Q/E/R)", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::RadioButton("Move", &gizmoOperation_, 0);
            ImGui::SameLine();
            ImGui::RadioButton("Rotate", &gizmoOperation_, 1);
            ImGui::SameLine();
            ImGui::RadioButton("Scale", &gizmoOperation_, 2);

            ImGui::Separator();
            for (const auto& e : renderer.Entities()) {
                bool isSelected = (e.id == selectedEntityId_);
                std::string label = "[" + std::to_string(e.id) + "] " + e.name + (e.editable ? "" : " (static)");
                if (ImGui::Selectable(label.c_str(), isSelected)) {
                    selectedEntityId_ = e.id;
                }
            }
            if (auto* sel = renderer.FindEntityById(selectedEntityId_)) {
                glm::vec3 pos(sel->transform[3]);
                if (sel->editable && ImGui::DragFloat3("Pos", &pos.x, 0.25f)) {
                    sel->transform[3] = glm::vec4(pos, 1.0f);
                }
            }
        }
    }
    ImGui::End();

    // 3. Right Panel: Clean Zero-Flicker GPU Pass Profiler, Telemetry Table & Sim BufferViewer
    ImGui::SetNextWindowPos(ImVec2(mainVp->WorkPos.x + mainVp->WorkSize.x - rightW - pad, mainVp->WorkPos.y + pad), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(rightW, mainVp->WorkSize.y - pad * 2.0f), layoutCond);
    if (ImGui::Begin("GPU Profiler & BufferViewer")) {
        ImGui::TextWrapped("GPU: %s", glContext.Renderer().c_str());
        auto errs = glContext.ErrorCounts();
        ImGui::TextColored(
            (errs.high == 0 && errs.medium == 0) ? ImVec4(0.3f, 0.9f, 0.45f, 1.0f) : ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
            "GL Errors: H=%u  M=%u  L=%u  (Perf=%u)", errs.high, errs.medium, errs.low, errs.perfWarnings);
        ImGui::Separator();

        if (ImGui::CollapsingHeader("GPU Pass Timings (Stable)", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f), "Total GPU Frame: %.2f ms", profiler.TotalGpuMs());
            if (ImGui::BeginTable("##GpuPassTable", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Render Pass", ImGuiTableColumnFlags_WidthStretch, 0.66f);
                ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthStretch, 0.34f);
                for (const auto& p : profiler.Results()) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(p.name.c_str());
                    ImGui::TableNextColumn();
                    float frac = static_cast<float>(std::clamp(p.smoothMs / 8.0, 0.0, 1.0));
                    char overlay[32];
                    std::snprintf(overlay, sizeof(overlay), "%.2f ms", p.smoothMs);
                    ImGui::ProgressBar(frac, ImVec2(-1.0f, 16.0f), overlay);
                }
                ImGui::EndTable();
            }
        }

        if (ImGui::CollapsingHeader("512x512 GPU Sim Telemetry", ImGuiTreeNodeFlags_DefaultOpen)) {
            const auto& fm = renderer.Fluid().Metrics();
            const char* tPhaseStr = (renderer.Fluid().TsunamiPhase() == 1) ? "DRAWBACK"
                                  : (renderer.Fluid().TsunamiPhase() == 2) ? "SOLITON SURGE" : "Calm";
            if (ImGui::BeginTable("##SimTelTable", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
                auto row = [](const char* k, const char* fmt, ...) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", k);
                    ImGui::TableNextColumn();
                    va_list args;
                    va_start(args, fmt);
                    ImGui::TextV(fmt, args);
                    va_end(args);
                };
                row("Water Volume", "%.0f m3 (%.3f%%)", fm.totalVolumeM3, fm.volumeDriftPct);
                row("Molten Lava",  "%.1f m3", fm.lavaVolumeM3);
                row("Obsidian",     "%u cells", fm.obsidianCells);
                row("Wildfire",     "%u cells", fm.fireCells);
                row("Vegetation",   "%u cells", fm.vegCells);
                row("Tsunami",      "%s (max %.1f m/s)", tPhaseStr, fm.maxSpeedMs);
                row("MDI Foliage",  "%u instances", renderer.Foliage().TotalInstanceCount());
                row("Sim Ticks",    "%llu (NaNs: %u)", static_cast<unsigned long long>(fm.simTicks), fm.nanCellCount);
                ImGui::EndTable();
            }
        }

        if (ImGui::CollapsingHeader("Sim BufferViewer", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::BeginTable("##BufBtns", 2, ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextColumn();
                if (ImGui::Button("Final Lit", ImVec2(-1.0f, 0.0f))) config.debugView = DebugViewMode::FinalLit;
                ImGui::TableNextColumn();
                if (ImGui::Button("2x2 Quad", ImVec2(-1.0f, 0.0f))) config.debugView = DebugViewMode::QuadView;
                ImGui::TableNextColumn();
                if (ImGui::Button("Water Depth", ImVec2(-1.0f, 0.0f))) config.debugView = DebugViewMode::SimWaterDepth;
                ImGui::TableNextColumn();
                if (ImGui::Button("Water Velocity", ImVec2(-1.0f, 0.0f))) config.debugView = DebugViewMode::SimWaterVelocity;
                ImGui::TableNextColumn();
                if (ImGui::Button("Lava & Temp", ImVec2(-1.0f, 0.0f))) config.debugView = DebugViewMode::SimLavaTemp;
                ImGui::TableNextColumn();
                if (ImGui::Button("Obsidian", ImVec2(-1.0f, 0.0f))) config.debugView = DebugViewMode::SimObsidian;
                ImGui::TableNextColumn();
                if (ImGui::Button("Veg & Fire", ImVec2(-1.0f, 0.0f))) config.debugView = DebugViewMode::SimVegFire;
                ImGui::TableNextColumn();
                if (ImGui::Button("GTAO Pass", ImVec2(-1.0f, 0.0f))) config.debugView = DebugViewMode::PassGtao;
                ImGui::EndTable();
            }
        }

        if (ImGui::CollapsingHeader("G-Buffer Albedo Preview")) {
            float thumbW = std::max(ImGui::GetContentRegionAvail().x, 120.0f);
            float thumbH = thumbW * (9.0f / 16.0f);
            ImGui::Image(
                reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(renderer.GAlbedoTextureId())),
                ImVec2(thumbW, thumbH),
                ImVec2(0.0f, 1.0f),
                ImVec2(1.0f, 0.0f));
        }
    }
    ImGui::End();

    // 4. Bottom Panel: Shader Hot-Reload & Diagnostic Console
    ImGui::SetNextWindowPos(ImVec2(midX, mainVp->WorkPos.y + mainVp->WorkSize.y - botH - pad), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(midW, botH), layoutCond);
    if (ImGui::Begin("Shader Hot-Reload & Console")) {
        if (ImGui::Button("Reload All Shaders (F5)")) {
            actions.requestReloadShaders = true;
        }
        ImGui::SameLine();
        ImGui::Text("Hot-Reloads: %d", shaders.ReloadCount());
        if (!shaders.LastError().empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Last Error: %s", shaders.LastError().c_str());
        }
        ImGui::Separator();
        ImGui::BeginChild("##ConsoleScroll", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_HorizontalScrollbar);
        auto logs = Logger::Instance().Snapshot();
        for (const auto& entry : logs) {
            ImVec4 col(0.84f, 0.86f, 0.90f, 1.0f);
            if (entry.level == LogLevel::Error) col = ImVec4(1.0f, 0.38f, 0.38f, 1.0f);
            else if (entry.level == LogLevel::Warn) col = ImVec4(1.0f, 0.80f, 0.30f, 1.0f);
            else if (entry.level == LogLevel::Shader) col = ImVec4(0.35f, 0.88f, 0.95f, 1.0f);
            else if (entry.level == LogLevel::GlDebug) col = ImVec4(0.95f, 0.62f, 0.30f, 1.0f);
            ImGui::TextColored(col, "%s", entry.message.c_str());
        }
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
            ImGui::SetScrollHereY(1.0f);
        }
        ImGui::EndChild();
    }
    ImGui::End();

    return actions;
}

InspectorActions InspectorUI::DrawHelioclast(
    helioclast::HelioclastSim& sim,
    const helioclast::HelioclastRenderer& renderer,
    Camera& camera,
    RenderConfig& config,
    TimeStep& timeStep,
    const rhi::GLContext& glContext,
    const rhi::GpuProfiler& profiler,
    const rhi::ShaderManager& shaders) {
    InspectorActions actions;
    if (!initialized_ || !config.inspectorOpen) return actions;

    const ImGuiViewport* mainVp = ImGui::GetMainViewport();
    ImGui::DockSpaceOverViewport(0, mainVp, ImGuiDockNodeFlags_None);
    const float pad = 6.0f;
    const float leftW = std::min(290.0f, mainVp->WorkSize.x * 0.24f);
    const float rightW = std::min(310.0f, mainVp->WorkSize.x * 0.25f);
    const float botH = std::min(195.0f, mainVp->WorkSize.y * 0.26f);
    const float midX = mainVp->WorkPos.x + leftW + pad * 2.0f;
    const float midW = std::max(mainVp->WorkSize.x - leftW - rightW - pad * 4.0f, 240.0f);

    const bool layoutChanged =
        (std::abs(lastLayoutW_ - mainVp->WorkSize.x) > 2.0f || std::abs(lastLayoutH_ - mainVp->WorkSize.y) > 2.0f);
    ImGuiCond layoutCond = layoutChanged ? ImGuiCond_Always : ImGuiCond_Appearing;
    lastLayoutW_ = mainVp->WorkSize.x;
    lastLayoutH_ = mainVp->WorkSize.y;

    // 1. Live HELIOCLAST 3D Viewport + ImGuizmo Construct Manipulator
    ImGui::SetNextWindowPos(ImVec2(midX, mainVp->WorkPos.y + pad), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(midW, std::max(mainVp->WorkSize.y - botH - pad * 3.0f, 280.0f)), layoutCond);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGuiWindowFlags vpFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    if (gizmoLockWindowMove_) vpFlags |= ImGuiWindowFlags_NoMove;

    if (ImGui::Begin("HELIOCLAST 3D Viewport (Tab to Exit)", nullptr, vpFlags)) {
        ImVec2 avail = ImGui::GetContentRegionAvail();
        int vpW = std::max(static_cast<int>(avail.x), 64);
        int vpH = std::max(static_cast<int>(avail.y), 64);
        actions.desiredViewportWidth = vpW;
        actions.desiredViewportHeight = vpH;

        ImVec2 imgMin = ImGui::GetCursorScreenPos();
        ImGui::Image(
            reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(renderer.LdrTextureId())),
            ImVec2(static_cast<float>(vpW), static_cast<float>(vpH)),
            ImVec2(0.0f, 1.0f),
            ImVec2(1.0f, 0.0f));
        actions.viewportHovered = ImGui::IsItemHovered();

        bool overOrUsingGizmo = false;
        if (const auto* sel = sim.FindConstruct(sim.SelectedConstructId())) {
            ImGuizmo::Enable(true);
            ImGuizmo::SetOrthographic(false);
            ImGuizmo::SetDrawlist();
            ImGuizmo::SetRect(imgMin.x, imgMin.y, static_cast<float>(vpW), static_cast<float>(vpH));

            glm::mat4 view = camera.GetView();
            glm::mat4 stdProj = camera.GetStandardProj();
            glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(sel->posXZ.x, 1.4f, sel->posXZ.y));
            model = glm::rotate(model, -sel->yawRad + 1.5707963f, glm::vec3(0.0f, 1.0f, 0.0f));

            ImGuizmo::OPERATION op = (gizmoOperation_ == 1)
                ? ImGuizmo::ROTATE_Y
                : static_cast<ImGuizmo::OPERATION>(ImGuizmo::TRANSLATE_X | ImGuizmo::TRANSLATE_Z);
            if (ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(stdProj),
                                     op, ImGuizmo::WORLD, glm::value_ptr(model))) {
                glm::vec3 pos(model[3]);
                sim.MoveConstruct(sel->id, glm::vec2(pos.x, pos.z));
                glm::vec3 fwd = glm::normalize(glm::vec3(model[2]));
                float newYaw = std::atan2(fwd.x, fwd.z);
                sim.SetConstructYaw(sel->id, 1.5707963f - newYaw);
            }
            overOrUsingGizmo = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
            actions.gizmoUsing = ImGuizmo::IsUsing();
            actions.gizmoOverOrUsing = overOrUsingGizmo;
            actions.gizmoOverOrUsing = overOrUsingGizmo;
        }
        gizmoLockWindowMove_ = actions.viewportHovered || overOrUsingGizmo;
    }
    ImGui::End();
    ImGui::PopStyleVar();

    // 2. Left Panel: Optical Foundry & Wave Controls
    ImGui::SetNextWindowPos(ImVec2(mainVp->WorkPos.x + pad, mainVp->WorkPos.y + pad), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(leftW, mainVp->WorkSize.y - pad * 2.0f), layoutCond);
    if (ImGui::Begin("Optical & Wave Studio")) {
        float halfBtn = (ImGui::GetContentRegionAvail().x - 8.0f) * 0.5f;
        if (ImGui::Button("Resume [Tab]", ImVec2(halfBtn, 0.0f))) actions.requestExitInspector = true;
        ImGui::SameLine();
        if (ImGui::Button("Hub Menu", ImVec2(halfBtn, 0.0f))) actions.requestReturnToHub = true;
        ImGui::Separator();

        if (ImGui::CollapsingHeader("Foundry Simulation", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("Arena: %s", sim.ArenaName());
            float thirdBtn = (ImGui::GetContentRegionAvail().x - 16.0f) / 3.0f;
            for (int a = 0; a < 3; ++a) {
                char lbl[16];
                std::snprintf(lbl, sizeof(lbl), "Arena %d", a + 1);
                if (a > 0) ImGui::SameLine();
                if (ImGui::Button(lbl, ImVec2(thirdBtn, 0.0f))) {
                    sim.Initialize(a, sim.IsSandbox());
                }
            }
            float sunA = sim.SunAngleDeg();
            if (ImGui::SliderFloat("Sun Angle", &sunA, -180.0f, 180.0f, "%.1f deg")) {
                sim.SetSunAngleDeg(sunA);
            }
            if (ImGui::Button("Start Next Wave", ImVec2(halfBtn, 0.0f))) sim.StartNextWave();
            ImGui::SameLine();
            if (ImGui::Button("Summon Boss", ImVec2(halfBtn, 0.0f))) sim.SpawnBossNow();
            if (ImGui::Button("Clear Constructs", ImVec2(halfBtn, 0.0f))) sim.ClearArenaConstructs();
            ImGui::SameLine();
            if (ImGui::Button("Boss Showcase", ImVec2(halfBtn, 0.0f))) sim.SpawnShowcaseBossRig();
        }

        if (ImGui::CollapsingHeader("Optical Constructs (Select for Gizmo)", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::RadioButton("Move", &gizmoOperation_, 0);
            ImGui::SameLine();
            ImGui::RadioButton("Rotate", &gizmoOperation_, 1);
            ImGui::Separator();

            for (const auto& c : sim.Constructs()) {
                bool isSel = (c.id == sim.SelectedConstructId());
                char item[96];
                std::snprintf(item, sizeof(item), "#%d %s (T:%d-%d-%d | %.0f dmg)",
                              c.id, helioclast::ConstructName(c.kind),
                              c.pathTier[0], c.pathTier[1], c.pathTier[2], c.totalDamage);
                if (ImGui::Selectable(item, isSel)) {
                    sim.SetSelectedConstruct(c.id);
                }
            }
        }
    }
    ImGui::End();

    // 3. Right Panel: Post-FX, Shaders & Audio
    ImGui::SetNextWindowPos(ImVec2(mainVp->WorkPos.x + mainVp->WorkSize.x - rightW - pad, mainVp->WorkPos.y + pad), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(rightW, mainVp->WorkSize.y - pad * 2.0f), layoutCond);
    if (ImGui::Begin("Graphics, Post-FX & Audio")) {
        if (ImGui::CollapsingHeader("HDR & Post-FX", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Jimenez 6-Mip Bloom", &config.enableBloom);
            ImGui::Checkbox("AgX Filmic Tonemap", &config.enableAgX);
            ImGui::SliderFloat("Exposure", &config.exposure, 0.3f, 2.5f, "%.2f");
            ImGui::SliderFloat("Bloom Mix", &config.bloomMix, 0.0f, 0.14f, "%.3f");
        }
        if (ImGui::CollapsingHeader("Audio & Procedural Music", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Mute Audio", &config.audioMuted);
            ImGui::SliderFloat("Master Vol", &config.masterVolume, 0.0f, 1.0f, "%.2f");
            ImGui::SliderFloat("Music Vol", &config.musicVolume, 0.0f, 1.0f, "%.2f");
        }
        if (ImGui::CollapsingHeader("Time & Shaders", ImGuiTreeNodeFlags_DefaultOpen)) {
            bool paused = timeStep.IsPaused();
            if (ImGui::Checkbox("Paused", &paused)) timeStep.SetPaused(paused);
            float ts = timeStep.TimeScale();
            if (ImGui::SliderFloat("Time Scale", &ts, 0.25f, 3.0f, "%.2fx")) timeStep.SetTimeScale(ts);
            if (ImGui::Button("Hot-Reload Shaders (F5)", ImVec2(-1.0f, 0.0f))) {
                actions.requestReloadShaders = true;
            }
            ImGui::Text("Shader Reloads: %d", shaders.ReloadCount());
            if (!shaders.LastError().empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Shader Error:\n%s", shaders.LastError().c_str());
            }
        }
    }
    ImGui::End();

    // 4. Bottom Panel: Live Optical Telemetry & GPU Profiler
    ImGui::SetNextWindowPos(ImVec2(midX, mainVp->WorkPos.y + mainVp->WorkSize.y - botH - pad), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(midW, botH), layoutCond);
    if (ImGui::Begin("Optical Telemetry & GPU Profiler")) {
        ImGui::Text("Wave: %d  |  Heart: %.0f%%  |  Lumens: %d (+%.0f/s)  |  Beams: %zu  |  Reactions: %zu  |  Enemies: %zu",
                    sim.Wave(), (sim.HeartHp() / std::max(sim.HeartMaxHp(), 1.0f)) * 100.0f, sim.Lumens(), sim.LumensPerSec(),
                    sim.Beams().size(), sim.Reactions().size(), sim.Enemies().size());
        ImGui::Text("GPU: %s  |  Frame: %.2f ms  |  GL Errors H:%u M:%u L:%u",
                    glContext.Renderer().c_str(), profiler.TotalGpuMs(),
                    glContext.ErrorCounts().high, glContext.ErrorCounts().medium, glContext.ErrorCounts().low);
        ImGui::Separator();
        if (ImGui::BeginTable("HelioPasses", 3, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Pass");
            ImGui::TableSetupColumn("GPU (ms)");
            ImGui::TableSetupColumn("Budget %");
            ImGui::TableHeadersRow();
            const double tot = std::max(profiler.TotalGpuMs(), 0.01);
            for (const auto& p : profiler.Results()) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(p.name.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.3f", p.smoothMs);
                ImGui::TableNextColumn(); ImGui::Text("%.1f%%", (p.smoothMs / tot) * 100.0);
            }
            ImGui::EndTable();
        }
    }
    ImGui::End();
    return actions;
}

void InspectorUI::EndFrame() {
    if (!initialized_) return;
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool InspectorUI::WantsKeyboard() const noexcept {
    return initialized_ && ImGui::GetIO().WantCaptureKeyboard;
}

bool InspectorUI::WantsMouse() const noexcept {
    return initialized_ && ImGui::GetIO().WantCaptureMouse;
}

} // namespace primordia::editor
