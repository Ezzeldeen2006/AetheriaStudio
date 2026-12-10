#include "story/CutsceneUI.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>
#include <string>

namespace primordia::story {

namespace {

ImU32 SpeakerColor(Speaker s) noexcept {
    switch (s) {
        case Speaker::Archive:    return IM_COL32(236, 196, 108, 255);
        case Speaker::AEGIS:      return IM_COL32(255, 76, 86, 255);
        case Speaker::KAI0:       return IM_COL32(72, 232, 162, 255);
        case Speaker::LUX7:       return IM_COL32(82, 218, 255, 255);
        case Speaker::Pathfinder: return IM_COL32(252, 178, 72, 255);
        default:                  return IM_COL32(220, 226, 236, 255);
    }
}

void DrawSpeakerPortrait(ImDrawList* dl, ImVec2 c, float r, Speaker sp, float t, float voiceLvl) {
    ImU32 col = SpeakerColor(sp);
    if (voiceLvl > 0.05f) {
        const float haloR = r + 3.0f + voiceLvl * 5.0f;
        const int haloA = std::clamp(static_cast<int>(voiceLvl * 165.0f), 18, 175);
        dl->AddCircle(c, haloR, (col & 0x00FFFFFFu) | (static_cast<ImU32>(haloA) << 24u), 28, 1.8f);
    }
    dl->AddCircleFilled(c, r, IM_COL32(9, 13, 21, 245), 28);
    dl->AddCircle(c, r, col, 28, 2.0f);
    float pulse = 0.78f + 0.22f * std::sin(t * 4.2f) + voiceLvl * 0.16f;

    if (sp == Speaker::AEGIS) {
        ImVec2 hex[6];
        for (int i = 0; i < 6; ++i) {
            float a = static_cast<float>(i) * 1.0471975f + t * 0.35f;
            hex[i] = ImVec2(c.x + std::cos(a) * r * 0.66f, c.y + std::sin(a) * r * 0.66f);
        }
        dl->AddPolyline(hex, 6, col, ImDrawFlags_Closed, 1.9f);
        dl->AddCircleFilled(c, std::min(r * 0.42f, r * 0.26f * pulse), IM_COL32(255, 64, 72, 255), 16);
        dl->AddLine(ImVec2(c.x - r * 0.54f, c.y), ImVec2(c.x + r * 0.54f, c.y), IM_COL32(255, 148, 148, 210), 1.5f);
    } else if (sp == Speaker::KAI0) {
        dl->AddCircleFilled(c, r * 0.50f, IM_COL32(68, 226, 152, 235), 24);
        dl->AddCircle(c, r * 0.72f, IM_COL32(110, 248, 195, static_cast<int>(std::min(255.0f, 185.0f * pulse))), 24, 1.5f);
        dl->AddCircleFilled(ImVec2(c.x - r * 0.18f, c.y - r * 0.04f), r * 0.10f, IM_COL32(10, 22, 16, 255), 10);
        dl->AddCircleFilled(ImVec2(c.x + r * 0.18f, c.y - r * 0.04f), r * 0.10f, IM_COL32(10, 22, 16, 255), 10);
    } else if (sp == Speaker::LUX7) {
        dl->AddTriangleFilled(ImVec2(c.x, c.y - r * 0.64f), ImVec2(c.x + r * 0.48f, c.y + r * 0.08f), ImVec2(c.x - r * 0.48f, c.y + r * 0.08f), IM_COL32(84, 232, 255, 242));
        dl->AddTriangleFilled(ImVec2(c.x, c.y + r * 0.64f), ImVec2(c.x - r * 0.48f, c.y + r * 0.08f), ImVec2(c.x + r * 0.48f, c.y + r * 0.08f), IM_COL32(42, 165, 225, 242));
        dl->AddCircleFilled(ImVec2(c.x - r * 0.16f, c.y - r * 0.05f), r * 0.09f, IM_COL32(10, 15, 25, 255), 10);
        dl->AddCircleFilled(ImVec2(c.x + r * 0.16f, c.y - r * 0.05f), r * 0.09f, IM_COL32(10, 15, 25, 255), 10);
    } else if (sp == Speaker::Pathfinder) {
        dl->AddCircleFilled(c, r * 0.56f, IM_COL32(48, 56, 68, 255), 20);
        dl->AddRectFilled(ImVec2(c.x - r * 0.42f, c.y - r * 0.18f), ImVec2(c.x + r * 0.42f, c.y + r * 0.16f), col, 5.0f);
    } else {
        dl->AddCircle(c, r * 0.55f, col, 20, 2.0f);
        dl->AddCircleFilled(c, r * 0.22f, col, 14);
    }
}

void DrawWaveformBars(
    ImDrawList* dl,
    ImVec2 startPos,
    int barCount,
    float maxH,
    ImU32 activeCol,
    ImU32 idleCol,
    float simTime,
    float voiceLevel,
    bool active) {
    // Symmetric speech-spectrum envelope modulated by live AudioEngine RMS amplitude
    for (int i = 0; i < barCount; ++i) {
        float norm = (barCount > 1) ? (static_cast<float>(i) / static_cast<float>(barCount - 1)) : 0.5f;
        float bell = 0.45f + 0.55f * std::sin(norm * 3.14159265f);
        float harmonic = 0.55f + 0.45f * std::abs(std::sin(simTime * (8.5f + static_cast<float>(i % 4) * 2.1f) + static_cast<float>(i) * 0.87f));
        float level = active ? std::clamp(voiceLevel * 1.15f + 0.12f, 0.08f, 1.0f) : 0.0f;
        float bh = active ? std::max(2.6f, maxH * bell * harmonic * level) : 2.2f;
        float bx = startPos.x + static_cast<float>(i) * 4.8f;
        dl->AddRectFilled(
            ImVec2(bx, startPos.y - bh * 0.5f),
            ImVec2(bx + 2.8f, startPos.y + bh * 0.5f),
            active ? activeCol : idleCol,
            1.2f);
    }
}

size_t ComputeSyncedCharCount(
    size_t totalChars,
    float elapsedSec,
    bool revealAll,
    const CutsceneAudioState& audioState) {
    if (revealAll || totalChars == 0) return totalChars;
    constexpr float kLeadIn = 0.36f;
    if (elapsedSec < kLeadIn) {
        return std::min<size_t>(totalChars, 8u);
    }
    if (audioState.audioEnabled && audioState.voiceDurationSec > 0.4f) {
        // Gently lead spoken audio by ~12% so subtitles feel effortless to read as words land
        float p = audioState.voicePlaying
            ? std::clamp(audioState.voiceProgress * 1.12f + 0.04f, 0.0f, 1.0f)
            : (elapsedSec > kLeadIn + 0.5f ? 1.0f : 0.08f);
        return std::min(totalChars, std::max<size_t>(10u, static_cast<size_t>(std::ceil(p * static_cast<float>(totalChars)))));
    }
    // Headless or muted fallback: un-rushed readable 24 chars/sec cadence
    float speakTime = std::max(0.0f, elapsedSec - kLeadIn);
    return std::min(totalChars, static_cast<size_t>(speakTime * 24.0f) + 14u);
}

} // namespace

void CutsceneUI::StartCutscene(int cutsceneId, bool isArchiveReplay) {
    cutsceneId_ = std::clamp(cutsceneId, 0, static_cast<int>(StoryManager::AllCutscenes().size()) - 1);
    isArchiveReplay_ = isArchiveReplay;
    slideIdx_ = 0;
    slideTime_ = 0.0f;
    totalTime_ = 0.0f;
    postVoiceHold_ = 0.0f;
    slideVoiceStarted_ = false;
    slideVoiceSawActive_ = false;
    revealFullText_ = false;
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
        if (!revealFullText_ && slideTime_ < 1.2f) {
            revealFullText_ = true;
            return;
        }
    }

    if (slideIdx_ + 1 < static_cast<int>(spec.slides.size())) {
        ++slideIdx_;
        slideTime_ = 0.0f;
        postVoiceHold_ = 0.0f;
        slideVoiceStarted_ = false;
        slideVoiceSawActive_ = false;
        revealFullText_ = false;
    } else if (spec.decisionAct != 0 && !isArchiveReplay_) {
        showingDecision_ = true;
        slideTime_ = 0.0f;
        postVoiceHold_ = 0.0f;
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

CutsceneActions CutsceneUI::DrawCutscene(
    float dt,
    const editor::UiFonts& fonts,
    const StoryState& state,
    const CutsceneAudioState& audioState) {
    CutsceneActions act;
    if (!active_) return act;

    const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
    slideTime_ += clampedDt;
    totalTime_ += clampedDt;

    const auto& spec = StoryManager::GetCutscene(cutsceneId_);
    if (spec.slides.empty()) {
        active_ = false;
        act.finished = true;
        return act;
    }

    const int safeIdx = std::clamp(slideIdx_, 0, static_cast<int>(spec.slides.size()) - 1);
    const auto& slide = spec.slides[static_cast<size_t>(safeIdx)];
    const bool isLast = (safeIdx + 1 >= static_cast<int>(spec.slides.size()));

    // Track real audio playback completion & dramatic breath pause for strict audio-synced progression!
    if (!showingDecision_) {
        if (audioState.audioEnabled) {
            if (audioState.voicePlaying) {
                slideVoiceSawActive_ = true;
                postVoiceHold_ = 0.0f;
            } else if (slideVoiceStarted_ && (slideVoiceSawActive_ || slideTime_ > 1.6f)) {
                postVoiceHold_ += clampedDt;
                // Natural 0.95s dramatic pause after final spoken word before auto-advancing
                if (postVoiceHold_ >= 0.95f) {
                    if (!isLast) {
                        ++slideIdx_;
                        slideTime_ = 0.0f;
                        postVoiceHold_ = 0.0f;
                        slideVoiceStarted_ = false;
                        slideVoiceSawActive_ = false;
                        revealFullText_ = false;
                        return act;
                    } else if (spec.decisionAct != 0 && !isArchiveReplay_) {
                        showingDecision_ = true;
                        slideTime_ = 0.0f;
                        postVoiceHold_ = 0.0f;
                    } else {
                        active_ = false;
                        act.finished = true;
                        return act;
                    }
                }
            }
        }
    }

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
                                 | ImGuiWindowFlags_NoScrollWithMouse
                                 | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;

    if (ImGui::Begin("##Live3DCutsceneOverlay", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 spCol = SpeakerColor(slide.speaker);
        const bool isHostile = (slide.speaker == Speaker::AEGIS);

        // Smooth cinema letterbox ease-in on cutscene open (2.35:1 widescreen frame over live 3D world!)
        const float introEase = std::clamp(totalTime_ / 0.45f, 0.0f, 1.0f);
        const float eased = 1.0f - (1.0f - introEase) * (1.0f - introEase);
        const float topBarH = std::max(56.0f, sh * 0.086f) * eased;
        const float botBarH = std::max(122.0f, sh * 0.168f) * eased;

        // Subtle atmospheric mood-graded edge vignette over the live 3D frame (leaves center 3D scene crystal clear!)
        if (!showingDecision_) {
            const float pulse = isHostile ? (0.78f + 0.22f * std::sin(totalTime_ * 3.8f)) : 0.85f;
            const int vigA = static_cast<int>((isHostile ? 54.0f : 28.0f) * pulse * eased);
            const ImU32 edgeCol = (spCol & 0x00FFFFFFu) | (static_cast<ImU32>(vigA) << 24u);
            const ImU32 clearCol = (spCol & 0x00FFFFFFu);
            const float vigH = std::max(36.0f, (sh - topBarH - botBarH) * 0.18f);
            dl->AddRectFilledMultiColor(ImVec2(0.0f, topBarH), ImVec2(sw, topBarH + vigH), edgeCol, edgeCol, clearCol, clearCol);
            dl->AddRectFilledMultiColor(ImVec2(0.0f, sh - botBarH - vigH), ImVec2(sw, sh - botBarH), clearCol, clearCol, edgeCol, edgeCol);
        }

        // Smooth 0.42s film cross-dissolve between live 3D camera cuts!
        if (!showingDecision_ && slideTime_ < 0.42f) {
            float fa = 1.0f - (slideTime_ / 0.42f);
            fa = fa * fa;
            dl->AddRectFilled(ImVec2(0.0f, topBarH), ImVec2(sw, sh - botBarH),
                              IM_COL32(4, 6, 11, static_cast<int>(fa * 225.0f)));
        }

        // Solid cinema letterbox bars with crisp speaker-colored hairline rules
        dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, topBarH), IM_COL32(4, 6, 11, 246));
        dl->AddRectFilled(ImVec2(0.0f, sh - botBarH), ImVec2(sw, sh), IM_COL32(4, 6, 11, 250));
        dl->AddLine(ImVec2(0.0f, topBarH), ImVec2(sw, topBarH), (spCol & 0x00FFFFFFu) | (205u << 24u), 1.5f);
        dl->AddLine(ImVec2(0.0f, sh - botBarH), ImVec2(sw, sh - botBarH), (spCol & 0x00FFFFFFu) | (220u << 24u), 1.7f);

        // Top Bar: Act Label + Slide Pips (left), Cutscene Title (center), Skip [Esc] (right)
        if (eased > 0.35f) {
            const float topMidY = topBarH * 0.5f;
            if (fonts.small) ImGui::PushFont(fonts.small);
            dl->AddText(ImVec2(24.0f, topMidY - 14.0f), spCol, spec.actLabel.c_str());
            if (fonts.small) ImGui::PopFont();

            for (int i = 0; i < static_cast<int>(spec.slides.size()); ++i) {
                ImVec2 pc(30.0f + static_cast<float>(i) * 16.0f, topMidY + 11.0f);
                bool cur = (!showingDecision_ && i == safeIdx);
                bool done = (showingDecision_ || i < safeIdx);
                ImU32 pCol = cur ? spCol : (done ? IM_COL32(142, 168, 194, 215) : IM_COL32(62, 72, 92, 180));
                dl->AddCircleFilled(pc, cur ? 4.5f : 3.0f, pCol, 12);
            }

            if (fonts.heading) ImGui::PushFont(fonts.heading);
            ImVec2 tsz = ImGui::CalcTextSize(spec.title.c_str());
            if (sw >= 820.0f) {
                dl->AddText(ImVec2((sw - tsz.x) * 0.5f, topMidY - tsz.y * 0.5f), IM_COL32(244, 240, 230, 252), spec.title.c_str());
            }
            if (fonts.heading) ImGui::PopFont();

            // Clickable Skip button top-right
            ImGui::SetCursorScreenPos(ImVec2(sw - 128.0f, topMidY - 14.0f));
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24, 30, 44, 224));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(46, 56, 78, 244));
            if (ImGui::Button("Skip [Esc]", ImVec2(106.0f, 28.0f))) {
                active_ = false;
                act.skipped = true;
                act.finished = true;
            }
            ImGui::PopStyleColor(2);
        }

        // Bottom Bar: Minimal Sci-Fi Comms Indicator + Live Audio Waveform + Synchronized Subtitles
        if (!showingDecision_ && eased > 0.35f) {
            const float boxW = std::min(1040.0f, sw - 48.0f);
            const float boxL = (sw - boxW) * 0.5f;
            const float boxR = boxL + boxW;
            const float barTop = sh - botBarH;
            const float midY = barTop + botBarH * 0.5f;

            const bool waveActive = audioState.audioEnabled
                ? audioState.voicePlaying
                : (slideTime_ >= 0.36f && slideTime_ < 6.0f);
            const float liveLvl = audioState.audioEnabled
                ? audioState.voiceLevel
                : (waveActive ? (0.45f + 0.30f * std::abs(std::sin(totalTime_ * 5.2f))) : 0.0f);

            // Speaker portrait crest on left
            DrawSpeakerPortrait(dl, ImVec2(boxL + 34.0f, midY), 26.0f, slide.speaker, totalTime_, liveLvl);

            // Minimal sci-fi comms header: Speaker Tag + Live Audio Waveform + Headline badge
            const float txtX = boxL + 76.0f;
            float headerY = barTop + 14.0f;
            if (fonts.small) ImGui::PushFont(fonts.small);
            dl->AddText(ImVec2(txtX, headerY), spCol, slide.speakerTag.c_str());
            ImVec2 tagSz = ImGui::CalcTextSize(slide.speakerTag.c_str());

            const float waveX = txtX + tagSz.x + 14.0f;
            DrawWaveformBars(
                dl, ImVec2(waveX, headerY + tagSz.y * 0.5f), 12, 13.0f,
                spCol, IM_COL32(82, 94, 114, 150), totalTime_, liveLvl, waveActive);

            const float headX = waveX + 12.0f * 4.8f + 14.0f;
            if (headX + 140.0f < boxR - 172.0f) {
                dl->AddText(ImVec2(headX, headerY), IM_COL32(174, 186, 206, 220), slide.headline.c_str());
            }
            if (fonts.small) ImGui::PopFont();

            // Clean, high-contrast synchronized subtitle text
            const size_t visChars = ComputeSyncedCharCount(slide.text.size(), slideTime_, revealFullText_, audioState);
            std::string shown = slide.text.substr(0, visChars);

            const float subW = std::max(240.0f, (boxR - 182.0f) - txtX);
            ImVec2 pill0(txtX - 8.0f, barTop + 36.0f);
            ImVec2 pill1(txtX + subW + 8.0f, sh - 12.0f);
            dl->AddRectFilled(pill0, pill1, IM_COL32(9, 13, 22, 206), 7.0f);
            dl->AddRect(pill0, pill1, (spCol & 0x00FFFFFFu) | (55u << 24u), 7.0f, 0, 1.0f);

            if (fonts.body) ImGui::PushFont(fonts.body);
            dl->AddText(fonts.body, 0.0f, ImVec2(txtX + 1.0f, barTop + 44.0f + 1.2f),
                        IM_COL32(0, 0, 0, 220), shown.c_str(), nullptr, subW - 4.0f);
            dl->AddText(fonts.body, 0.0f, ImVec2(txtX, barTop + 44.0f),
                        IM_COL32(246, 248, 252, 255), shown.c_str(), nullptr, subW - 4.0f);
            if (fonts.body) ImGui::PopFont();

            // Subtle audio-progress bar along bottom of subtitle pill
            if (audioState.audioEnabled && audioState.voiceDurationSec > 0.2f) {
                float prog = audioState.voicePlaying ? audioState.voiceProgress : (slideVoiceStarted_ ? 1.0f : 0.0f);
                dl->AddRectFilled(
                    ImVec2(pill0.x + 2.0f, pill1.y - 3.0f),
                    ImVec2(pill0.x + 2.0f + (pill1.x - pill0.x - 4.0f) * std::clamp(prog, 0.0f, 1.0f), pill1.y - 1.0f),
                    (spCol & 0x00FFFFFFu) | (165u << 24u), 1.0f);
            }

            // Right-side Next / Continue button
            const char* btnLbl = isLast
                ? ((spec.decisionAct != 0 && !isArchiveReplay_) ? "DECISION [Space]" : "CONTINUE [Space]")
                : "NEXT [Space]";
            ImGui::SetCursorScreenPos(ImVec2(boxR - 166.0f, midY - 16.0f));
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(20, 148, 102, 236));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(36, 192, 134, 252));
            if (ImGui::Button(btnLbl, ImVec2(166.0f, 34.0f))) {
                AdvanceOrFinish();
            }
            ImGui::PopStyleColor(2);
        } else if (showingDecision_) {
            // Centered glassmorphic Strategic Command Decision over live orbiting 3D theater!
            dl->AddRectFilled(ImVec2(0.0f, topBarH), ImVec2(sw, sh - botBarH), IM_COL32(4, 7, 14, 152));

            const float panW = std::min(920.0f, sw - 56.0f);
            const float panH = std::min(286.0f, sh - topBarH - botBarH - 36.0f);
            ImVec2 bp0((sw - panW) * 0.5f, topBarH + ((sh - topBarH - botBarH) - panH) * 0.5f);
            ImVec2 bp1(bp0.x + panW, bp0.y + panH);
            dl->AddRectFilled(bp0, bp1, IM_COL32(10, 14, 24, 242), 12.0f);
            dl->AddRect(bp0, bp1, IM_COL32(240, 202, 114, 235), 12.0f, 0, 1.8f);

            const bool isAct1 = (spec.decisionAct == 1);
            const char* title = isAct1
                ? "ACT I COMMAND DECISION  -  ALLOCATE RESERVE CAPACITOR"
                : "ACT II COMMAND DECISION  -  FINAL COUNTER-DIRECTIVE";
            if (fonts.heading) ImGui::PushFont(fonts.heading);
            ImVec2 tsz2 = ImGui::CalcTextSize(title);
            dl->AddText(ImVec2((bp0.x + bp1.x - tsz2.x) * 0.5f, bp0.y + 16.0f), IM_COL32(248, 214, 118, 255), title);
            if (fonts.heading) ImGui::PopFont();

            const float cw = (panW - 48.0f) * 0.5f;
            const float ch = panH - 72.0f;
            const int curChoice = isAct1 ? state.act1Choice : state.act2Choice;

            auto drawChoiceCard = [&](int choiceIdx, ImVec2 cp0, const char* head, const char* tag, const char* desc, ImU32 cCol) {
                ImVec2 cp1(cp0.x + cw, cp0.y + ch);
                bool picked = (curChoice == choiceIdx);
                dl->AddRectFilled(cp0, cp1, picked ? IM_COL32(22, 46, 40, 245) : IM_COL32(15, 21, 34, 240), 9.0f);
                dl->AddRect(cp0, cp1, cCol, 9.0f, 0, picked ? 2.6f : 1.5f);
                if (fonts.heading) ImGui::PushFont(fonts.heading);
                dl->AddText(ImVec2(cp0.x + 16.0f, cp0.y + 14.0f), cCol, head);
                if (fonts.heading) ImGui::PopFont();
                if (fonts.small) ImGui::PushFont(fonts.small);
                dl->AddText(ImVec2(cp0.x + 16.0f, cp0.y + 42.0f), IM_COL32(236, 200, 114, 255), tag);
                dl->AddText(fonts.small, 0.0f, ImVec2(cp0.x + 16.0f, cp0.y + 66.0f), IM_COL32(222, 230, 242, 255), desc, nullptr, cw - 32.0f);
                if (fonts.small) ImGui::PopFont();

                ImGui::SetCursorScreenPos(ImVec2(cp0.x + 16.0f, cp1.y - 44.0f));
                ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24, 152, 108, 242));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(40, 192, 138, 255));
                std::string btnId = std::string(picked ? "KEEP DIRECTIVE##c" : "AUTHORIZE DIRECTIVE##c") + std::to_string(choiceIdx);
                if (ImGui::Button(btnId.c_str(), ImVec2(cw - 32.0f, 32.0f))) {
                    act.decisionAct = spec.decisionAct;
                    act.decisionChoice = choiceIdx;
                    act.finished = true;
                    active_ = false;
                }
                ImGui::PopStyleColor(2);
            };

            if (isAct1) {
                drawChoiceCard(1, ImVec2(bp0.x + 16.0f, bp0.y + 54.0f),
                    "SHIELD VERIDIA (SURFACE)",
                    "PRIMORDIA BONUS  |  COLONY DEFENSE",
                    "Route orbital capacitor reserves to KAI-0 on the surface: grants +1 Tectonic Uplift and +1 Cryo-Lock charge at the start of every PRIMORDIA mission.",
                    IM_COL32(72, 232, 162, 255));
                drawChoiceCard(2, ImVec2(bp0.x + 32.0f + cw, bp0.y + 54.0f),
                    "OVERCLOCK PRISM FOUNDRY (ORBIT)",
                    "HELIOCLAST BONUS  |  OPTICAL OFFENSE",
                    "Divert capacitor wattage into LUX-7's emitter ring: grants +120 starting Lumens and +15% longer Solar Flare bursts in every HELIOCLAST arena.",
                    IM_COL32(82, 218, 255, 255));
            } else {
                drawChoiceCard(1, ImVec2(bp0.x + 16.0f, bp0.y + 54.0f),
                    "STABILIZE PLANETARY MANTLE",
                    "PRIMORDIA BONUS  |  THERMAL QUENCH",
                    "Reinforce surface cryo-emitters: grants +1 Petrify & +1 Rainstorm charge plus faster colony outpost repairs across all surface missions.",
                    IM_COL32(72, 232, 162, 255));
                drawChoiceCard(2, ImVec2(bp0.x + 32.0f + cw, bp0.y + 54.0f),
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
    bool& outDismissed,
    float voiceLevel) const {
    outDismissed = false;
    if (!msg) return;

    const ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float enterT = std::clamp(msg->age / 0.25f, 0.0f, 1.0f);
    const float exitT = std::clamp((msg->duration - msg->age) / 0.30f, 0.0f, 1.0f);
    const float slide = std::min(enterT, exitT);
    const float ease = 1.0f - (1.0f - slide) * (1.0f - slide);

    const float cw = std::min(368.0f, sw * 0.30f);
    const float ch = 94.0f;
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
        ImU32 bgCol = (msg->speaker == Speaker::AEGIS) ? IM_COL32(28, 10, 14, 238) : IM_COL32(10, 16, 26, 238);
        dl->AddRectFilled(p0, p1, bgCol, 9.0f);
        dl->AddRect(p0, p1, col, 9.0f, 0, msg->urgent ? 2.2f : 1.5f);

        const float waveLvl = (voiceLevel > 0.03f) ? voiceLevel : (0.28f + 0.16f * std::abs(std::sin(simTime * 5.0f)));
        DrawWaveformBars(
            dl, ImVec2(p1.x - 86.0f, p0.y + 18.0f), 10, 11.0f,
            col, IM_COL32(90, 102, 120, 140), simTime, waveLvl, true);

        DrawSpeakerPortrait(dl, ImVec2(p0.x + 32.0f, p0.y + ch * 0.5f), 22.0f, msg->speaker, simTime, voiceLevel);

        if (fonts.small) ImGui::PushFont(fonts.small);
        dl->AddText(ImVec2(p0.x + 62.0f, p0.y + 9.0f), col, msg->title.c_str());
        dl->AddText(fonts.small, 0.0f, ImVec2(p0.x + 62.0f, p0.y + 29.0f), IM_COL32(230, 238, 248, 255),
                    msg->body.c_str(), nullptr, cw - 76.0f);
        if (fonts.small) ImGui::PopFont();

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

bool CutsceneUI::DrawInGameCinematicOverlay(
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
    const CutsceneAudioState& audioState) const {
    bool skipRequested = false;
    const ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float sh = io.DisplaySize.y;

    const float easeIn  = std::clamp(progress / 0.08f, 0.0f, 1.0f);
    const float easeOut = std::clamp((1.0f - progress) / 0.08f, 0.0f, 1.0f);
    const float barFrac = std::min(easeIn, easeOut);
    const float easedBar = 1.0f - (1.0f - barFrac) * (1.0f - barFrac);
    const float topBarH = std::max(52.0f, sh * 0.082f) * easedBar;
    const float botBarH = std::max(106.0f, sh * 0.148f) * easedBar;

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
                                 | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar
                                 | ImGuiWindowFlags_NoScrollWithMouse
                                 | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
    if (ImGui::Begin("##InGame3DCinematic", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 baseCol = isHostile ? IM_COL32(255, 76, 84, 255) : SpeakerColor(speaker);
        const ImU32 accent  = (baseCol & 0x00FFFFFFu) | (static_cast<ImU32>(barFrac * 242.0f) << 24u);

        if (barFrac > 0.10f) {
            const float pulse = isHostile ? (0.76f + 0.24f * std::sin(simTime * 4.0f)) : 0.85f;
            const int vigAlpha = static_cast<int>(barFrac * (isHostile ? 48.0f : 24.0f) * pulse);
            const ImU32 edgeCol = (baseCol & 0x00FFFFFFu) | (static_cast<ImU32>(vigAlpha) << 24u);
            const ImU32 clearCol = (baseCol & 0x00FFFFFFu);
            const float vigH = (sh - topBarH - botBarH) * 0.20f;
            dl->AddRectFilledMultiColor(ImVec2(0.0f, topBarH), ImVec2(sw, topBarH + vigH), edgeCol, edgeCol, clearCol, clearCol);
            dl->AddRectFilledMultiColor(ImVec2(0.0f, sh - botBarH - vigH), ImVec2(sw, sh - botBarH), clearCol, clearCol, edgeCol, edgeCol);
        }

        if (beatIdx > 0 && beatElapsed < 0.34f) {
            float fadeA = 1.0f - (beatElapsed / 0.34f);
            fadeA = fadeA * fadeA;
            dl->AddRectFilled(ImVec2(0.0f, topBarH), ImVec2(sw, sh - botBarH),
                              IM_COL32(5, 7, 12, static_cast<int>(fadeA * 195.0f)));
        }

        dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, topBarH), IM_COL32(4, 6, 11, 246));
        dl->AddRectFilled(ImVec2(0.0f, sh - botBarH), ImVec2(sw, sh), IM_COL32(4, 6, 11, 248));
        dl->AddLine(ImVec2(0.0f, topBarH), ImVec2(sw, topBarH), accent, 1.5f);
        dl->AddLine(ImVec2(0.0f, sh - botBarH), ImVec2(sw, sh - botBarH), accent, 1.7f);

        if (barFrac > 0.25f) {
            const int a = static_cast<int>(barFrac * 250.0f);
            const float boxW = std::min(960.0f, sw - 64.0f);
            const float boxL = (sw - boxW) * 0.5f;
            const float barMidY = sh - botBarH * 0.5f;

            const bool waveActive = audioState.audioEnabled
                ? audioState.voicePlaying
                : (beatElapsed >= 0.36f);
            const float liveLvl = audioState.audioEnabled
                ? audioState.voiceLevel
                : (waveActive ? (0.45f + 0.28f * std::abs(std::sin(simTime * 5.0f))) : 0.0f);

            DrawSpeakerPortrait(dl, ImVec2(boxL + 30.0f, barMidY), 24.0f, speaker, simTime, liveLvl);

            const float txtX = boxL + 72.0f;
            if (speakerTag && speakerTag[0]) {
                if (fonts.small) ImGui::PushFont(fonts.small);
                dl->AddText(ImVec2(txtX, sh - botBarH + 14.0f), accent, speakerTag);
                ImVec2 tagSz = ImGui::CalcTextSize(speakerTag);
                DrawWaveformBars(
                    dl, ImVec2(txtX + tagSz.x + 14.0f, sh - botBarH + 21.0f), 10, 12.0f,
                    accent, IM_COL32(102, 114, 134, static_cast<int>(a * 0.55f)),
                    simTime, liveLvl, waveActive);
                if (fonts.small) ImGui::PopFont();
            }

            if (subtitle && subtitle[0]) {
                std::string fullSub(subtitle);
                size_t visChars = ComputeSyncedCharCount(fullSub.size(), beatElapsed, false, audioState);
                std::string shown = fullSub.substr(0, visChars);
                const float subW = boxW - 86.0f;
                ImVec2 pill0(txtX - 8.0f, sh - botBarH + 34.0f);
                ImVec2 pill1(txtX + subW + 4.0f, sh - 10.0f);
                dl->AddRectFilled(pill0, pill1, IM_COL32(9, 13, 22, 198), 6.0f);
                if (fonts.body) ImGui::PushFont(fonts.body);
                dl->AddText(fonts.body, 0.0f, ImVec2(txtX + 1.0f, sh - botBarH + 41.2f),
                            IM_COL32(0, 0, 0, static_cast<int>(a * 0.85f)), shown.c_str(), nullptr, subW - 6.0f);
                dl->AddText(fonts.body, 0.0f, ImVec2(txtX, sh - botBarH + 40.0f),
                            IM_COL32(246, 248, 252, a), shown.c_str(), nullptr, subW - 6.0f);
                if (fonts.body) ImGui::PopFont();
            }

            if (beatCount > 1) {
                for (int i = 0; i < beatCount; ++i) {
                    ImVec2 pc(28.0f + static_cast<float>(i) * 16.0f, topBarH * 0.5f);
                    ImU32 pCol = (i == beatIdx) ? accent : IM_COL32(95, 108, 128, static_cast<int>(a * 0.7f));
                    dl->AddCircleFilled(pc, (i == beatIdx) ? 4.5f : 3.0f, pCol, 12);
                }
            }

            // Clickable Skip button top-right alongside [Space / Esc] prompt
            ImGui::SetCursorScreenPos(ImVec2(sw - 178.0f, topBarH * 0.5f - 13.0f));
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24, 30, 44, 220));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(46, 56, 78, 244));
            if (ImGui::Button("Skip [Space / Esc]", ImVec2(156.0f, 26.0f))) {
                skipRequested = true;
            }
            ImGui::PopStyleColor(2);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return skipRequested;
}

} // namespace primordia::story
