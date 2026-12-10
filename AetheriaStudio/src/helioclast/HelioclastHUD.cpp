#include "helioclast/HelioclastHUD.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace primordia::helioclast {

namespace {

constexpr float kPi = 3.14159265f;

namespace pal {
    constexpr ImU32 ObsidianBot   = IM_COL32(10, 11, 16, 240);
    constexpr ImU32 BronzeFrame   = IM_COL32(204, 162, 88, 190);
    constexpr ImU32 BronzeBright  = IM_COL32(242, 202, 120, 248);
    constexpr ImU32 BronzeDim     = IM_COL32(124, 100, 62, 165);
    constexpr ImU32 IvoryText     = IM_COL32(246, 240, 226, 250);
    constexpr ImU32 MutedStone    = IM_COL32(168, 168, 174, 225);
    constexpr ImU32 LagoonTeal    = IM_COL32(56, 212, 228, 255);
    constexpr ImU32 SolarGold     = IM_COL32(255, 196, 64, 255);
    constexpr ImU32 Emerald       = IM_COL32(72, 224, 146, 255);
    constexpr ImU32 Crimson       = IM_COL32(255, 78, 62, 255);
    constexpr ImU32 PlasmaViolet  = IM_COL32(215, 92, 255, 255);
}

ImVec2 CalcFontSize(ImFont* font, const char* text) {
    if (font) ImGui::PushFont(font);
    ImVec2 sz = ImGui::CalcTextSize(text);
    if (font) ImGui::PopFont();
    return sz;
}

void DrawFontText(ImDrawList* dl, ImFont* font, ImVec2 pos, ImU32 col, const char* text, bool shadow = true) {
    if (font) ImGui::PushFont(font);
    if (shadow) {
        int colA = static_cast<int>((col >> 24) & 0xFFu);
        int shA = (colA * 220) / 255;
        if (shA > 4) {
            dl->AddText(ImVec2(pos.x + 1.2f, pos.y + 1.5f), IM_COL32(4, 5, 8, shA), text);
        }
    }
    dl->AddText(pos, col, text);
    if (font) ImGui::PopFont();
}

void DrawFontCentered(ImDrawList* dl, ImFont* font, ImVec2 center, ImU32 col, const char* text) {
    ImVec2 sz = CalcFontSize(font, text);
    DrawFontText(dl, font, ImVec2(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), col, text);
}

void BuildChamfer(ImVec2 p0, ImVec2 p1, float c, ImVec2 out[8]) {
    c = std::min({c, (p1.x - p0.x) * 0.35f, (p1.y - p0.y) * 0.35f});
    out[0] = {p0.x + c, p0.y}; out[1] = {p1.x - c, p0.y};
    out[2] = {p1.x, p0.y + c}; out[3] = {p1.x, p1.y - c};
    out[4] = {p1.x - c, p1.y}; out[5] = {p0.x + c, p1.y};
    out[6] = {p0.x, p1.y - c}; out[7] = {p0.x, p0.y + c};
}

void DrawPanel(ImDrawList* dl, ImVec2 p0, ImVec2 p1, ImU32 borderCol = pal::BronzeFrame, float ch = 8.0f, int alpha = 236) {
    ImVec2 pts[8];
    BuildChamfer(p0, p1, ch, pts);
    dl->AddConvexPolyFilled(pts, 8, (pal::ObsidianBot & 0x00FFFFFFu) | (static_cast<ImU32>(alpha) << 24));
    dl->AddRectFilledMultiColor(
        ImVec2(p0.x + ch * 0.5f, p0.y + 1.0f),
        ImVec2(p1.x - ch * 0.5f, p0.y + (p1.y - p0.y) * 0.5f),
        IM_COL32(28, 30, 42, (alpha * 185) / 255),
        IM_COL32(28, 30, 42, (alpha * 185) / 255),
        IM_COL32(10, 11, 16, 0), IM_COL32(10, 11, 16, 0));
    dl->AddPolyline(pts, 8, borderCol, ImDrawFlags_Closed, 1.4f);
}

bool DrawBtn(const char* id, ImVec2 pos, ImVec2 sz, const char* lbl, ImU32 acc, bool primary, ImFont* font, ImDrawList* dl, bool disabled = false) {
    ImGui::SetCursorScreenPos(pos);
    bool clk = ImGui::InvisibleButton(id, sz);
    bool hov = !disabled && ImGui::IsItemHovered();
    ImVec2 p1(pos.x + sz.x, pos.y + sz.y);
    ImU32 bg = disabled
        ? IM_COL32(16, 18, 24, 180)
        : (primary
            ? (hov ? IM_COL32(24, 198, 124, 245) : IM_COL32(16, 154, 96, 236))
            : (hov ? IM_COL32(44, 48, 62, 242) : IM_COL32(22, 24, 32, 228)));
    ImVec2 pts[8];
    BuildChamfer(pos, p1, 5.0f, pts);
    dl->AddConvexPolyFilled(pts, 8, bg);
    dl->AddPolyline(pts, 8, disabled ? IM_COL32(58, 62, 74, 140) : (hov ? acc : (primary ? pal::Emerald : pal::BronzeDim)), ImDrawFlags_Closed, hov ? 1.8f : 1.1f);
    DrawFontCentered(dl, font, ImVec2(pos.x + sz.x * 0.5f, pos.y + sz.y * 0.5f), disabled ? IM_COL32(124, 128, 138, 180) : pal::IvoryText, lbl);
    return !disabled && clk;
}

bool ProjectWorld(const glm::vec3& wp, const glm::mat4& vp, float sw, float sh, ImVec2& out) {
    glm::vec4 clip = vp * glm::vec4(wp, 1.0f);
    if (clip.w <= 0.1f) return false;
    glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.x < -1.05f || ndc.x > 1.05f || ndc.y < -1.05f || ndc.y > 1.05f || ndc.z < -1.0f || ndc.z > 1.0f) return false;
    out.x = (ndc.x * 0.5f + 0.5f) * sw;
    out.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * sh;
    return true;
}

void DrawConstructGlyph(ImDrawList* dl, ImVec2 c, float r, ConstructKind kind, ImU32 col) {
    if (kind == ConstructKind::HeliostatMirror) {
        dl->AddLine(ImVec2(c.x - r * 0.8f, c.y + r * 0.5f), ImVec2(c.x + r * 0.8f, c.y - r * 0.5f), col, 2.8f);
        dl->AddCircleFilled(c, r * 0.25f, col);
    } else if (kind == ConstructKind::DispersionPrism) {
        dl->AddTriangle(ImVec2(c.x, c.y - r * 0.85f), ImVec2(c.x + r * 0.8f, c.y + r * 0.65f), ImVec2(c.x - r * 0.8f, c.y + r * 0.65f), col, 2.0f);
    } else if (kind == ConstructKind::FresnelCondenser) {
        dl->AddCircle(c, r * 0.72f, col, 16, 1.8f);
        dl->AddCircleFilled(c, r * 0.30f, col);
    } else if (kind == ConstructKind::PhotoCollector) {
        dl->AddRect(ImVec2(c.x - r * 0.75f, c.y - r * 0.55f), ImVec2(c.x + r * 0.75f, c.y + r * 0.55f), col, 2.0f, 0, 1.8f);
        dl->AddLine(ImVec2(c.x - r * 0.75f, c.y), ImVec2(c.x + r * 0.75f, c.y), col, 1.3f);
    } else if (kind == ConstructKind::DiffractionAmp) {
        for (int k = -1; k <= 1; ++k) {
            dl->AddLine(ImVec2(c.x - r * 0.6f, c.y), ImVec2(c.x + r * 0.8f, c.y + static_cast<float>(k) * r * 0.55f), col, 1.8f);
        }
    } else {
        dl->AddCircleFilled(c, r * 0.42f, col);
        dl->AddCircle(c, r * 0.82f, col, 18, 1.6f);
    }
}

} // namespace

HelioHudActions HelioclastHUD::Draw(
    const HelioclastSim& sim,
    const Camera& camera,
    RenderConfig& config,
    const TimeStep& timeStep,
    const editor::UiFonts& fonts,
    int activePlacementKind,
    bool showAiOverlay,
    PlacementStatus ghostStatus,
    glm::vec2 ghostPosXZ,
    bool ghostHovered,
    bool showHelpModal,
    bool showHud,
    bool canAdvanceToAct3) const {
    HelioHudActions actions;
    if (!showHud || config.inspectorOpen) return actions;

    // Track Lumens delta flash
    if (lastLumens_ < 0) lastLumens_ = sim.Lumens();
    if (!sim.IsSandbox() && sim.Lumens() != lastLumens_) {
        lumenDelta_ = sim.Lumens() - lastLumens_;
        lumenDeltaTimer_ = 1.4f;
        lastLumens_ = sim.Lumens();
    } else if (sim.IsSandbox()) {
        lastLumens_ = sim.Lumens();
    }
    if (lumenDeltaTimer_ > 0.0f) {
        lumenDeltaTimer_ = std::max(0.0f, lumenDeltaTimer_ - static_cast<float>(timeStep.LastRawDt()));
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float sw = vp->Size.x;
    const float sh = vp->Size.y;
    const float rawDt = static_cast<float>(timeStep.LastRawDt());

    // Strict modal isolation: when Pause/Victory/Defeat, Help, or Relic Draft is open,
    // render ONLY that modal cleanly (never draw active HUD, badges, or tooltips underneath).
    if (sim.Mode() != HelioMode::Playing) {
        showAudioPopover_ = false;
        relicWasOpen_ = false;
        relicRevealAge_ = 0.0f;

        const bool showAct3Btn = canAdvanceToAct3 && !sim.IsSandbox()
            && (sim.Mode() == HelioMode::Victory || sim.Mode() == HelioMode::Paused);
        const float mW = 452.0f;
        const float mH = showAct3Btn ? 294.0f : 250.0f;
        ImVec2 mp0((sw - mW) * 0.5f, (sh - mH) * 0.5f);
        ImVec2 mp1(mp0.x + mW, mp0.y + mH);
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##HelioEndModal", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, sh), IM_COL32(4, 6, 12, 162));
            ImU32 acc = (sim.Mode() == HelioMode::Victory) ? pal::Emerald
                      : ((sim.Mode() == HelioMode::Defeat) ? pal::Crimson : pal::BronzeBright);
            DrawPanel(dl, mp0, mp1, acc, 12.0f, 248);
            const char* ttl = (sim.Mode() == HelioMode::Victory) ? "ECLIPSE SHATTERED!"
                            : ((sim.Mode() == HelioMode::Defeat) ? "SOLAR HEART EXTINGUISHED" : "FOUNDRY PAUSED");
            DrawFontCentered(dl, fonts.heading, ImVec2(sw * 0.5f, mp0.y + 42.0f), acc, ttl);
            char st[96];
            std::snprintf(st, sizeof(st), "Wave %d  |  Alchemy Combos: %d  |  Bosses: %d",
                          sim.Wave(), sim.ThermalShocksTotal(), sim.BossesDefeated());
            DrawFontCentered(dl, fonts.body, ImVec2(sw * 0.5f, mp0.y + 92.0f), pal::IvoryText, st);

            float btnY = mp0.y + 134.0f;
            if (showAct3Btn) {
                if (DrawBtn("##HAct3", ImVec2(mp0.x + 56.0f, btnY), ImVec2(mW - 112.0f, 36.0f),
                            "ADVANCE TO ACT III: VERIDIA (L06)", pal::SolarGold, true, fonts.body, dl)) {
                    actions.returnToAct3 = true;
                }
                btnY += 44.0f;
            }
            if (sim.Mode() == HelioMode::Paused) {
                if (DrawBtn("##HRes", ImVec2(mp0.x + 56.0f, btnY), ImVec2(mW - 112.0f, 36.0f),
                            "Resume Foundry [Esc]", pal::Emerald, !showAct3Btn, fonts.body, dl)) {
                    actions.togglePauseModal = true;
                }
            } else if (sim.Mode() == HelioMode::Victory) {
                if (DrawBtn("##HEndless", ImVec2(mp0.x + 56.0f, btnY), ImVec2(mW - 112.0f, 36.0f),
                            "Continue Endless Mode", pal::PlasmaViolet, !showAct3Btn, fonts.body, dl)) {
                    actions.continueEndless = true;
                }
            }
            float rowY = mp1.y - 54.0f;
            float halfW = (mW - 124.0f) * 0.5f;
            if (DrawBtn("##HRst", ImVec2(mp0.x + 56.0f, rowY), ImVec2(halfW, 36.0f), "Restart Arena", pal::BronzeBright, false, fonts.small, dl)) {
                actions.restartGame = true;
            }
            if (DrawBtn("##HSwG", ImVec2(mp0.x + 68.0f + halfW, rowY), ImVec2(halfW, 36.0f), "Switch Game", pal::LagoonTeal, false, fonts.small, dl)) {
                actions.returnToHub = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        return actions;
    }

    if (showHelpModal) {
        showAudioPopover_ = false;
        const float hw = std::min(740.0f, sw - 48.0f);
        const float hh = std::min(430.0f, sh - 60.0f);
        ImVec2 hp0((sw - hw) * 0.5f, (sh - hh) * 0.5f);
        ImVec2 hp1(hp0.x + hw, hp0.y + hh);
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##HelioHelpModal", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, sh), IM_COL32(4, 6, 12, 162));
            DrawPanel(dl, hp0, hp1, pal::LagoonTeal, 12.0f, 248);
            DrawFontText(dl, fonts.heading, ImVec2(hp0.x + 22.0f, hp0.y + 16.0f), pal::SolarGold, "HELIOCLAST  -  OPTICAL FOUNDRY GUIDE");
            if (DrawBtn("##HHelpClose", ImVec2(hp1.x - 110.0f, hp0.y + 14.0f), ImVec2(92.0f, 28.0f), "Close [H]", pal::BronzeFrame, false, fonts.small, dl)) {
                actions.toggleHelpModal = true;
            }
            dl->AddLine(ImVec2(hp0.x + 22.0f, hp0.y + 52.0f), ImVec2(hp1.x - 22.0f, hp0.y + 52.0f), pal::BronzeDim, 1.2f);

            ImGui::SetCursorScreenPos(ImVec2(hp0.x + 22.0f, hp0.y + 62.0f));
            ImGui::BeginChild("##HelioHelpBody", ImVec2(hw - 44.0f, hh - 122.0f), false);
            if (ImGui::BeginTable("##HelioHelpTbl", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextColumn();
                ImGui::TextColored(ImVec4(0.35f, 0.88f, 0.94f, 1.0f), "CONTROLS & CAMERA");
                ImGui::BulletText("[1-6]            Select Construct to build");
                ImGui::BulletText("Left-Click       Place / Select / Drag Tower");
                ImGui::BulletText("Gold Orb / Q,E   Aim laser or rotate construct");
                ImGui::BulletText("Right-Click      Cancel build / Orbit camera");
                ImGui::BulletText("WASD / Scroll    Pan & Zoom observatory");
                ImGui::BulletText("[Enter] / [Del]  Send Next Wave / Sell Tower");
                ImGui::BulletText("[B] / [Tab]      AI Vision / 3D Dev Inspector");
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.98f, 0.78f, 0.35f, 1.0f), "COMMANDER ABILITIES");
                ImGui::BulletText("[Space] Solar Flare   2.4x laser power (6s)");
                ImGui::BulletText("[F]     Chromatic Nova Arena-wide blast + slow");
                ImGui::BulletText("[G]     Orbital Strike 240 dmg + Armor Melt");

                ImGui::TableNextColumn();
                ImGui::TextColored(ImVec4(0.85f, 0.45f, 1.0f, 1.0f), "CROSS-BEAM OPTICAL ALCHEMY");
                ImGui::BulletText("RED + BLUE   Thermal-Shock (heavy burst + slow)");
                ImGui::BulletText("RED + GREEN  Harmonic Melt (1.85x dmg taken)");
                ImGui::BulletText("GREEN + BLUE Cryo Shatter (3.5s deep freeze)");
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.35f, 0.94f, 0.58f, 1.0f), "ENEMY COLOR WEAKNESSES");
                ImGui::BulletText("Basalt Hulk       Weak to RED IR beams");
                ImGui::BulletText("Phase Wraith      Weak to BLUE UV beams");
                ImGui::BulletText("Hydra Cluster     Hit with GREEN to stop heal");
                ImGui::BulletText("Umbra Stalker     Cloaked - weak to WHITE");
                ImGui::BulletText("Eclipse Sovereign Shield cycles R/G/B every 6s");
                ImGui::EndTable();
            }
            ImGui::EndChild();

            if (DrawBtn("##HHelpRet", ImVec2(sw * 0.5f - 120.0f, hp1.y - 48.0f), ImVec2(240.0f, 34.0f), "RETURN TO FOUNDRY [H]", pal::Emerald, true, fonts.body, dl)) {
                actions.toggleHelpModal = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        return actions;
    }

    if (sim.IsRelicDraftOpen()) {
        showAudioPopover_ = false;
        if (!relicWasOpen_) {
            relicWasOpen_ = true;
            relicRevealAge_ = 0.0f;
        } else {
            relicRevealAge_ += std::clamp(rawDt, 0.0f, 0.1f);
        }
        const bool canAcceptClick = (relicRevealAge_ >= 0.25f);
        const float rw = std::min(660.0f, sw - 40.0f), rh = 250.0f;
        ImVec2 rp0((sw - rw) * 0.5f, (sh - rh) * 0.5f);
        ImVec2 rp1(rp0.x + rw, rp0.y + rh);
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##RelicDraft", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, sh), IM_COL32(4, 6, 12, 160));
            DrawPanel(dl, rp0, rp1, pal::SolarGold, 12.0f, 248);
            DrawFontCentered(dl, fonts.heading, ImVec2(sw * 0.5f, rp0.y + 30.0f), pal::SolarGold, "CHOOSE AN OPTICAL SYNERGY RELIC");
            const auto& choices = sim.DraftChoices();
            float cardW = (rw - 64.0f) / 3.0f;
            for (int c = 0; c < 3; ++c) {
                ImVec2 c0(rp0.x + 20.0f + static_cast<float>(c) * (cardW + 12.0f), rp0.y + 58.0f);
                ImVec2 c1(c0.x + cardW, rp1.y - 20.0f);
                ImGui::SetCursorScreenPos(c0);
                if (ImGui::InvisibleButton(("##RelCard" + std::to_string(c)).c_str(), ImVec2(cardW, c1.y - c0.y)) && canAcceptClick) {
                    actions.pickRelicIdx = c;
                }
                bool hov = canAcceptClick && ImGui::IsItemHovered();
                DrawPanel(dl, c0, c1, hov ? pal::Emerald : pal::LagoonTeal, 8.0f, hov ? 245 : 225);
                DrawFontCentered(dl, fonts.body, ImVec2(c0.x + cardW * 0.5f, c0.y + 28.0f), pal::SolarGold, RelicName(choices[c]));
                dl->AddText(fonts.small, 0.0f, ImVec2(c0.x + 14.0f, c0.y + 56.0f), pal::IvoryText,
                            RelicDesc(choices[c]), nullptr, cardW - 28.0f);
                DrawFontCentered(dl, fonts.small, ImVec2(c0.x + cardW * 0.5f, c1.y - 22.0f), hov ? pal::Emerald : pal::LagoonTeal,
                                 canAcceptClick ? "CLICK TO EQUIP" : "SYNCING...");
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        return actions;
    } else {
        relicWasOpen_ = false;
        relicRevealAge_ = 0.0f;
    }

    const bool compact = (sw < 920.0f);
    const bool showWavePill = (sw >= 1160.0f);
    const glm::mat4 stdVP = camera.GetStandardProj() * camera.GetView();

    // 1. World-Space Callouts & [B] AI Vision Threat Heatmap + Dynamic A* Paths
    {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();

        if (showAiOverlay) {
            const auto& grid = sim.ThreatGrid();
            float halfCell = (HelioclastSim::kArenaRadius * 2.0f / static_cast<float>(HelioThreatGrid::kRes)) * 0.48f;
            for (int gz = 0; gz < HelioThreatGrid::kRes; ++gz) {
                for (int gx = 0; gx < HelioThreatGrid::kRes; ++gx) {
                    float th = grid.ThreatAt(gx, gz);
                    if (th < 0.14f) continue;
                    glm::vec2 c = grid.CellWorldCenter(gx, gz);
                    if (glm::length(c) > HelioclastSim::kArenaRadius - 1.0f) continue;
                    ImVec2 q0, q1, q2, q3;
                    if (ProjectWorld({c.x - halfCell, 0.12f, c.y - halfCell}, stdVP, sw, sh, q0) &&
                        ProjectWorld({c.x + halfCell, 0.12f, c.y - halfCell}, stdVP, sw, sh, q1) &&
                        ProjectWorld({c.x + halfCell, 0.12f, c.y + halfCell}, stdVP, sw, sh, q2) &&
                        ProjectWorld({c.x - halfCell, 0.12f, c.y + halfCell}, stdVP, sw, sh, q3)) {
                        int a = std::clamp(static_cast<int>(th * 115.0f), 18, 125);
                        ImU32 hCol = (th > 0.55f) ? IM_COL32(255, 68, 52, a) : IM_COL32(255, 196, 52, a);
                        bg->AddQuadFilled(q0, q1, q2, q3, hCol);
                    }
                }
            }

            // Dynamic A* Laser-Avoidance Paths
            for (const auto& e : sim.Enemies()) {
                if (e.aiPathXZ.empty()) continue;
                ImVec2 prev;
                if (!ProjectWorld({e.posXZ.x, 0.6f, e.posXZ.y}, stdVP, sw, sh, prev)) continue;
                for (size_t wi = e.aiWaypointIdx; wi < e.aiPathXZ.size(); ++wi) {
                    ImVec2 nxt;
                    if (ProjectWorld({e.aiPathXZ[wi].x, 0.6f, e.aiPathXZ[wi].y}, stdVP, sw, sh, nxt)) {
                        bg->AddLine(prev, nxt, IM_COL32(64, 236, 255, 195), 2.2f);
                        bg->AddCircleFilled(nxt, 3.0f, IM_COL32(64, 236, 255, 220));
                        prev = nxt;
                    }
                }
            }
        }

        // Solar Heart label
        ImVec2 heartScr;
        if (ProjectWorld({0.0f, 5.2f, 0.0f}, stdVP, sw, sh, heartScr)) {
            DrawFontCentered(bg, fonts.small, heartScr, pal::SolarGold, "SOLAR HEART (PROTECT)");
        }

        // Spawn Portal markers
        for (size_t li = 0; li < sim.Lanes().size(); ++li) {
            if (sim.Lanes()[li].empty()) continue;
            glm::vec2 sp = sim.Lanes()[li][0];
            ImVec2 pScr;
            if (ProjectWorld({sp.x, 5.5f, sp.y}, stdVP, sw, sh, pScr)) {
                DrawFontCentered(bg, fonts.small, pScr, pal::Crimson, "SPAWN PORTAL");
            }
        }

        // Enemy HP bars & color-weakness badges
        for (const auto& e : sim.Enemies()) {
            ImVec2 scr;
            if (ProjectWorld(glm::vec3(e.posXZ.x, e.radius * 2.1f + 1.4f, e.posXZ.y), stdVP, sw, sh, scr)) {
                float bw = (e.kind == AnomalyKind::EclipseSovereign) ? 92.0f : 44.0f;
                float frac = std::clamp(e.hp / std::max(e.maxHp, 1.0f), 0.0f, 1.0f);
                ImU32 col = pal::SolarGold;
                const char* badge = nullptr;
                if (e.kind == AnomalyKind::BasaltHulk)       { col = pal::Crimson; badge = "RED"; }
                else if (e.kind == AnomalyKind::PhaseWraith) { col = pal::LagoonTeal; badge = "BLUE"; }
                else if (e.kind == AnomalyKind::HydraCluster){ col = pal::Emerald; badge = "GREEN"; }
                else if (e.kind == AnomalyKind::UmbraStalker){ col = pal::IvoryText; badge = "WHITE"; }
                else if (e.kind == AnomalyKind::EclipseSovereign) {
                    if (e.bossWeakness == SpecRed)        { col = pal::Crimson; badge = "WEAK: RED"; }
                    else if (e.bossWeakness == SpecGreen) { col = pal::Emerald; badge = "WEAK: GREEN"; }
                    else                                  { col = pal::LagoonTeal; badge = "WEAK: BLUE"; }
                }

                bg->AddRectFilled(ImVec2(scr.x - bw * 0.5f, scr.y), ImVec2(scr.x + bw * 0.5f, scr.y + 5.5f), IM_COL32(12, 14, 20, 225), 2.0f);
                bg->AddRectFilled(ImVec2(scr.x - bw * 0.5f, scr.y), ImVec2(scr.x - bw * 0.5f + bw * frac, scr.y + 5.5f), col, 2.0f);
                if (badge) {
                    DrawFontCentered(bg, fonts.small, ImVec2(scr.x, scr.y - 9.0f), col, badge);
                }
            }
        }

        // Selected construct Golden Aim Handle screen hint (synced to shared ComputeAimHandlePosXZ!)
        if (activePlacementKind < 0 && !showHelpModal && !sim.IsRelicDraftOpen() && sim.Mode() == HelioMode::Playing) {
            if (const auto* sel = sim.FindConstruct(sim.SelectedConstructId())) {
                glm::vec2 aimXZ(0.0f);
                if (sim.ComputeAimHandlePosXZ(*sel, aimXZ)) {
                    ImVec2 aimScr;
                    if (ProjectWorld(glm::vec3(aimXZ.x, 2.2f, aimXZ.y), stdVP, sw, sh, aimScr)) {
                        bg->AddCircle(aimScr, 13.0f, pal::SolarGold, 20, 1.8f);
                        DrawFontCentered(bg, fonts.small, ImVec2(aimScr.x, aimScr.y - 18.0f), pal::SolarGold, "Drag to Aim");
                    }
                }
            }
        }

        // Rising Floating 3D Combat Text (de-overlapped vertically so callouts never stack into gibberish!)
        std::vector<ImVec2> usedCalloutPts;
        usedCalloutPts.reserve(sim.Callouts().size());
        for (const auto& c : sim.Callouts()) {
            float alpha = std::clamp(1.0f - (c.age / std::max(c.life, 0.1f)), 0.0f, 1.0f);
            if (alpha <= 0.06f) continue;
            ImVec2 scr;
            if (ProjectWorld(c.pos, stdVP, sw, sh, scr)) {
                for (const auto& prev : usedCalloutPts) {
                    if (std::abs(scr.x - prev.x) < 92.0f && std::abs(scr.y - prev.y) < 16.0f) {
                        scr.y = prev.y - 17.0f;
                    }
                }
                usedCalloutPts.push_back(scr);
                ImU32 col = IM_COL32(
                    static_cast<int>(std::clamp(c.color.r, 0.0f, 1.0f) * 255.0f),
                    static_cast<int>(std::clamp(c.color.g, 0.0f, 1.0f) * 255.0f),
                    static_cast<int>(std::clamp(c.color.b, 0.0f, 1.0f) * 255.0f),
                    static_cast<int>(alpha * 255.0f));
                DrawFontCentered(bg, fonts.small, scr, col, c.text.c_str());
            }
        }

        // World-space placement ghost validity pill
        if (activePlacementKind >= 0 && ghostHovered) {
            ImVec2 gScr;
            if (ProjectWorld({ghostPosXZ.x, 4.6f, ghostPosXZ.y}, stdVP, sw, sh, gScr)) {
                int cost = HelioclastSim::ConstructCost(static_cast<ConstructKind>(activePlacementKind));
                bool afford = sim.IsSandbox() || (sim.Lumens() >= cost);
                bool ok = afford && (ghostStatus == PlacementStatus::Valid);
                const char* msg = !afford ? "NOT ENOUGH LUMENS" : HelioclastSim::PlacementStatusText(ghostStatus);
                ImU32 col = ok ? pal::Emerald : pal::Crimson;
                ImVec2 sz = CalcFontSize(fonts.small, msg);
                DrawPanel(bg, ImVec2(gScr.x - sz.x * 0.5f - 10.0f, gScr.y - 12.0f),
                          ImVec2(gScr.x + sz.x * 0.5f + 10.0f, gScr.y + 12.0f), col, 5.0f, 232);
                DrawFontCentered(bg, fonts.small, gScr, col, msg);
            }
        }
    }

    ImGuiWindowFlags wFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
        | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;

    // 2. Top-Left Prominent Resource Medallions (LUMENS + HEART + WAVE) inside click-capturing window
    const float barY = 10.0f;
    const float pillH = 52.0f;
    const float lumW = compact ? 186.0f : 220.0f;
    const float hpW = compact ? 148.0f : 172.0f;
    const float wvW = 148.0f;
    const float leftClusterW = lumW + 8.0f + hpW + (showWavePill ? (8.0f + wvW) : 0.0f);
    {
        ImGui::SetNextWindowPos(ImVec2(14.0f, barY), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(leftClusterW, pillH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##HelioTopLeft", nullptr, wFlags)) {
            ImDrawList* bgDl = ImGui::GetWindowDrawList();
            // 2A. LUMENS (MONEY) MEDALLION
            ImVec2 lP0(14.0f, barY), lP1(14.0f + lumW, barY + pillH);
            DrawPanel(bgDl, lP0, lP1, pal::SolarGold, 8.0f, 240);

            // Sparkling Golden Prism Coin icon
            ImVec2 coinC(lP0.x + 24.0f, lP0.y + pillH * 0.5f);
            bgDl->AddCircleFilled(coinC, 15.0f, IM_COL32(255, 196, 54, 42));
            bgDl->AddQuadFilled(ImVec2(coinC.x, coinC.y - 13.0f), ImVec2(coinC.x + 10.0f, coinC.y),
                                ImVec2(coinC.x, coinC.y + 13.0f), ImVec2(coinC.x - 10.0f, coinC.y), pal::SolarGold);
            bgDl->AddQuad(ImVec2(coinC.x, coinC.y - 13.0f), ImVec2(coinC.x + 10.0f, coinC.y),
                          ImVec2(coinC.x, coinC.y + 13.0f), ImVec2(coinC.x - 10.0f, coinC.y), IM_COL32(255, 245, 200, 235), 1.4f);

            char lBuf[32], rBuf[32];
            if (sim.IsSandbox()) {
                std::snprintf(lBuf, sizeof(lBuf), "INF");
                std::snprintf(rBuf, sizeof(rBuf), "SANDBOX");
            } else {
                std::snprintf(lBuf, sizeof(lBuf), "%d", sim.Lumens());
                if (sim.WaveActive()) std::snprintf(rBuf, sizeof(rBuf), "+%.0f/s", sim.LumensPerSec());
                else std::snprintf(rBuf, sizeof(rBuf), "ON WAVE");
            }
            DrawFontText(bgDl, fonts.heading, ImVec2(lP0.x + 44.0f, lP0.y + 5.0f), pal::SolarGold, lBuf);
            DrawFontText(bgDl, fonts.small, ImVec2(lP0.x + 44.0f, lP0.y + 33.0f), pal::BronzeBright, "LUMENS");
            if (!compact) {
                DrawFontText(bgDl, fonts.small, ImVec2(lP1.x - 64.0f, lP0.y + 33.0f),
                             sim.WaveActive() ? pal::Emerald : pal::MutedStone, rBuf);
            }
            if (lumenDeltaTimer_ > 0.05f && lumenDelta_ != 0) {
                char dBuf[24];
                std::snprintf(dBuf, sizeof(dBuf), "%+d", lumenDelta_);
                DrawFontText(bgDl, fonts.small, ImVec2(lP1.x - 54.0f, lP0.y + 9.0f),
                             lumenDelta_ > 0 ? pal::Emerald : pal::Crimson, dBuf);
            }

            // 2B. SOLAR HEART HP PILL
            ImVec2 hP0(lP1.x + 8.0f, barY), hP1(lP1.x + 8.0f + hpW, barY + pillH);
            float hpFrac = std::clamp(sim.HeartHp() / std::max(sim.HeartMaxHp(), 1.0f), 0.0f, 1.0f);
            ImU32 hpCol = (hpFrac > 0.50f) ? pal::Emerald : ((hpFrac > 0.25f) ? pal::SolarGold : pal::Crimson);
            DrawPanel(bgDl, hP0, hP1, hpCol, 8.0f, 238);
            char hpTxt[32];
            if (!showWavePill && !sim.IsSandbox()) {
                std::snprintf(hpTxt, sizeof(hpTxt), "HEART %.0f%%  W%d", hpFrac * 100.0f, sim.Wave());
            } else {
                std::snprintf(hpTxt, sizeof(hpTxt), "HEART  %.0f%%", hpFrac * 100.0f);
            }
            DrawFontText(bgDl, fonts.small, ImVec2(hP0.x + 12.0f, hP0.y + 8.0f), hpCol, hpTxt);
            bgDl->AddRectFilled(ImVec2(hP0.x + 12.0f, hP0.y + 28.0f), ImVec2(hP1.x - 12.0f, hP0.y + 40.0f), IM_COL32(18, 20, 28, 235), 4.0f);
            bgDl->AddRectFilled(ImVec2(hP0.x + 12.0f, hP0.y + 28.0f), ImVec2(hP0.x + 12.0f + (hpW - 24.0f) * hpFrac, hP0.y + 40.0f), hpCol, 4.0f);

            // 2C. WAVE STATUS PILL
            if (showWavePill) {
                ImVec2 wP0(hP1.x + 8.0f, barY), wP1(hP1.x + 8.0f + wvW, barY + pillH);
                DrawPanel(bgDl, wP0, wP1, pal::LagoonTeal, 8.0f, 236);
                char wTxt[32], remTxt[32];
                if (sim.IsSandbox()) {
                    std::snprintf(wTxt, sizeof(wTxt), "SANDBOX");
                    std::snprintf(remTxt, sizeof(remTxt), "%d FOES", sim.EnemiesRemainingInWave());
                } else {
                    if (sim.IsEndless()) std::snprintf(wTxt, sizeof(wTxt), "ENDLESS W%d", sim.Wave());
                    else std::snprintf(wTxt, sizeof(wTxt), "WAVE %d / %d", sim.Wave(), HelioclastSim::kMaxCampaignWaves);
                    if (sim.WaveActive()) std::snprintf(remTxt, sizeof(remTxt), "%d LEFT", sim.EnemiesRemainingInWave());
                    else if (sim.AutoStartWaves()) std::snprintf(remTxt, sizeof(remTxt), "IN %.0fs", std::ceil(std::max(0.0f, sim.WaveCountdown())));
                    else std::snprintf(remTxt, sizeof(remTxt), "AUTO OFF");
                }
                DrawFontText(bgDl, fonts.small, ImVec2(wP0.x + 12.0f, wP0.y + 8.0f), pal::IvoryText, wTxt);
                DrawFontText(bgDl, fonts.small, ImVec2(wP0.x + 12.0f, wP0.y + 28.0f),
                             sim.WaveActive() ? pal::SolarGold : pal::Emerald, remTxt);
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // 2D. Top-Right Compact Utility Bar (guaranteed non-overlapping with Top-Left Medallions!)
    const bool allowAiGenBtn = sim.IsSandbox() || (sim.WaitingForFirstWave() && !sim.WaveActive());
    const float maxAvailRight = std::max(460.0f, sw - (14.0f + leftClusterW + 12.0f) - 14.0f);
    const float topW = std::min(660.0f, maxAvailRight);
    const float topH = 44.0f;
    ImVec2 tP0(sw - topW - 14.0f, barY);
    ImVec2 tP1(tP0.x + topW, tP0.y + topH);
    ImGui::SetNextWindowPos(tP0, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(topW, topH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);
    if (ImGui::Begin("##HelioTopBar", nullptr, wFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        DrawPanel(dl, tP0, tP1, pal::BronzeFrame, 8.0f, 236);

        const bool showSun = (topW >= 648.0f);
        if (showSun) {
            ImGui::SetCursorScreenPos(ImVec2(tP0.x + 8.0f, tP0.y + 11.0f));
            ImGui::SetNextItemWidth(92.0f);
            float sunA = sim.SunAngleDeg();
            if (ImGui::SliderFloat("##SunDial", &sunA, -180.0f, 180.0f, "Sun %.0f°")) {
                actions.setSunAngleDeg = sunA;
            }
        }

        // Right-aligned button packing guarantees buttons NEVER spill off the left edge!
        float rx = tP1.x - 10.0f;
        rx -= 88.0f;
        if (DrawBtn("##HHub", ImVec2(rx, tP0.y + 8.0f), ImVec2(88.0f, 28.0f), "Switch Game", pal::LagoonTeal, false, fonts.small, dl)) {
            actions.returnToHub = true;
        }
        rx -= 58.0f;
        if (DrawBtn("##HDev", ImVec2(rx, tP0.y + 8.0f), ImVec2(54.0f, 28.0f), "Dev", pal::BronzeDim, false, fonts.small, dl)) {
            actions.openInspector = true;
        }
        rx -= 58.0f;
        if (DrawBtn("##HHelp", ImVec2(rx, tP0.y + 8.0f), ImVec2(54.0f, 28.0f), "Help", pal::SolarGold, showHelpModal, fonts.small, dl)) {
            actions.toggleHelpModal = true;
        }
        rx -= 56.0f;
        if (DrawBtn("##HAudio", ImVec2(rx, tP0.y + 8.0f), ImVec2(52.0f, 28.0f), config.audioMuted ? "Muted" : "Audio", pal::BronzeBright, showAudioPopover_, fonts.small, dl)) {
            showAudioPopover_ = !showAudioPopover_;
        }
        rx -= 34.0f;
        if (DrawBtn("##H2x", ImVec2(rx, tP0.y + 8.0f), ImVec2(30.0f, 28.0f), timeStep.TimeScale() > 1.5f ? "2x*" : "2x", pal::LagoonTeal, false, fonts.small, dl)) {
            actions.setTimeScale = (timeStep.TimeScale() > 1.5f) ? 1.0f : 2.0f;
        }
        rx -= 32.0f;
        const bool p = timeStep.IsPaused();
        if (DrawBtn("##HPause", ImVec2(rx, tP0.y + 8.0f), ImVec2(28.0f, 28.0f), p ? ">" : "||", pal::BronzeFrame, p, fonts.small, dl)) {
            actions.toggleSimPause = true;
        }
        rx -= 76.0f;
        if (DrawBtn("##HAIVis", ImVec2(rx, tP0.y + 8.0f), ImVec2(72.0f, 28.0f), "[B] AI", pal::LagoonTeal, showAiOverlay, fonts.small, dl)) {
            actions.toggleAiOverlay = true;
        }
        if (rx - 76.0f >= tP0.x + 8.0f) {
            rx -= 76.0f;
            if (DrawBtn("##HAIGen", ImVec2(rx, tP0.y + 8.0f), ImVec2(72.0f, 28.0f), "AI Arena", pal::PlasmaViolet, false, fonts.small, dl, !allowAiGenBtn)) {
                actions.generateAiArena = true;
            }
            if (!allowAiGenBtn && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("AI Arena generation resets the arena (available in Sandbox or before Wave 1).");
            }
        }
        if (rx - 50.0f >= tP0.x + 8.0f) {
            rx -= 50.0f;
            if (DrawBtn("##HPOV", ImVec2(rx, tP0.y + 8.0f), ImVec2(46.0f, 28.0f), "POV", pal::LagoonTeal, config.scoutPovActive, fonts.small, dl)) {
                actions.toggleScoutPov = true;
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Unified vertical stacking anchor below Top Bar / Boss Bar / Prep Banner so banners NEVER overlap!
    const bool hasBossBanner = (sim.ActiveBoss() != nullptr);
    const bool hasPrepBanner = (!hasBossBanner && !sim.WaveActive() && !sim.IsSandbox());
    float centerStackY = hasBossBanner ? (sim.ComboCount() >= 2 ? 128.0f : 114.0f)
                       : (hasPrepBanner ? 118.0f : (sim.ComboCount() >= 2 ? 92.0f : 68.0f));

    // 2E. Active Placement Mode Banner (kept clear of side drawers & Boss/Prep banners!)
    if (activePlacementKind >= 0) {
        auto k = static_cast<ConstructKind>(activePlacementKind);
        int cost = HelioclastSim::ConstructCost(k);
        char pMsg[140];
        std::snprintf(pMsg, sizeof(pMsg), "PLACING: %s (%dL)  |  Click open deck  |  Q/E: Rotate  |  RMB: Cancel",
                      ConstructName(k), cost);
        const float pw = std::clamp(sw - 60.0f, 340.0f, 620.0f);
        ImVec2 pp0(sw * 0.5f - pw * 0.5f, centerStackY), pp1(pp0.x + pw, pp0.y + 30.0f);
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        DrawPanel(dl, pp0, pp1, pal::SolarGold, 6.0f, 236);
        DrawFontCentered(dl, fonts.small, ImVec2(sw * 0.5f, pp0.y + 15.0f), pal::SolarGold, pMsg);
        centerStackY += 36.0f;
    }

    // Subtle Simulation Paused banner stacked cleanly below Placement Mode Banner
    if (timeStep.IsPaused()) {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const float pw = 290.0f;
        ImVec2 pp0(sw * 0.5f - pw * 0.5f, centerStackY);
        ImVec2 pp1(pp0.x + pw, pp0.y + 26.0f);
        DrawPanel(bg, pp0, pp1, pal::SolarGold, 6.0f, 232);
        DrawFontCentered(bg, fonts.small, ImVec2(sw * 0.5f, pp0.y + 13.0f), pal::SolarGold, "SIMULATION PAUSED  -  Click [>] to Resume");
    }

    // Optional Audio & Music Popover (anchored cleanly LEFT of Construct Drawer + 0-100% sliders!)
    if (showAudioPopover_ && sim.Mode() == HelioMode::Playing && !sim.IsRelicDraftOpen() && !showHelpModal) {
        const float popW = 248.0f;
        const float rightLimit = sim.FindConstruct(sim.SelectedConstructId()) ? (sw - 308.0f) : (sw - 14.0f);
        ImVec2 aP0(std::max(14.0f, std::min(tP1.x - 320.0f, rightLimit - popW)), 60.0f);
        ImVec2 aP1(aP0.x + popW, aP0.y + 216.0f);
        ImGui::SetNextWindowPos(aP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(popW, 216.0f), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##HelioAudioPop", nullptr, wFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawPanel(dl, aP0, aP1, pal::BronzeBright, 8.0f, 244);
            DrawFontText(dl, fonts.small, ImVec2(aP0.x + 12.0f, aP0.y + 10.0f), pal::BronzeBright, "AUDIO & GRAPHICS");
            ImGui::SetCursorScreenPos(ImVec2(aP0.x + 12.0f, aP0.y + 34.0f));
            ImGui::BeginGroup();
            ImGui::Checkbox("Mute Audio", &config.audioMuted);
            ImGui::SetNextItemWidth(224.0f);
            float masterPct = config.masterVolume * 100.0f;
            if (ImGui::SliderFloat("##HMaster", &masterPct, 0.0f, 100.0f, "Master %.0f%%")) {
                config.masterVolume = masterPct * 0.01f;
            }
            ImGui::SetNextItemWidth(224.0f);
            float musicPct = config.musicVolume * 100.0f;
            if (ImGui::SliderFloat("##HMusic", &musicPct, 0.0f, 100.0f, "Music %.0f%%")) {
                config.musicVolume = musicPct * 0.01f;
            }
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.48f, 1.0f), "Quality: %s", GraphicsQualityName(config.quality));
            const char* qLbl[4] = {"Low", "Med", "High", "Ultra"};
            for (int qi = 0; qi < 4; ++qi) {
                if (qi > 0) ImGui::SameLine(0.0f, 4.0f);
                bool activeQ = (static_cast<int>(config.quality) == qi);
                if (activeQ) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.56f, 0.40f, 1.0f));
                if (ImGui::Button(qLbl[qi], ImVec2(53.0f, 22.0f))) {
                    ApplyGraphicsQualityPreset(config, static_cast<GraphicsQuality>(qi));
                }
                if (activeQ) ImGui::PopStyleColor();
            }
            ImGui::SetNextItemWidth(224.0f);
            float hScale = config.renderScale * 100.0f;
            if (ImGui::SliderFloat("##HScale", &hScale, 60.0f, 100.0f, "3D Scale %.0f%%")) {
                config.renderScale = std::clamp(hScale * 0.01f, 0.60f, 1.0f);
            }
            ImGui::EndGroup();
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // 3. Boss Bar (with 66%/33% disruption skull notches!) OR Prep Phase Banner
    if (const auto* boss = sim.ActiveBoss()) {
        const float bW = std::min(540.0f, sw - 40.0f);
        const float bH = (sim.ComboCount() >= 2) ? 62.0f : 46.0f;
        ImVec2 bP0(sw * 0.5f - bW * 0.5f, 62.0f);
        ImVec2 bP1(bP0.x + bW, bP0.y + 46.0f);
        ImGui::SetNextWindowPos(bP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(bW, bH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##HelioBossBar", nullptr, wFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImU32 wCol = (boss->bossWeakness == SpecRed) ? pal::Crimson : ((boss->bossWeakness == SpecGreen) ? pal::Emerald : pal::LagoonTeal);
            DrawPanel(dl, bP0, bP1, wCol, 6.0f, 236);
            char bTxt[96];
            std::snprintf(bTxt, sizeof(bTxt), "ECLIPSE SOVEREIGN   |   WEAK TO: %s", SpectrumName(boss->bossWeakness));
            DrawFontCentered(dl, fonts.small, ImVec2(sw * 0.5f, bP0.y + 13.0f), wCol, bTxt);
            float frac = std::clamp(boss->hp / std::max(boss->maxHp, 1.0f), 0.0f, 1.0f);
            float barX0 = bP0.x + 18.0f, barW = bW - 36.0f;
            dl->AddRectFilled(ImVec2(barX0, bP0.y + 27.0f), ImVec2(barX0 + barW, bP0.y + 36.0f), IM_COL32(20, 22, 30, 230), 3.0f);
            dl->AddRectFilled(ImVec2(barX0, bP0.y + 27.0f), ImVec2(barX0 + barW * frac, bP0.y + 36.0f), wCol, 3.0f);
            // 33% and 66% Mirror-Disruption phase notches
            for (float notch : {0.33f, 0.66f}) {
                float nx = barX0 + barW * notch;
                dl->AddLine(ImVec2(nx, bP0.y + 25.0f), ImVec2(nx, bP0.y + 38.0f), pal::SolarGold, 2.0f);
            }
            if (sim.ComboCount() >= 2) {
                char cBuf[64];
                std::snprintf(cBuf, sizeof(cBuf), "ALCHEMY COMBO x%d! (+15L every 3 reactions)", sim.ComboCount());
                DrawFontCentered(dl, fonts.small, ImVec2(sw * 0.5f, bP1.y + 10.0f), pal::PlasmaViolet, cBuf);
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    } else if (!sim.WaveActive() && !sim.IsSandbox()) {
        const float wW = std::min(660.0f, sw - 40.0f);
        ImVec2 wP0(sw * 0.5f - wW * 0.5f, 66.0f);
        ImVec2 wP1(wP0.x + wW, wP0.y + 46.0f);
        ImGui::SetNextWindowPos(wP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(wW, 46.0f), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##WavePrepBanner", nullptr, wFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawPanel(dl, wP0, wP1, pal::Emerald, 8.0f, 238);
            std::string preview = sim.NextWavePreviewText();
            char hdr[96];
            if (sim.AutoStartWaves()) {
                std::snprintf(hdr, sizeof(hdr), "WAVE %d AUTO-STARTING IN %.0fs  (Aim Lasers & Build!)",
                              sim.Wave(), std::ceil(std::max(0.0f, sim.WaveCountdown())));
            } else {
                std::snprintf(hdr, sizeof(hdr), "PREP PHASE (AUTO-START PAUSED)");
            }
            DrawFontText(dl, fonts.small, ImVec2(wP0.x + 14.0f, wP0.y + 8.0f), pal::SolarGold, hdr);
            DrawFontText(dl, fonts.small, ImVec2(wP0.x + 14.0f, wP0.y + 25.0f), pal::IvoryText, preview.c_str());

            if (DrawBtn("##AutoWaveTog", ImVec2(wP1.x - 244.0f, wP0.y + 7.0f), ImVec2(76.0f, 32.0f),
                        sim.AutoStartWaves() ? "Auto: ON" : "Auto: OFF", pal::LagoonTeal, false, fonts.small, dl)) {
                actions.toggleAutoStart = true;
            }
            char btnLbl[32];
            if (sim.WaitingForFirstWave()) std::snprintf(btnLbl, sizeof(btnLbl), "SEND NOW");
            else std::snprintf(btnLbl, sizeof(btnLbl), "SEND NOW (+50L)");
            if (DrawBtn("##StartWaveCTA", ImVec2(wP1.x - 162.0f, wP0.y + 7.0f), ImVec2(150.0f, 32.0f), btnLbl, pal::Emerald, true, fonts.small, dl)) {
                actions.startNextWave = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    } else if (sim.ComboCount() >= 2) {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        char cBuf[64];
        std::snprintf(cBuf, sizeof(cBuf), "ALCHEMY COMBO x%d! (+15L every 3 reactions)", sim.ComboCount());
        DrawFontCentered(dl, fonts.small, ImVec2(sw * 0.5f, 74.0f), pal::PlasmaViolet, cBuf);
    }

    // 4. Sandbox Controls (LUX Spotlight Pop-Up handles onboarding cleanly!)
    if (sim.IsSandbox()) {
        ImVec2 sP0(14.0f, 70.0f);
        ImVec2 sP1(238.0f, 218.0f);
        ImGui::SetNextWindowPos(sP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(224.0f, 148.0f), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##HelioSandbox", nullptr, wFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawPanel(dl, sP0, sP1, pal::Emerald, 8.0f, 232);
            DrawFontText(dl, fonts.small, ImVec2(sP0.x + 12.0f, sP0.y + 10.0f), pal::Emerald, "OPTICAL SANDBOX LAB");
            if (DrawBtn("##SBWave", ImVec2(sP0.x + 12.0f, sP0.y + 34.0f), ImVec2(96.0f, 26.0f), "Spawn Wave", pal::LagoonTeal, false, fonts.small, dl)) actions.startNextWave = true;
            if (DrawBtn("##SBBoss", ImVec2(sP0.x + 114.0f, sP0.y + 34.0f), ImVec2(98.0f, 26.0f), "Summon Boss", pal::PlasmaViolet, false, fonts.small, dl)) actions.spawnBoss = true;
            if (DrawBtn("##SBClear", ImVec2(sP0.x + 12.0f, sP0.y + 68.0f), ImVec2(200.0f, 24.0f), "Clear Constructs", pal::Crimson, false, fonts.small, dl)) actions.clearArena = true;
            for (int a = 0; a < 3; ++a) {
                char aid[16], albl[16];
                std::snprintf(aid, sizeof(aid), "##SBA%d", a);
                std::snprintf(albl, sizeof(albl), "Arena %d", a + 1);
                if (DrawBtn(aid, ImVec2(sP0.x + 12.0f + static_cast<float>(a) * 68.0f, sP0.y + 102.0f), ImVec2(64.0f, 26.0f),
                            albl, sim.ArenaIndex() == a ? pal::SolarGold : pal::BronzeDim, sim.ArenaIndex() == a, fonts.small, dl)) {
                    actions.switchArena = a;
                }
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // 5. Right-Side Deep Construct Inspector & 3-Path Upgrade Drawer (widened slightly so long tier labels never clip!)
    if (const auto* sel = sim.FindConstruct(sim.SelectedConstructId())) {
        const float uW = 284.0f;
        const float uH = 356.0f;
        ImVec2 uP0(sw - uW - 14.0f, 64.0f);
        ImVec2 uP1(uP0.x + uW, uP0.y + uH);
        ImGui::SetNextWindowPos(uP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(uW, uH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##ConstructDrawer", nullptr, wFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawPanel(dl, uP0, uP1, pal::BronzeBright, 10.0f, 240);
            DrawFontText(dl, fonts.body, ImVec2(uP0.x + 14.0f, uP0.y + 10.0f), pal::BronzeBright, ConstructName(sel->kind));

            char statBuf[64];
            std::snprintf(statBuf, sizeof(statBuf), "Dmg: %.0f | In: %.0fW (%s)",
                          sel->totalDamage, sel->incomingPower,
                          sel->incomingMask ? SpectrumName(sel->incomingMask) : "None");
            dl->PushClipRect(ImVec2(uP0.x + 12.0f, uP0.y + 30.0f), ImVec2(uP1.x - 10.0f, uP0.y + 52.0f), true);
            DrawFontText(dl, fonts.small, ImVec2(uP0.x + 14.0f, uP0.y + 32.0f), pal::LagoonTeal, statBuf);
            dl->PopClipRect();

            // Rotate Aim controls (disabled on non-directional Collector / auto-spinning Singularity)
            const bool canAim = (sel->kind != ConstructKind::PhotoCollector && sel->kind != ConstructKind::ApexSingularity);
            if (DrawBtn("##RotL", ImVec2(uP0.x + 14.0f, uP0.y + 56.0f), ImVec2(50.0f, 24.0f), "Q -15", pal::LagoonTeal, false, fonts.small, dl, !canAim)) {
                actions.rotateSelectedDelta = -15.0f * (kPi / 180.0f);
            }
            if (DrawBtn("##RotR", ImVec2(uP0.x + 70.0f, uP0.y + 56.0f), ImVec2(50.0f, 24.0f), "E +15", pal::LagoonTeal, false, fonts.small, dl, !canAim)) {
                actions.rotateSelectedDelta = 15.0f * (kPi / 180.0f);
            }
            ImGui::BeginDisabled(!canAim);
            ImGui::SetCursorScreenPos(ImVec2(uP0.x + 126.0f, uP0.y + 58.0f));
            ImGui::SetNextItemWidth(uW - 140.0f);
            float deg = sel->yawRad * (180.0f / kPi);
            if (ImGui::SliderFloat("##YawSl", &deg, -180.0f, 180.0f, "%.0f°")) {
                actions.setSelectedYawDeg = deg;
            }
            ImGui::EndDisabled();

            // Target priority selector for Auto-Tracking Mirrors
            float upStartY = uP0.y + 92.0f;
            const float btnW = uW - 28.0f;
            if (sel->kind == ConstructKind::HeliostatMirror) {
                static constexpr const char* kTgtNames[3] = {"Target: First", "Target: Strong", "Target: Boss"};
                if (DrawBtn("##TgtMode", ImVec2(uP0.x + 14.0f, upStartY), ImVec2(btnW, 24.0f),
                            kTgtNames[static_cast<int>(sel->targetMode) % 3], pal::SolarGold, false, fonts.small, dl)) {
                    actions.cycleTargetMode = true;
                }
                upStartY += 30.0f;
            }

            // 3-Path Bloons Upgrades with clear disabled dimming & Hover Tooltips
            for (int p = 0; p < 3; ++p) {
                float py = upStartY + static_cast<float>(p) * 56.0f;
                int curT = sel->pathTier[p];
                bool canUp = sim.CanUpgrade(sel->id, p);
                int cost = sim.UpgradeCost(sel->kind, p, curT + 1);
                bool afford = sim.IsSandbox() || (sim.Lumens() >= cost);
                const char* pName = UpgradePathName(sel->kind, p);

                char btnLbl[72];
                if (curT >= 5) std::snprintf(btnLbl, sizeof(btnLbl), "%s [MAX]", pName);
                else if (!canUp) std::snprintf(btnLbl, sizeof(btnLbl), "%s [LOCKED]", pName);
                else std::snprintf(btnLbl, sizeof(btnLbl), "%s T%d (%dL)", pName, curT + 1, cost);

                char bid[16];
                std::snprintf(bid, sizeof(bid), "##Up%d", p);
                const bool dis = (!canUp || !afford);
                if (DrawBtn(bid, ImVec2(uP0.x + 14.0f, py), ImVec2(btnW, 34.0f), btnLbl,
                            !dis ? pal::Emerald : pal::BronzeDim, false, fonts.small, dl, dis)) {
                    actions.upgradePath = p;
                }
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ImGui::SetTooltip("%s\nNext: %s", UpgradePathDesc(sel->kind, p),
                                      curT < 5 ? UpgradeTierName(sel->kind, p, curT + 1) : "Max Tier Reached");
                }

                for (int t = 0; t < 5; ++t) {
                    ImVec2 pc(uP0.x + 22.0f + static_cast<float>(t) * 16.0f, py + 42.0f);
                    dl->AddCircleFilled(pc, 4.0f, (t < curT) ? pal::SolarGold : IM_COL32(45, 48, 58, 220));
                }
            }

            int refund = sim.SellRefund(sel->id);
            char sLbl[40];
            std::snprintf(sLbl, sizeof(sLbl), "Sell Construct (+%dL)", refund);
            if (DrawBtn("##SellBtn", ImVec2(uP0.x + 14.0f, uP1.y - 38.0f), ImVec2(btnW, 28.0f), sLbl, pal::Crimson, false, fonts.small, dl)) {
                actions.sellSelected = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // 6. Bottom Sculpted Optical Construct Dock + 3 Commander Powers (always fits cleanly & keeps LUX badge clear!)
    {
        const float maxDockW = std::max(540.0f, sw - (compact ? 24.0f : 188.0f));
        const float dockW = std::min(840.0f, maxDockW);
        const float dockH = 92.0f;
        ImVec2 dkP0(sw * 0.5f - dockW * 0.5f, sh - 10.0f - dockH);
        ImVec2 dkP1(dkP0.x + dockW, dkP0.y + dockH);
        ImGui::SetNextWindowPos(dkP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(dockW, dockH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##HelioBottomDock", nullptr, wFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawPanel(dl, dkP0, dkP1, pal::BronzeFrame, 10.0f, 236);

            const float powersW = (dockW >= 720.0f) ? 204.0f : 148.0f;
            const float availConstructsW = dockW - powersW - 34.0f;
            const float cw = std::clamp((availConstructsW - 30.0f) / 6.0f, 62.0f, 96.0f);
            const char* cNames[6] = {"Mirror", "Prism", "Condenser", "Collector", "Amplifier", "Singularity"};
            const char* cShort[6] = {"Mirror", "Prism", "Cond.", "Coll.", "Amp", "Singul."};
            const ImU32 cCols[6]  = {pal::IvoryText, pal::LagoonTeal, pal::SolarGold, IM_COL32(64, 175, 255, 255), pal::Emerald, pal::PlasmaViolet};
            float cx = dkP0.x + 12.0f;
            for (int i = 0; i < 6; ++i) {
                auto kind = static_cast<ConstructKind>(i);
                int cost = HelioclastSim::ConstructCost(kind);
                bool sel = (activePlacementKind == i);
                bool afford = sim.IsSandbox() || (sim.Lumens() >= cost);
                ImVec2 cp(cx, dkP0.y + 12.0f);
                ImVec2 cp1(cx + cw, dkP0.y + 78.0f);

                ImGui::PushID(i + 700);
                ImGui::SetCursorScreenPos(cp);
                ImGui::BeginDisabled(!afford);
                if (ImGui::InvisibleButton("##CBtn", ImVec2(cw, 66.0f))) {
                    actions.selectPlacementKind = sel ? -2 : i;
                }
                bool hov = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
                if (hov) {
                    if (!afford) {
                        ImGui::SetTooltip("%s (%d LUMENS)\nNeed %d more Lumens!\n%s",
                                          ConstructName(kind), cost, cost - sim.Lumens(), ConstructSummary(kind));
                    } else {
                        ImGui::SetTooltip("%s (%d LUMENS)\n%s", ConstructName(kind), cost, ConstructSummary(kind));
                    }
                }
                DrawPanel(dl, cp, cp1, sel ? pal::SolarGold : (hov ? cCols[i] : pal::BronzeDim), 6.0f, afford ? 236 : 145);
                DrawConstructGlyph(dl, ImVec2(cp.x + cw * 0.5f, cp.y + 18.0f), 10.0f, kind, afford ? cCols[i] : pal::MutedStone);
                char hdr[24], sub[16];
                std::snprintf(hdr, sizeof(hdr), "[%d] %s", i + 1, cw < 82.0f ? cShort[i] : cNames[i]);
                std::snprintf(sub, sizeof(sub), "%d", cost);
                DrawFontCentered(dl, fonts.small, ImVec2(cp.x + cw * 0.5f, cp.y + 37.0f), afford ? pal::IvoryText : pal::MutedStone, hdr);

                // High-contrast Price Pill with Mini Golden Coin
                ImVec2 pr0(cp.x + 8.0f, cp.y + 47.0f), pr1(cp1.x - 8.0f, cp1.y - 3.0f);
                dl->AddRectFilled(pr0, pr1, afford ? IM_COL32(28, 52, 34, 225) : IM_COL32(58, 18, 22, 225), 4.0f);
                dl->AddCircleFilled(ImVec2(pr0.x + 10.0f, (pr0.y + pr1.y) * 0.5f), 4.0f, afford ? pal::SolarGold : pal::Crimson);
                DrawFontCentered(dl, fonts.small, ImVec2(cp.x + cw * 0.5f + 5.0f, (pr0.y + pr1.y) * 0.5f),
                                 afford ? pal::SolarGold : pal::Crimson, sub);
                ImGui::EndDisabled();
                ImGui::PopID();
                cx += cw + 5.0f;
            }

            // 3 Commander Active Powers on right of dock (always available, even in compact viewports)
            {
                const float px = dkP1.x - powersW - 10.0f;
                const float halfPW = (powersW - 6.0f) * 0.5f;
                const bool tight = (powersW < 175.0f);
                bool flareReady = (sim.SolarFlareCooldown() <= 0.05f);
                char fLbl[24];
                if (sim.SolarFlareTimer() > 0.1f) std::snprintf(fLbl, sizeof(fLbl), "FLARE %.0fs", sim.SolarFlareTimer());
                else if (flareReady) std::snprintf(fLbl, sizeof(fLbl), tight ? "Flare" : "[Space] Flare");
                else std::snprintf(fLbl, sizeof(fLbl), "%.0fs", sim.SolarFlareCooldown());
                if (DrawBtn("##FlareBtn", ImVec2(px, dkP0.y + 12.0f), ImVec2(halfPW, 30.0f), fLbl, pal::SolarGold, flareReady, fonts.small, dl, !flareReady)) {
                    actions.triggerSolarFlare = true;
                }

                bool novaReady = (sim.NovaCooldown() <= 0.05f);
                char nLbl[24];
                if (novaReady) std::snprintf(nLbl, sizeof(nLbl), tight ? "Nova" : "[F] Nova");
                else std::snprintf(nLbl, sizeof(nLbl), "%.0fs", sim.NovaCooldown());
                if (DrawBtn("##NovaBtn", ImVec2(px + halfPW + 6.0f, dkP0.y + 12.0f), ImVec2(halfPW, 30.0f), nLbl, pal::PlasmaViolet, novaReady, fonts.small, dl, !novaReady)) {
                    actions.triggerChromaticNova = true;
                }

                bool orbReady = (sim.OrbitalCooldown() <= 0.05f);
                char oLbl[32];
                if (orbReady) std::snprintf(oLbl, sizeof(oLbl), tight ? "[G] Orbital Strike" : "[G] Orbital Solar Strike");
                else std::snprintf(oLbl, sizeof(oLbl), "Orbital (%.0fs)", sim.OrbitalCooldown());
                if (DrawBtn("##OrbBtn", ImVec2(px, dkP0.y + 48.0f), ImVec2(powersW, 30.0f), oLbl, pal::Crimson, orbReady, fonts.small, dl, !orbReady)) {
                    actions.triggerOrbitalStrikeFromHud = true;
                }
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // 7. AI Commander Brain Card (when [B] AI Vision is active, inside click-capturing window)
    if (showAiOverlay) {
        const auto& cmd = sim.Commander();
        const float aw = 290.0f, ah = 158.0f;
        const float aiTopY = sim.IsSandbox() ? 228.0f : 72.0f;
        ImVec2 ap0(14.0f, aiTopY), ap1(14.0f + aw, aiTopY + ah);
        ImGui::SetNextWindowPos(ap0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(aw, ah), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##HelioAiBrainCard", nullptr, wFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawPanel(dl, ap0, ap1, pal::PlasmaViolet, 8.0f, 232);
            DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 10.0f), pal::LagoonTeal, "AI VISION: COMMANDER & A* GRID");
            char buf[96];
            std::snprintf(buf, sizeof(buf), "Stance: %s (Cap: %d%%)", cmd.stanceName.c_str(), cmd.counterPct);
            DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 32.0f), cmd.mercyActive ? pal::Emerald : pal::SolarGold, buf);
            dl->AddText(fonts.small, 0.0f, ImVec2(ap0.x + 12.0f, ap0.y + 52.0f), pal::IvoryText, cmd.counterReason.c_str(), nullptr, aw - 24.0f);

            // Spectrum Share Bars (R / G / B / W)
            float bx = ap0.x + 12.0f, by = ap0.y + 98.0f, bw = aw - 24.0f;
            float shares[4] = {cmd.redShare, cmd.greenShare, cmd.blueShare, cmd.whiteShare};
            ImU32 sCols[4] = {pal::Crimson, pal::Emerald, pal::LagoonTeal, pal::IvoryText};
            dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + 10.0f), IM_COL32(18, 20, 28, 220), 3.0f);
            float curX = bx;
            for (int s = 0; s < 4; ++s) {
                float seg = bw * std::clamp(shares[s], 0.0f, 1.0f);
                if (seg > 1.0f) dl->AddRectFilled(ImVec2(curX, by), ImVec2(curX + seg, by + 10.0f), sCols[s], 2.0f);
                curX += seg;
            }
            std::snprintf(buf, sizeof(buf), "Arena Fitness: %d/100  |  Relics: %d  |  Score: %d",
                          sim.ArenaFitnessScore(), sim.TotalRelics(), sim.HighScore());
            DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 120.0f), pal::BronzeBright, buf);
            DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 136.0f), pal::LagoonTeal, "Cyan lines = live A* laser-avoidance paths");
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // 8. Clash-of-Clans Style Spotlight Pop-Up Companion: LUX, the Prism Sprite
    if (!compact && sim.Mode() == HelioMode::Playing) {
        if (sim.LuxMessageRevision() != luxLastSeenRev_) {
            luxLastSeenRev_ = sim.LuxMessageRevision();
            if (!luxTipsMuted_) {
                luxPopupOpen_ = true;
                luxPopupAge_ = 0.0f;
            }
        }
        luxPopupAge_ += static_cast<float>(timeStep.LastRawDt());
        if (luxPopupOpen_ && luxPopupAge_ > 8.0f) {
            luxPopupOpen_ = false;
        }

        const float t = static_cast<float>(timeStep.SimTime());
        ImU32 moodCol = (sim.LuxMood() == 2) ? pal::Crimson : ((sim.LuxMood() == 3) ? pal::SolarGold : pal::LagoonTeal);

        // Compact circular avatar badge on Bottom-Left (always available to re-open)
        {
            ImVec2 bp0(16.0f, sh - 78.0f);
            ImGui::SetNextWindowPos(bp0, ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(64.0f, 64.0f), ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::SetNextWindowBgAlpha(0.0f);
            if (ImGui::Begin("##LuxBadge", nullptr, wFlags)) {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 c(bp0.x + 32.0f, bp0.y + 32.0f);
                ImGui::SetCursorScreenPos(bp0);
                if (ImGui::InvisibleButton("##LuxBadgeBtn", ImVec2(64.0f, 64.0f))) {
                    luxPopupOpen_ = !luxPopupOpen_;
                    luxPopupAge_ = 0.0f;
                    luxTipsMuted_ = false;
                }
                bool hov = ImGui::IsItemHovered();
                dl->AddCircleFilled(c, 27.0f, IM_COL32(12, 20, 32, 242), 28);
                dl->AddCircle(c, 27.0f, hov ? pal::SolarGold : moodCol, 28, hov ? 2.4f : 1.8f);
                dl->AddTriangleFilled(ImVec2(c.x, c.y - 18.0f), ImVec2(c.x + 13.0f, c.y + 2.0f), ImVec2(c.x - 13.0f, c.y + 2.0f), IM_COL32(72, 224, 255, 240));
                dl->AddTriangleFilled(ImVec2(c.x, c.y + 18.0f), ImVec2(c.x - 13.0f, c.y + 2.0f), ImVec2(c.x + 13.0f, c.y + 2.0f), IM_COL32(42, 165, 225, 240));
                dl->AddCircleFilled(ImVec2(c.x - 4.0f, c.y - 2.0f), 2.2f, IM_COL32(10, 15, 25, 255));
                dl->AddCircleFilled(ImVec2(c.x + 4.0f, c.y - 2.0f), 2.2f, IM_COL32(10, 15, 25, 255));
                DrawFontCentered(dl, fonts.small, ImVec2(c.x, bp0.y + 56.0f), pal::IvoryText, "LUX");
                if (!luxPopupOpen_) {
                    dl->AddCircleFilled(ImVec2(c.x + 19.0f, c.y - 19.0f), 5.5f, pal::SolarGold);
                }
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
        }

        // Sleek Compact Bottom-Left LUX Toast (NEVER blocks arena clicks or Relic Draft!)
        if (luxPopupOpen_ && !sim.IsRelicDraftOpen() && !showHelpModal) {
            float slide = std::min(1.0f, luxPopupAge_ / 0.24f);
            float ease = 1.0f - (1.0f - slide) * (1.0f - slide);
            float xOff = (1.0f - ease) * -26.0f;

            const float cw = std::min(404.0f, sw * 0.34f), ch = 96.0f;
            ImVec2 cp0(16.0f + xOff, sh - 202.0f);
            ImVec2 cp1(cp0.x + cw, cp0.y + ch);
            ImGui::SetNextWindowPos(cp0, ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(cw, ch), ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::SetNextWindowBgAlpha(0.0f);
            if (ImGui::Begin("##LuxSpotlight", nullptr, wFlags)) {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                DrawPanel(dl, cp0, cp1, moodCol, 10.0f, 238);

                float bob = std::sin(t * 3.4f) * 2.5f;
                ImVec2 lc(cp0.x + 34.0f, cp0.y + ch * 0.5f + bob);
                dl->AddCircleFilled(lc, 24.0f, IM_COL32(12, 20, 34, 245), 24);
                dl->AddCircle(lc, 24.0f, moodCol, 24, 2.2f);
                dl->AddTriangleFilled(ImVec2(lc.x, lc.y - 18.0f), ImVec2(lc.x + 14.0f, lc.y + 2.0f), ImVec2(lc.x - 14.0f, lc.y + 2.0f), IM_COL32(84, 232, 255, 242));
                dl->AddTriangleFilled(ImVec2(lc.x, lc.y + 18.0f), ImVec2(lc.x - 14.0f, lc.y + 2.0f), ImVec2(lc.x + 14.0f, lc.y + 2.0f), IM_COL32(42, 165, 225, 242));
                dl->AddCircleFilled(ImVec2(lc.x - 4.5f, lc.y - 2.0f), 2.3f, IM_COL32(10, 15, 25, 255));
                dl->AddCircleFilled(ImVec2(lc.x + 4.5f, lc.y - 2.0f), 2.3f, IM_COL32(10, 15, 25, 255));

                DrawFontText(dl, fonts.small, ImVec2(cp0.x + 68.0f, cp0.y + 8.0f), moodCol, "LUX  -  PRISM FOUNDRY GUIDE");
                if (fonts.small) ImGui::PushFont(fonts.small);
                dl->AddText(fonts.small, 0.0f, ImVec2(cp0.x + 68.0f, cp0.y + 28.0f), pal::IvoryText,
                            sim.LuxMessage().c_str(), nullptr, cw - 154.0f);
                if (fonts.small) ImGui::PopFont();

                if (DrawBtn("##LuxGotIt", ImVec2(cp1.x - 78.0f, cp1.y - 34.0f), ImVec2(68.0f, 24.0f), "OK", pal::Emerald, true, fonts.small, dl)) {
                    luxPopupOpen_ = false;
                }
                if (DrawBtn("##LuxMute", ImVec2(cp1.x - 78.0f, cp0.y + 10.0f), ImVec2(68.0f, 22.0f), "Mute", pal::BronzeDim, false, fonts.small, dl)) {
                    luxTipsMuted_ = true;
                    luxPopupOpen_ = false;
                }
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
        }
    }

    return actions;
}

} // namespace primordia::helioclast
