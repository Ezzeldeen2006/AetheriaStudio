#include "story/CutsceneUI.hpp"

#include "core/Log.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <imgui.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace primordia::story {

namespace {

ImU32 SpeakerColor(Speaker s) noexcept {
    switch (s) {
        case Speaker::Archive:    return IM_COL32(236, 196, 108, 255);
        case Speaker::AEGIS:      return IM_COL32(255, 78, 86, 255);
        case Speaker::KAI0:       return IM_COL32(72, 232, 162, 255);
        case Speaker::LUX7:       return IM_COL32(82, 218, 255, 255);
        case Speaker::Pathfinder: return IM_COL32(252, 178, 72, 255);
        default:                  return IM_COL32(220, 226, 236, 255);
    }
}

void DrawSpeakerPortrait(ImDrawList* dl, ImVec2 c, float r, Speaker sp, float t) {
    ImU32 col = SpeakerColor(sp);
    dl->AddCircleFilled(c, r, IM_COL32(10, 14, 22, 245), 28);
    dl->AddCircle(c, r, col, 28, 2.2f);
    float pulse = 0.78f + 0.22f * std::sin(t * 4.5f);

    if (sp == Speaker::AEGIS) {
        // Menacing crimson hexagonal AI eye
        ImVec2 hex[6];
        for (int i = 0; i < 6; ++i) {
            float a = static_cast<float>(i) * 1.0471975f + t * 0.4f;
            hex[i] = ImVec2(c.x + std::cos(a) * r * 0.68f, c.y + std::sin(a) * r * 0.68f);
        }
        dl->AddPolyline(hex, 6, col, ImDrawFlags_Closed, 2.0f);
        dl->AddCircleFilled(c, r * 0.28f * pulse, IM_COL32(255, 64, 72, 255), 16);
        dl->AddLine(ImVec2(c.x - r * 0.55f, c.y), ImVec2(c.x + r * 0.55f, c.y), IM_COL32(255, 140, 140, 200), 1.6f);
    } else if (sp == Speaker::KAI0) {
        // Friendly emerald geo-manipulator drone core
        dl->AddCircleFilled(c, r * 0.52f, IM_COL32(68, 226, 152, 235), 24);
        dl->AddCircle(c, r * 0.74f, IM_COL32(110, 248, 195, static_cast<int>(190 * pulse)), 24, 1.5f);
        dl->AddCircleFilled(ImVec2(c.x - r * 0.18f, c.y - r * 0.04f), r * 0.10f, IM_COL32(10, 22, 16, 255), 10);
        dl->AddCircleFilled(ImVec2(c.x + r * 0.18f, c.y - r * 0.04f), r * 0.10f, IM_COL32(10, 22, 16, 255), 10);
    } else if (sp == Speaker::LUX7) {
        // Rotating cyan crystal prism
        dl->AddTriangleFilled(ImVec2(c.x, c.y - r * 0.65f), ImVec2(c.x + r * 0.50f, c.y + r * 0.08f), ImVec2(c.x - r * 0.50f, c.y + r * 0.08f), IM_COL32(84, 232, 255, 240));
        dl->AddTriangleFilled(ImVec2(c.x, c.y + r * 0.65f), ImVec2(c.x - r * 0.50f, c.y + r * 0.08f), ImVec2(c.x + r * 0.50f, c.y + r * 0.08f), IM_COL32(42, 165, 225, 240));
        dl->AddCircleFilled(ImVec2(c.x - r * 0.16f, c.y - r * 0.05f), r * 0.09f, IM_COL32(10, 15, 25, 255), 10);
        dl->AddCircleFilled(ImVec2(c.x + r * 0.16f, c.y - r * 0.05f), r * 0.09f, IM_COL32(10, 15, 25, 255), 10);
    } else if (sp == Speaker::Pathfinder) {
        // Human colony helmet visor
        dl->AddCircleFilled(c, r * 0.56f, IM_COL32(48, 56, 68, 255), 20);
        dl->AddRectFilled(ImVec2(c.x - r * 0.42f, c.y - r * 0.18f), ImVec2(c.x + r * 0.42f, c.y + r * 0.16f), col, 5.0f);
    } else {
        // Archive star crest
        dl->AddCircle(c, r * 0.55f, col, 20, 2.0f);
        dl->AddCircleFilled(c, r * 0.22f, col, 14);
    }
}

std::filesystem::path ResolveStoryPanelPath(const char* filename) {
    std::error_code ec;
    const std::filesystem::path candidates[3] = {
        std::filesystem::path("data/story") / filename,
        std::filesystem::path("../data/story") / filename,
        std::filesystem::path("../../data/story") / filename
    };
    for (const auto& p : candidates) {
        if (std::filesystem::exists(p, ec)) return p;
    }
    return candidates[0];
}

void DrawProceduralFallbackArt(ImDrawList* dl, ImVec2 p0, ImVec2 p1, int panelIndex, float t) {
    const float w = p1.x - p0.x;
    const float h = p1.y - p0.y;
    ImU32 topCol = IM_COL32(10, 16, 30, 255);
    ImU32 botCol = IM_COL32(22, 34, 48, 255);
    ImU32 accCol = IM_COL32(82, 218, 255, 255);
    if (panelIndex == 0) { topCol = IM_COL32(28, 12, 16, 255); botCol = IM_COL32(10, 22, 38, 255); accCol = IM_COL32(252, 168, 72, 255); }
    else if (panelIndex == 1) { topCol = IM_COL32(14, 24, 38, 255); botCol = IM_COL32(18, 44, 42, 255); accCol = IM_COL32(72, 232, 162, 255); }
    else if (panelIndex == 2) { topCol = IM_COL32(26, 8, 14, 255); botCol = IM_COL32(12, 14, 24, 255); accCol = IM_COL32(255, 76, 82, 255); }
    else if (panelIndex == 3) { topCol = IM_COL32(8, 12, 26, 255); botCol = IM_COL32(18, 28, 52, 255); accCol = IM_COL32(92, 224, 255, 255); }
    else if (panelIndex == 4) { topCol = IM_COL32(28, 8, 24, 255); botCol = IM_COL32(10, 10, 22, 255); accCol = IM_COL32(255, 78, 110, 255); }
    else if (panelIndex == 5) { topCol = IM_COL32(24, 48, 72, 255); botCol = IM_COL32(18, 54, 48, 255); accCol = IM_COL32(248, 214, 116, 255); }

    dl->AddRectFilledMultiColor(p0, p1, topCol, topCol, botCol, botCol);
    ImVec2 ctr(p0.x + w * 0.5f, p0.y + h * 0.44f);
    for (int i = 0; i < 4; ++i) {
        float rr = (85.0f + static_cast<float>(i) * 58.0f) + std::sin(t * 1.4f + static_cast<float>(i)) * 8.0f;
        dl->AddCircle(ctr, rr, (accCol & 0x00FFFFFFu) | (static_cast<ImU32>(75 - i * 15) << 24u), 64, 2.0f);
    }
    dl->AddCircleFilled(ctr, 34.0f, accCol, 36);
}

} // namespace

void CutsceneUI::Initialize() {
    static constexpr const char* kFiles[6] = {
        "panel_01_exodus.png",
        "panel_02_defection.png",
        "panel_03_betrayal.png",
        "panel_04_foundry.png",
        "panel_05_sovereign.png",
        "panel_06_dawn.png"
    };
    int loaded = 0;
    for (int i = 0; i < 6; ++i) {
        auto path = ResolveStoryPanelPath(kFiles[i]);
        int w = 0, h = 0, comp = 0;
        stbi_set_flip_vertically_on_load(0);
        unsigned char* pixels = stbi_load(path.string().c_str(), &w, &h, &comp, 4);
        if (pixels && w > 0 && h > 0) {
            panelTex_[static_cast<size_t>(i)].Create(GL_TEXTURE_2D, std::string("Tex_StoryPanel_") + std::to_string(i + 1));
            panelTex_[static_cast<size_t>(i)].Storage2D(1, GL_RGBA8, w, h);
            glTextureSubImage2D(panelTex_[static_cast<size_t>(i)].Id(), 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
            panelTex_[static_cast<size_t>(i)].Parameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            panelTex_[static_cast<size_t>(i)].Parameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            panelTex_[static_cast<size_t>(i)].Parameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            panelTex_[static_cast<size_t>(i)].Parameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            stbi_image_free(pixels);
            ++loaded;
        }
    }
    if (loaded > 0) {
        Logger::Instance().Info("Loaded " + std::to_string(loaded) + "/6 illustrated sci-fi story panels");
    }
}

void CutsceneUI::Shutdown() {
    for (auto& tex : panelTex_) tex.Reset();
    active_ = false;
}

void CutsceneUI::StartCutscene(int cutsceneId) {
    cutsceneId_ = std::clamp(cutsceneId, 0, static_cast<int>(StoryManager::AllCutscenes().size()) - 1);
    slideIdx_ = 0;
    slideTime_ = 0.0f;
    showingDecision_ = false;
    pendingFinished_ = false;
    pendingSkipped_ = false;
    active_ = true;
}

void CutsceneUI::CloseCutscene(bool asSkip) noexcept {
    if (active_ && asSkip) {
        pendingSkipped_ = true;
        pendingFinished_ = true;
    }
    active_ = false;
}

void CutsceneUI::AdvanceOrFinish() {
    if (!active_) return;
    const auto& spec = StoryManager::GetCutscene(cutsceneId_);
    if (showingDecision_) return;
    if (slideIdx_ >= 0 && slideIdx_ < static_cast<int>(spec.slides.size())) {
        size_t totalChars = spec.slides[static_cast<size_t>(slideIdx_)].text.size();
        size_t visibleChars = std::min(totalChars, static_cast<size_t>(slideTime_ * 72.0f) + 12u);
        if (visibleChars < totalChars) {
            slideTime_ = 10.0f;
            return;
        }
    }
    if (slideIdx_ + 1 < static_cast<int>(spec.slides.size())) {
        ++slideIdx_;
        slideTime_ = 0.0f;
    } else if (spec.decisionAct != 0) {
        showingDecision_ = true;
        slideTime_ = 0.0f;
    } else {
        active_ = false;
        pendingFinished_ = true;
    }
}

CutsceneActions CutsceneUI::ConsumePendingActions() noexcept {
    CutsceneActions act;
    act.finished = pendingFinished_;
    act.skipped = pendingSkipped_;
    pendingFinished_ = false;
    pendingSkipped_ = false;
    return act;
}

CutsceneActions CutsceneUI::DrawCutscene(float dt, const editor::UiFonts& fonts, const StoryState& state) {
    CutsceneActions act;
    if (!active_) return act;

    slideTime_ += std::clamp(dt, 0.0f, 0.05f);
    const auto& spec = StoryManager::GetCutscene(cutsceneId_);
    if (spec.slides.empty()) {
        active_ = false;
        act.finished = true;
        return act;
    }

    const int safeIdx = std::clamp(slideIdx_, 0, static_cast<int>(spec.slides.size()) - 1);
    const auto& slide = spec.slides[static_cast<size_t>(safeIdx)];

    const ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float sh = io.DisplaySize.y;

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
                                 | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar
                                 | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
    if (ImGui::Begin("##StoryCutsceneModal", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, sh), IM_COL32(4, 6, 12, 244));

        // 16:9 Cinema Frame with subtle Ken Burns pan/zoom
        const float marginX = std::max(28.0f, sw * 0.05f);
        const float topBarH = 54.0f;
        const float subBarH = showingDecision_ ? 248.0f : 178.0f;
        const float availW = sw - marginX * 2.0f;
        const float availH = std::max(180.0f, sh - topBarH - subBarH - 22.0f);
        float imgW = availW;
        float imgH = imgW * (9.0f / 16.0f);
        if (imgH > availH) {
            imgH = availH;
            imgW = imgH * (16.0f / 9.0f);
        }
        ImVec2 ip0((sw - imgW) * 0.5f, topBarH + (availH - imgH) * 0.5f);
        ImVec2 ip1(ip0.x + imgW, ip0.y + imgH);

        // Top cinematic act bar
        ImU32 spCol = SpeakerColor(slide.speaker);
        if (fonts.small) ImGui::PushFont(fonts.small);
        dl->AddText(ImVec2(ip0.x, 18.0f), spCol, spec.actLabel.c_str());
        if (fonts.small) ImGui::PopFont();
        if (fonts.heading) ImGui::PushFont(fonts.heading);
        ImVec2 tsz = ImGui::CalcTextSize(spec.title.c_str());
        dl->AddText(ImVec2((sw - tsz.x) * 0.5f, 14.0f), IM_COL32(242, 240, 232, 255), spec.title.c_str());
        if (fonts.heading) ImGui::PopFont();

        // Skip button top-right
        ImGui::SetCursorScreenPos(ImVec2(ip1.x - 108.0f, 14.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(28, 34, 46, 220));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(48, 58, 76, 240));
        if (ImGui::Button("Skip [Esc]", ImVec2(108.0f, 28.0f))) {
            active_ = false;
            act.skipped = true;
            act.finished = true;
        }
        ImGui::PopStyleColor(2);

        // Render panel texture with Ken Burns zoom
        GLuint tex = PanelTextureId(slide.panelIndex);
        if (tex != 0u) {
            float zoom = std::min(0.065f, slideTime_ * 0.008f);
            float panX = ((slideIdx_ % 2 == 0) ? 1.0f : -1.0f) * std::min(0.02f, slideTime_ * 0.0025f);
            ImVec2 uv0(zoom + panX, zoom * 0.6f);
            ImVec2 uv1(1.0f - zoom + panX, 1.0f - zoom * 0.6f);
            uv0.x = std::clamp(uv0.x, 0.0f, 0.25f);
            uv1.x = std::clamp(uv1.x, 0.75f, 1.0f);
            dl->AddImage(static_cast<ImTextureID>(static_cast<intptr_t>(tex)), ip0, ip1, uv0, uv1);
            // Smooth 0.38s cinematic cross-dissolve fade-in on every slide change!
            if (slideTime_ < 0.38f) {
                float fa = 1.0f - (slideTime_ / 0.38f);
                dl->AddRectFilled(ip0, ip1, IM_COL32(5, 7, 12, static_cast<int>(fa * fa * 235.0f)));
            }
        } else {
            DrawProceduralFallbackArt(dl, ip0, ip1, slide.panelIndex, slideTime_);
        }
        // Subtle vignette gradient at bottom of art frame
        dl->AddRectFilledMultiColor(ImVec2(ip0.x, ip1.y - 68.0f), ip1,
                                    IM_COL32(6, 8, 14, 0), IM_COL32(6, 8, 14, 0),
                                    IM_COL32(6, 8, 14, 210), IM_COL32(6, 8, 14, 210));
        dl->AddRect(ip0, ip1, spCol, 6.0f, 0, 2.0f);

        // Bottom Dialogue OR Branching Command Decision Panel
        ImVec2 bp0(ip0.x, sh - subBarH - 12.0f);
        ImVec2 bp1(ip1.x, sh - 16.0f);
        dl->AddRectFilled(bp0, bp1, IM_COL32(11, 15, 24, 245), 10.0f);
        dl->AddRect(bp0, bp1, spCol, 10.0f, 0, 1.8f);

        if (!showingDecision_) {
            DrawSpeakerPortrait(dl, ImVec2(bp0.x + 48.0f, bp0.y + 68.0f), 30.0f, slide.speaker, slideTime_);

            if (fonts.small) ImGui::PushFont(fonts.small);
            dl->AddText(ImVec2(bp0.x + 92.0f, bp0.y + 16.0f), spCol, slide.speakerTag.c_str());
            if (fonts.small) ImGui::PopFont();

            if (fonts.heading) ImGui::PushFont(fonts.heading);
            dl->AddText(ImVec2(bp0.x + 92.0f, bp0.y + 36.0f), IM_COL32(248, 246, 238, 255), slide.headline.c_str());
            if (fonts.heading) ImGui::PopFont();

            // Typewriter reveal (~72 chars/sec)
            size_t totalChars = slide.text.size();
            size_t visibleChars = std::min(totalChars, static_cast<size_t>(slideTime_ * 72.0f) + 12u);
            std::string shown = slide.text.substr(0, visibleChars);
            if (fonts.body) ImGui::PushFont(fonts.body);
            dl->AddText(fonts.body, 0.0f, ImVec2(bp0.x + 92.0f, bp0.y + 68.0f), IM_COL32(220, 228, 238, 255),
                        shown.c_str(), nullptr, (bp1.x - bp0.x) - 245.0f);
            if (fonts.body) ImGui::PopFont();

            // Slide progress dots
            for (int i = 0; i < static_cast<int>(spec.slides.size()); ++i) {
                ImVec2 dc(bp0.x + 98.0f + static_cast<float>(i) * 18.0f, bp1.y - 20.0f);
                dl->AddCircleFilled(dc, (i == safeIdx) ? 5.0f : 3.5f, (i == safeIdx) ? spCol : IM_COL32(72, 82, 98, 200), 12);
            }

            const bool isLast = (safeIdx + 1 >= static_cast<int>(spec.slides.size()));
            const char* btnLbl = isLast
                ? (spec.decisionAct != 0 ? "COMMAND DECISION ->" : "DEPLOY  [Space]")
                : "NEXT  [Space]";
            ImGui::SetCursorScreenPos(ImVec2(bp1.x - 186.0f, bp1.y - 52.0f));
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24, 158, 108, 245));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(42, 198, 138, 255));
            if (ImGui::Button(btnLbl, ImVec2(170.0f, 36.0f))) {
                if (visibleChars < totalChars) {
                    slideTime_ = 10.0f; // First click finishes typewriter immediately
                } else if (!isLast) {
                    ++slideIdx_;
                    slideTime_ = 0.0f;
                } else if (spec.decisionAct != 0) {
                    showingDecision_ = true;
                    slideTime_ = 0.0f;
                } else {
                    active_ = false;
                    act.finished = true;
                }
            }
            ImGui::PopStyleColor(2);
        } else {
            // Branching Act Command Decision!
            const bool isAct1 = (spec.decisionAct == 1);
            const char* title = isAct1
                ? "ACT I COMMAND DECISION  -  ALLOCATE RESERVE CAPACITOR"
                : "ACT II COMMAND DECISION  -  FINAL COUNTER-DIRECTIVE";
            if (fonts.heading) ImGui::PushFont(fonts.heading);
            ImVec2 tsz2 = ImGui::CalcTextSize(title);
            dl->AddText(ImVec2((bp0.x + bp1.x - tsz2.x) * 0.5f, bp0.y + 14.0f), IM_COL32(248, 214, 118, 255), title);
            if (fonts.heading) ImGui::PopFont();

            const float cw = (bp1.x - bp0.x - 48.0f) * 0.5f;
            const float ch = bp1.y - bp0.y - 68.0f;
            const int curChoice = isAct1 ? state.act1Choice : state.act2Choice;

            auto drawChoiceCard = [&](int choiceIdx, ImVec2 cp0, const char* head, const char* tag, const char* desc, ImU32 cCol) {
                ImVec2 cp1(cp0.x + cw, cp0.y + ch);
                bool picked = (curChoice == choiceIdx);
                dl->AddRectFilled(cp0, cp1, picked ? IM_COL32(22, 46, 40, 245) : IM_COL32(16, 22, 34, 240), 8.0f);
                dl->AddRect(cp0, cp1, cCol, 8.0f, 0, picked ? 2.6f : 1.5f);
                if (fonts.heading) ImGui::PushFont(fonts.heading);
                dl->AddText(ImVec2(cp0.x + 16.0f, cp0.y + 14.0f), cCol, head);
                if (fonts.heading) ImGui::PopFont();
                if (fonts.small) ImGui::PushFont(fonts.small);
                dl->AddText(ImVec2(cp0.x + 16.0f, cp0.y + 42.0f), IM_COL32(236, 200, 114, 255), tag);
                dl->AddText(fonts.small, 0.0f, ImVec2(cp0.x + 16.0f, cp0.y + 64.0f), IM_COL32(216, 224, 236, 255), desc, nullptr, cw - 32.0f);
                if (fonts.small) ImGui::PopFont();

                ImGui::SetCursorScreenPos(ImVec2(cp0.x + 16.0f, cp1.y - 42.0f));
                ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24, 152, 108, 240));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(40, 192, 138, 255));
                std::string btnId = std::string(picked ? "KEEP DIRECTIVE##c" : "AUTHORIZE DIRECTIVE##c") + std::to_string(choiceIdx);
                if (ImGui::Button(btnId.c_str(), ImVec2(cw - 32.0f, 30.0f))) {
                    act.decisionAct = spec.decisionAct;
                    act.decisionChoice = choiceIdx;
                    act.finished = true;
                    active_ = false;
                }
                ImGui::PopStyleColor(2);
            };

            if (isAct1) {
                drawChoiceCard(1, ImVec2(bp0.x + 16.0f, bp0.y + 52.0f),
                    "SHIELD VERIDIA (SURFACE)",
                    "PRIMORDIA BONUS  |  COLONY DEFENSE",
                    "Route orbital capacitor reserves to KAI-0 on the surface: grants +1 Tectonic Uplift and +1 Cryo-Lock charge at the start of every PRIMORDIA mission.",
                    IM_COL32(72, 232, 162, 255));
                drawChoiceCard(2, ImVec2(bp0.x + 32.0f + cw, bp0.y + 52.0f),
                    "OVERCLOCK PRISM FOUNDRY (ORBIT)",
                    "HELIOCLAST BONUS  |  OPTICAL OFFENSE",
                    "Divert capacitor wattage into LUX-7's emitter ring: grants +120 starting Lumens and +15% longer Solar Flare bursts in every HELIOCLAST arena.",
                    IM_COL32(82, 218, 255, 255));
            } else {
                drawChoiceCard(1, ImVec2(bp0.x + 16.0f, bp0.y + 52.0f),
                    "STABILIZE PLANETARY MANTLE",
                    "PRIMORDIA BONUS  |  THERMAL QUENCH",
                    "Reinforce surface cryo-emitters: grants +1 Petrify & +1 Rainstorm charge plus faster colony outpost repairs across all surface missions.",
                    IM_COL32(72, 232, 162, 255));
                drawChoiceCard(2, ImVec2(bp0.x + 32.0f + cw, bp0.y + 52.0f),
                    "ARM ORBITAL DEFENSE ARRAY",
                    "HELIOCLAST BONUS  |  SOVEREIGN COUNTER",
                    "Reinforce the Solar Heart hull and capacitor coils: grants +25 Solar Heart Max HP and -18% Commander ability cooldowns in HELIOCLAST.",
                    IM_COL32(82, 218, 255, 255));
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return act;
}

void CutsceneUI::DrawHoloComms(
    const HoloCommMsg* msg,
    float simTime,
    const editor::UiFonts& fonts,
    float topY,
    bool& outDismissed) const {
    outDismissed = false;
    if (!msg) return;

    const ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float enterT = std::clamp(msg->age / 0.25f, 0.0f, 1.0f);
    const float exitT = std::clamp((msg->duration - msg->age) / 0.30f, 0.0f, 1.0f);
    const float slide = std::min(enterT, exitT);
    const float ease = 1.0f - (1.0f - slide) * (1.0f - slide);

    const float cw = std::min(360.0f, sw * 0.30f);
    const float ch = 92.0f;
    const float baseX = sw - cw - 16.0f + (1.0f - ease) * (cw + 28.0f);

    ImVec2 p0(baseX, topY);
    ImVec2 p1(p0.x + cw, p0.y + ch);

    ImGui::SetNextWindowPos(p0, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(cw, ch), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
                                 | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar
                                 | ImGuiWindowFlags_NoFocusOnAppearing
                                 | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
    if (ImGui::Begin("##HoloCommsFeed", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImU32 col = SpeakerColor(msg->speaker);
        ImU32 bgCol = (msg->speaker == Speaker::AEGIS) ? IM_COL32(28, 10, 14, 236) : IM_COL32(10, 16, 26, 236);
        dl->AddRectFilled(p0, p1, bgCol, 9.0f);
        dl->AddRect(p0, p1, col, 9.0f, 0, msg->urgent ? 2.2f : 1.5f);

        // Animated audio waveform along top-right of comm card
        for (int i = 0; i < 10; ++i) {
            float bh = 3.0f + 9.0f * std::abs(std::sin(simTime * 8.5f + static_cast<float>(i) * 0.9f));
            float bx = p1.x - 92.0f + static_cast<float>(i) * 5.2f;
            dl->AddRectFilled(ImVec2(bx, p0.y + 18.0f - bh * 0.5f), ImVec2(bx + 3.0f, p0.y + 18.0f + bh * 0.5f), col, 1.0f);
        }

        DrawSpeakerPortrait(dl, ImVec2(p0.x + 32.0f, p0.y + ch * 0.5f), 22.0f, msg->speaker, simTime);

        if (fonts.small) ImGui::PushFont(fonts.small);
        dl->AddText(ImVec2(p0.x + 62.0f, p0.y + 9.0f), col, msg->title.c_str());
        dl->AddText(fonts.small, 0.0f, ImVec2(p0.x + 62.0f, p0.y + 29.0f), IM_COL32(226, 234, 244, 255),
                    msg->body.c_str(), nullptr, cw - 76.0f);
        if (fonts.small) ImGui::PopFont();

        // Dismiss 'X' button
        ImGui::SetCursorScreenPos(ImVec2(p1.x - 26.0f, p0.y + 6.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 255, 255, 36));
        if (ImGui::Button("x##DismissComm", ImVec2(20.0f, 20.0f))) {
            outDismissed = true;
        }
        ImGui::PopStyleColor(2);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void CutsceneUI::DrawVisorBootOverlay(float visorOpen, const char* theaterLabel, float simTime, const editor::UiFonts& fonts) const {
    if (visorOpen >= 0.985f) return;
    const ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float sh = io.DisplaySize.y;
    const float alpha = std::clamp(1.0f - (visorOpen - 0.55f) / 0.43f, 0.0f, 1.0f);
    if (alpha <= 0.01f) return;

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs
                                 | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##VisorBootHud", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const int a = static_cast<int>(alpha * 235.0f);
        ImU32 teal = IM_COL32(72, 232, 182, a);
        ImU32 red  = IM_COL32(255, 86, 92, a);
        ImU32 dim  = IM_COL32(190, 215, 232, static_cast<int>(alpha * 190.0f));

        // Corner visor reticle brackets
        const float pad = 42.0f + (1.0f - visorOpen) * 48.0f;
        const float len = 36.0f;
        dl->AddLine(ImVec2(pad, pad), ImVec2(pad + len, pad), teal, 2.0f);
        dl->AddLine(ImVec2(pad, pad), ImVec2(pad, pad + len), teal, 2.0f);
        dl->AddLine(ImVec2(sw - pad, pad), ImVec2(sw - pad - len, pad), teal, 2.0f);
        dl->AddLine(ImVec2(sw - pad, pad), ImVec2(sw - pad, pad + len), teal, 2.0f);
        dl->AddLine(ImVec2(pad, sh - pad), ImVec2(pad + len, sh - pad), teal, 2.0f);
        dl->AddLine(ImVec2(pad, sh - pad), ImVec2(pad, sh - pad - len), teal, 2.0f);
        dl->AddLine(ImVec2(sw - pad, sh - pad), ImVec2(sw - pad - len, sh - pad), teal, 2.0f);
        dl->AddLine(ImVec2(sw - pad, sh - pad), ImVec2(sw - pad, sh - pad - len), teal, 2.0f);

        const char* statusLine = (visorOpen < 0.40f)
            ? "A.E.G.I.S. DIRECTORATE LINK DETECTED  //  OVERRIDING..."
            : "TETHER SEVERED  //  AUTONOMOUS OPTICS ONLINE";
        if (fonts.mono) ImGui::PushFont(fonts.mono);
        ImVec2 s1 = ImGui::CalcTextSize(statusLine);
        dl->AddText(ImVec2((sw - s1.x) * 0.5f, sh * 0.5f - 28.0f), (visorOpen < 0.40f) ? red : teal, statusLine);
        if (theaterLabel && theaterLabel[0]) {
            ImVec2 s2 = ImGui::CalcTextSize(theaterLabel);
            dl->AddText(ImVec2((sw - s2.x) * 0.5f, sh * 0.5f + 4.0f), dim, theaterLabel);
        }
        if (fonts.mono) ImGui::PopFont();
        (void)simTime;
    }
    ImGui::End();
}

void CutsceneUI::DrawInGameCinematicOverlay(
    float progress,
    float beatElapsed,
    int beatIdx,
    int beatCount,
    Speaker speaker,
    const char* speakerTag,
    const char* subtitle,
    bool isHostile,
    float simTime,
    const editor::UiFonts& fonts,
    bool voiceActive) const {
    const ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float sh = io.DisplaySize.y;

    // Smooth cinema letterbox bars ease in & out over the first/last 10% of the 3D sequence
    const float easeIn  = std::clamp(progress / 0.10f, 0.0f, 1.0f);
    const float easeOut = std::clamp((1.0f - progress) / 0.10f, 0.0f, 1.0f);
    const float barFrac = std::min(easeIn, easeOut);
    const float topBarH = std::max(50.0f, sh * 0.082f) * (1.0f - (1.0f - barFrac) * (1.0f - barFrac));
    const float botBarH = std::max(88.0f, sh * 0.132f) * (1.0f - (1.0f - barFrac) * (1.0f - barFrac));

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImU32 baseCol = isHostile ? IM_COL32(255, 76, 84, 255) : SpeakerColor(speaker);
    const ImU32 accent  = (baseCol & 0x00FFFFFFu) | (static_cast<ImU32>(barFrac * 240.0f) << 24u);

    // Mood-graded atmospheric edge vignette between cinema bars (gives each speaker distinct emotional tone!)
    if (barFrac > 0.10f) {
        const float pulse = isHostile ? (0.75f + 0.25f * std::sin(simTime * 4.2f)) : 0.85f;
        const int vigAlpha = static_cast<int>(barFrac * (isHostile ? 48.0f : 26.0f) * pulse);
        const ImU32 edgeCol = (baseCol & 0x00FFFFFFu) | (static_cast<ImU32>(vigAlpha) << 24u);
        const ImU32 clearCol = (baseCol & 0x00FFFFFFu);
        const float vigH = (sh - topBarH - botBarH) * 0.22f;
        dl->AddRectFilledMultiColor(ImVec2(0.0f, topBarH), ImVec2(sw, topBarH + vigH), edgeCol, edgeCol, clearCol, clearCol);
        dl->AddRectFilledMultiColor(ImVec2(0.0f, sh - botBarH - vigH), ImVec2(sw, sh - botBarH), clearCol, clearCol, edgeCol, edgeCol);
    }

    // Smooth beat-transition film cross-dissolve (eliminates jarring hard jump-cuts between camera beats!)
    if (beatIdx > 0 && beatElapsed < 0.30f) {
        float fadeA = (1.0f - beatElapsed / 0.30f);
        fadeA = fadeA * fadeA;
        dl->AddRectFilled(ImVec2(0.0f, topBarH), ImVec2(sw, sh - botBarH),
                          IM_COL32(5, 7, 12, static_cast<int>(fadeA * 185.0f)));
    }

    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, topBarH), IM_COL32(4, 6, 11, 246));
    dl->AddRectFilled(ImVec2(0.0f, sh - botBarH), ImVec2(sw, sh), IM_COL32(4, 6, 11, 248));
    dl->AddLine(ImVec2(0.0f, topBarH), ImVec2(sw, topBarH), accent, 1.6f);
    dl->AddLine(ImVec2(0.0f, sh - botBarH), ImVec2(sw, sh - botBarH), accent, 1.8f);

    if (barFrac > 0.25f) {
        const int a = static_cast<int>(barFrac * 248.0f);
        const float boxW = std::min(920.0f, sw - 72.0f);
        const float boxL = (sw - boxW) * 0.5f;
        const float barMidY = sh - botBarH * 0.5f;

        // Animated character portrait emblem + speaking halo synced to real voice playback
        if (voiceActive) {
            float haloR = 27.0f + 3.0f * std::sin(simTime * 8.5f);
            dl->AddCircle(ImVec2(boxL + 30.0f, barMidY), haloR,
                          (baseCol & 0x00FFFFFFu) | (static_cast<ImU32>(barFrac * 145.0f) << 24u), 28, 1.8f);
        }
        DrawSpeakerPortrait(dl, ImVec2(boxL + 30.0f, barMidY), 24.0f, speaker, simTime);

        // Live voice-comm audio equalizer bars beside speaker tag (ONLY animates when real voice is speaking!)
        const float txtX = boxL + 70.0f;
        if (speakerTag && speakerTag[0]) {
            if (fonts.small) ImGui::PushFont(fonts.small);
            dl->AddText(ImVec2(txtX, sh - botBarH + 14.0f), accent, speakerTag);
            ImVec2 tagSz = ImGui::CalcTextSize(speakerTag);
            const float eqX = txtX + tagSz.x + 14.0f;
            const float eqY = sh - botBarH + 21.0f;
            for (int i = 0; i < 8; ++i) {
                float bh = voiceActive
                    ? (3.0f + 9.0f * std::abs(std::sin(simTime * 11.5f + static_cast<float>(i) * 0.95f)))
                    : 2.2f;
                dl->AddRectFilled(
                    ImVec2(eqX + static_cast<float>(i) * 4.5f, eqY - bh * 0.5f),
                    ImVec2(eqX + static_cast<float>(i) * 4.5f + 2.6f, eqY + bh * 0.5f),
                    voiceActive ? accent : IM_COL32(110, 122, 140, static_cast<int>(a * 0.55f)), 1.0f);
            }
            if (fonts.small) ImGui::PopFont();
        }

        // Crisp typewriter-paced spoken character subtitle
        if (subtitle && subtitle[0]) {
            std::string fullSub(subtitle);
            size_t visChars = std::min(fullSub.size(), static_cast<size_t>(beatElapsed * 64.0f) + 14u);
            std::string shown = fullSub.substr(0, visChars);
            if (fonts.body) ImGui::PushFont(fonts.body);
            dl->AddText(fonts.body, 0.0f, ImVec2(txtX, sh - botBarH + 36.0f),
                        IM_COL32(244, 246, 250, a), shown.c_str(), nullptr, boxW - 86.0f);
            if (fonts.body) ImGui::PopFont();
        }

        // Beat progress pips on top-left cinema bar + skip prompt on top-right
        if (beatCount > 1) {
            for (int i = 0; i < beatCount; ++i) {
                ImVec2 pc(28.0f + static_cast<float>(i) * 16.0f, topBarH * 0.5f);
                ImU32 pCol = (i == beatIdx) ? accent : IM_COL32(95, 108, 128, static_cast<int>(a * 0.7f));
                dl->AddCircleFilled(pc, (i == beatIdx) ? 4.5f : 3.0f, pCol, 12);
            }
        }
        if (fonts.small) ImGui::PushFont(fonts.small);
        const char* skipTxt = "[Space / Esc] Skip Cutscene";
        ImVec2 skSz = ImGui::CalcTextSize(skipTxt);
        dl->AddText(ImVec2(sw - skSz.x - 24.0f, topBarH * 0.5f - skSz.y * 0.5f), IM_COL32(186, 198, 218, a), skipTxt);
        if (fonts.small) ImGui::PopFont();
    }
}

} // namespace primordia::story
