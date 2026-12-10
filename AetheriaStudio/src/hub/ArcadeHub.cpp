#include "hub/ArcadeHub.hpp"

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace primordia::hub {

namespace {

namespace pal {
    constexpr ImU32 BarBg         = IM_COL32(10, 13, 20, 240);
    constexpr ImU32 CardBg        = IM_COL32(15, 19, 29, 228);
    constexpr ImU32 CardHover     = IM_COL32(23, 29, 44, 242);
    constexpr ImU32 BronzeFrame   = IM_COL32(204, 162, 88, 175);
    constexpr ImU32 BronzeBright  = IM_COL32(244, 204, 122, 248);
    constexpr ImU32 IvoryText     = IM_COL32(246, 242, 232, 252);
    constexpr ImU32 MutedText     = IM_COL32(166, 174, 190, 232);
    constexpr ImU32 EmeraldPlay   = IM_COL32(16, 185, 110, 255);
    constexpr ImU32 EmeraldHover  = IM_COL32(28, 212, 132, 255);
    constexpr ImU32 LagoonTeal    = IM_COL32(56, 212, 228, 255);
    constexpr ImU32 MoltenEmber   = IM_COL32(245, 112, 42, 255);
    constexpr ImU32 PlasmaViolet  = IM_COL32(198, 92, 255, 255);
    constexpr ImU32 CrimsonAlert  = IM_COL32(245, 68, 86, 255);
}

ImVec2 CalcSz(ImFont* font, const char* text) {
    if (font) ImGui::PushFont(font);
    ImVec2 sz = ImGui::CalcTextSize(text);
    if (font) ImGui::PopFont();
    return sz;
}

void DrawTxt(ImDrawList* dl, ImFont* font, ImVec2 pos, ImU32 col, const char* text, bool shadow = true) {
    if (font) ImGui::PushFont(font);
    if (shadow) dl->AddText(ImVec2(pos.x + 1.2f, pos.y + 1.6f), IM_COL32(4, 5, 8, 220), text);
    dl->AddText(pos, col, text);
    if (font) ImGui::PopFont();
}

void DrawTxtCentered(ImDrawList* dl, ImFont* font, ImVec2 c, ImU32 col, const char* text) {
    ImVec2 sz = CalcSz(font, text);
    DrawTxt(dl, font, ImVec2(c.x - sz.x * 0.5f, c.y - sz.y * 0.5f), col, text);
}

bool DrawHubPill(const char* id, ImVec2 pos, ImVec2 sz, const char* lbl, ImU32 acc, bool active, ImFont* font, ImDrawList* dl, bool disabled = false) {
    ImGui::SetCursorScreenPos(pos);
    bool clk = ImGui::InvisibleButton(id, sz);
    bool hov = !disabled && ImGui::IsItemHovered();
    ImVec2 p1(pos.x + sz.x, pos.y + sz.y);
    ImU32 bg = disabled
        ? IM_COL32(13, 16, 24, 185)
        : (active ? IM_COL32(34, 44, 64, 246) : (hov ? IM_COL32(26, 33, 48, 236) : IM_COL32(17, 21, 31, 220)));
    ImU32 border = disabled
        ? IM_COL32(52, 58, 72, 130)
        : ((active || hov) ? acc : IM_COL32(72, 82, 106, 165));
    dl->AddRectFilled(pos, p1, bg, 8.0f);
    dl->AddRect(pos, p1, border, 8.0f, 0, active ? 1.9f : 1.1f);
    DrawTxtCentered(dl, font, ImVec2(pos.x + sz.x * 0.5f, pos.y + sz.y * 0.5f),
                    disabled ? IM_COL32(118, 124, 138, 190) : (active ? acc : pal::IvoryText), lbl);
    return !disabled && clk;
}

bool DrawPlayButton(const char* id, ImVec2 pos, ImVec2 sz, const char* lbl, ImFont* font, ImDrawList* dl) {
    ImGui::SetCursorScreenPos(pos);
    bool clk = ImGui::InvisibleButton(id, sz);
    bool hov = ImGui::IsItemHovered();
    ImVec2 p1(pos.x + sz.x, pos.y + sz.y);
    dl->AddRectFilled(ImVec2(pos.x, pos.y + 3.0f), ImVec2(p1.x, p1.y + 3.0f), IM_COL32(6, 40, 24, 185), 10.0f);
    dl->AddRectFilled(pos, p1, hov ? pal::EmeraldHover : pal::EmeraldPlay, 10.0f);
    dl->AddRect(pos, p1, IM_COL32(165, 255, 210, 170), 10.0f, 0, 1.4f);
    DrawTxtCentered(dl, font, ImVec2(pos.x + sz.x * 0.5f, pos.y + sz.y * 0.5f), IM_COL32(255, 255, 255, 255), lbl);
    return clk;
}

void DrawProgressBar(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float frac, ImU32 fillCol) {
    dl->AddRectFilled(p0, p1, IM_COL32(10, 14, 22, 230), 5.0f);
    float f = std::clamp(frac, 0.0f, 1.0f);
    if (f > 0.01f) {
        dl->AddRectFilled(p0, ImVec2(p0.x + (p1.x - p0.x) * f, p1.y), fillCol, 5.0f);
    }
    dl->AddRect(p0, p1, IM_COL32(95, 110, 138, 150), 5.0f, 0, 1.0f);
}

} // namespace

void ArcadeHub::LoadProfile() {
    std::error_code ec;
    if (!std::filesystem::exists("data/profile_save.json", ec)) return;
    try {
        std::ifstream f("data/profile_save.json");
        nlohmann::json j;
        f >> j;
        if (!j.is_object()) return;
        profile_.primordiaStars = std::clamp(j.value("primordia_stars", 0), 0, 36);
        profile_.helioBestWave = std::clamp(j.value("helio_best_wave", 0), 0, 999);
        profile_.helioBossesDefeated = std::clamp(j.value("helio_bosses_defeated", 0), 0, 9999);
        profile_.helioHighScore = std::clamp(j.value("helio_high_score", 0), 0, 99999999);
        profile_.savedGraphicsQuality = std::clamp(j.value("graphics_quality", -1), -1, 3);
        if (j.contains("audio_muted") || j.contains("master_volume") || j.contains("music_volume")) {
            profile_.hasSavedAudio = true;
            profile_.savedAudioMuted = j.value("audio_muted", false);
            profile_.savedMasterVolume = std::clamp(j.value("master_volume", 0.72f), 0.0f, 1.0f);
            profile_.savedMusicVolume = std::clamp(j.value("music_volume", 0.55f), 0.0f, 1.0f);
        }
    } catch (...) {}
}

void ArcadeHub::SaveProfile() const {
    try {
        std::error_code ec;
        std::filesystem::create_directories("data", ec);
        nlohmann::json j = {
            {"primordia_stars", profile_.primordiaStars},
            {"helio_best_wave", profile_.helioBestWave},
            {"helio_bosses_defeated", profile_.helioBossesDefeated},
            {"helio_high_score", profile_.helioHighScore},
            {"graphics_quality", profile_.savedGraphicsQuality},
            {"audio_muted", profile_.savedAudioMuted},
            {"master_volume", profile_.savedMasterVolume},
            {"music_volume", profile_.savedMusicVolume}
        };
        const std::filesystem::path tmpPath = "data/profile_save.json.tmp";
        const std::filesystem::path dstPath = "data/profile_save.json";
        {
            std::ofstream f(tmpPath, std::ios::trunc);
            if (!f.is_open()) return;
            f << j.dump(2);
            f.flush();
            if (!f.good()) return;
        }
        std::filesystem::rename(tmpPath, dstPath, ec);
        if (ec) {
            ec.clear();
            std::filesystem::remove(dstPath, ec);
            ec.clear();
            std::filesystem::rename(tmpPath, dstPath, ec);
        }
    } catch (...) {}
}

HubActions ArcadeHub::Draw(RenderConfig& config, const story::StoryState& storyState, const editor::UiFonts& fonts, int nextPrimSectorIdx) {
    HubActions actions;
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float sw = vp->Size.x;
    const float sh = vp->Size.y;
    const story::WarRoomStatus war = story::StoryManager::ComputeWarRoom(
        profile_.primordiaStars, profile_.helioBestWave, profile_.helioBossesDefeated);

    // Subtle atmospheric scrim (disabled in center on Hangar 3D tab so live 3D model shines!)
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    if (activeTab_ != 2) {
        bg->AddRectFilledMultiColor(
            ImVec2(0.0f, 0.0f), ImVec2(sw * 0.62f, sh),
            IM_COL32(7, 9, 15, 224), IM_COL32(7, 9, 15, 0),
            IM_COL32(7, 9, 15, 0),   IM_COL32(7, 9, 15, 224));
        bg->AddRectFilledMultiColor(
            ImVec2(0.0f, sh * 0.56f), ImVec2(sw, sh),
            IM_COL32(7, 9, 15, 0),   IM_COL32(7, 9, 15, 0),
            IM_COL32(7, 9, 15, 224), IM_COL32(7, 9, 15, 224));
    } else {
        bg->AddRectFilledMultiColor(
            ImVec2(0.0f, 0.0f), ImVec2(sw * 0.30f, sh),
            IM_COL32(7, 9, 15, 175), IM_COL32(7, 9, 15, 0),
            IM_COL32(7, 9, 15, 0),   IM_COL32(7, 9, 15, 175));
        bg->AddRectFilledMultiColor(
            ImVec2(sw * 0.70f, 0.0f), ImVec2(sw, sh),
            IM_COL32(7, 9, 15, 0),   IM_COL32(7, 9, 15, 175),
            IM_COL32(7, 9, 15, 175), IM_COL32(7, 9, 15, 0));
    }

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar
        | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;

    if (ImGui::Begin("##AetheriaCommandConsole", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // 1. TOP COMMAND NAVIGATION BAR (5 Tabs)
        const float navH = 54.0f;
        dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, navH), pal::BarBg);
        dl->AddLine(ImVec2(0.0f, navH), ImVec2(sw, navH), IM_COL32(204, 162, 88, 130), 1.3f);

        DrawTxt(dl, fonts.heading, ImVec2(20.0f, 15.0f), pal::BronzeBright, "AETHERIA STUDIO");

        const char* tabs[5] = {"War Room", "Campaigns", "Hangar 3D", "Story Archive", "Sandbox & Dev"};
        const float tabW = (sw < 1200.0f) ? 88.0f : 106.0f;
        float tx = (sw < 1200.0f) ? 204.0f : 230.0f;
        for (int t = 0; t < 5; ++t) {
            ImU32 acc = (t == 2) ? pal::EmeraldPlay : ((t == 3) ? pal::BronzeBright : pal::LagoonTeal);
            if (DrawHubPill(("##Tab" + std::to_string(t)).c_str(), ImVec2(tx, 11.0f), ImVec2(tabW, 32.0f),
                            tabs[t], acc, activeTab_ == t, fonts.small, dl)) {
                activeTab_ = t;
            }
            tx += tabW + 7.0f;
        }

        char profBuf[112];
        std::snprintf(profBuf, sizeof(profBuf), "War Effort: %d%%  |  Stars: %d/36  |  Wave: %d",
                      war.overallWarPct, profile_.primordiaStars, profile_.helioBestWave);
        ImVec2 pSz = CalcSz(fonts.small, profBuf);
        const float profX = sw - pSz.x - 392.0f;
        if (profX > tx + 10.0f) {
            DrawTxt(dl, fonts.small, ImVec2(profX, 19.0f), pal::MutedText, profBuf);
        }

        char gfxLbl[32];
        std::snprintf(gfxLbl, sizeof(gfxLbl), "GFX: %s", GraphicsQualityName(config.quality));
        if (DrawHubPill("##HubGfx", ImVec2(sw - 380.0f, 11.0f), ImVec2(100.0f, 32.0f),
                        gfxLbl, pal::EmeraldPlay, true, fonts.small, dl)) {
            int nextQ = (static_cast<int>(config.quality) + 1) % 4;
            ApplyGraphicsQualityPreset(config, static_cast<GraphicsQuality>(nextQ));
            profile_.savedGraphicsQuality = nextQ;
            SaveProfile();
        }

        const bool musicOn = (!config.audioMuted && config.musicVolume > 0.05f);
        if (DrawHubPill("##HubMusic", ImVec2(sw - 272.0f, 11.0f), ImVec2(80.0f, 32.0f),
                        musicOn ? "Music: ON" : "Music: OFF", pal::LagoonTeal, musicOn, fonts.small, dl)) {
            if (config.audioMuted) {
                config.audioMuted = false;
                config.musicVolume = 0.55f;
            } else {
                config.musicVolume = (config.musicVolume > 0.05f) ? 0.0f : 0.55f;
            }
            profile_.hasSavedAudio = true;
            profile_.savedAudioMuted = config.audioMuted;
            profile_.savedMasterVolume = config.masterVolume;
            profile_.savedMusicVolume = config.musicVolume;
            SaveProfile();
        }
        if (DrawHubPill("##HubMute", ImVec2(sw - 184.0f, 11.0f), ImVec2(76.0f, 32.0f),
                        config.audioMuted ? "Muted" : "Audio", pal::BronzeBright, !config.audioMuted, fonts.small, dl)) {
            config.audioMuted = !config.audioMuted;
            profile_.hasSavedAudio = true;
            profile_.savedAudioMuted = config.audioMuted;
            profile_.savedMasterVolume = config.masterVolume;
            profile_.savedMusicVolume = config.musicVolume;
            SaveProfile();
        }
        if (DrawHubPill("##HubQuit", ImVec2(sw - 100.0f, 11.0f), ImVec2(82.0f, 32.0f),
                        "Quit", pal::CrimsonAlert, false, fonts.small, dl)) {
            actions.quitApp = true;
        }

        const float padX = 32.0f;
        const int clampedSector = std::clamp(nextPrimSectorIdx, 0, 12);
        const bool hasStoryProgress = storyState.prologueSeen || clampedSector > 0
            || profile_.helioBestWave > 0 || profile_.helioBossesDefeated > 0;
        const bool act1Done = (clampedSector >= 5);
        const bool act2Done = (profile_.helioBossesDefeated >= 1 || profile_.helioBestWave >= 5);
        const bool storyDone = storyState.epilogueSeen || (clampedSector >= 12 && act2Done);
        char nextSectorCode[8];
        std::snprintf(nextSectorCode, sizeof(nextSectorCode), "L%02d", std::clamp(clampedSector + 1, 1, 12));

        // =====================================================================
        // TAB 0: WAR ROOM (Unified Story Spotlight + Two-Front Telemetry + 3 Cards)
        // =====================================================================
        if (activeTab_ == 0) {
            float hy = 72.0f;
            const float heroWrap = std::min(580.0f, sw * 0.49f);

            // Tech authenticity badge
            dl->AddRectFilled(ImVec2(padX, hy), ImVec2(padX + 448.0f, hy + 22.0f), IM_COL32(18, 36, 48, 220), 6.0f);
            dl->AddRect(ImVec2(padX, hy), ImVec2(padX + 448.0f, hy + 22.0f), pal::LagoonTeal, 6.0f, 0, 1.0f);
            DrawTxt(dl, fonts.small, ImVec2(padX + 10.0f, hy + 4.0f), pal::LagoonTeal,
                    "100% PROCEDURAL C++20 / OPENGL 4.6 ENGINE  |  NO GAME ENGINE");
            hy += 30.0f;

            char continueLbl[64];
            if (!hasStoryProgress) {
                std::snprintf(continueLbl, sizeof(continueLbl), "START STORY (ACT I)");
            } else if (storyDone) {
                std::snprintf(continueLbl, sizeof(continueLbl), "REPLAY EPILOGUE");
            } else if (!act1Done) {
                std::snprintf(continueLbl, sizeof(continueLbl), "CONTINUE: ACT I (L%02d)", clampedSector + 1);
            } else if (!act2Done) {
                std::snprintf(continueLbl, sizeof(continueLbl), "CONTINUE: ACT II (ORBIT)");
            } else {
                std::snprintf(continueLbl, sizeof(continueLbl), "CONTINUE: ACT III (L%02d)", std::min(clampedSector + 1, 12));
            }

            if (highlightedExp_ == 0) {
                DrawTxt(dl, fonts.small, ImVec2(padX, hy), pal::BronzeBright,
                        "THE DEFECTOR PROTOCOL  //  ACT II: ORBITAL FRONT (LUX-7)");
                hy += 20.0f;
                DrawTxt(dl, fonts.title, ImVec2(padX, hy), pal::IvoryText, "HELIOCLAST");
                hy += 50.0f;
                DrawTxt(dl, fonts.subtitle, ImVec2(padX, hy), pal::LagoonTeal, "P R I S M   F O U N D R Y");
                hy += 26.0f;
                dl->AddText(fonts.body, 0.0f, ImVec2(padX, hy), pal::MutedText,
                            "Command rogue orbital AI LUX-7 to split sunlight into RGB beams, trigger Thermal-Shock & Cryo-Shatter alchemy, and halt A.E.G.I.S.'s Eclipse Sovereign before it sterilizes Veridia.",
                            nullptr, heroWrap);
                hy += 66.0f;
                if (DrawPlayButton("##HeroStory", ImVec2(padX, hy), ImVec2(246.0f, 44.0f), continueLbl, fonts.body, dl)) {
                    if (!hasStoryProgress) actions.playStoryPrologue = true;
                    else actions.continueStory = true;
                }
                if (hasStoryProgress) {
                    if (DrawHubPill("##HeroNewStory", ImVec2(padX + 256.0f, hy + 3.0f), ImVec2(118.0f, 38.0f), "New Story", pal::MoltenEmber, false, fonts.small, dl)) {
                        actions.newStoryFromStart = true;
                    }
                    if (DrawHubPill("##HeroPlayHelio", ImVec2(padX + 382.0f, hy + 3.0f), ImVec2(142.0f, 38.0f), "Play Helioclast", pal::LagoonTeal, false, fonts.small, dl)) {
                        actions.launchHelioclast = true; actions.helioArena = 0;
                    }
                } else {
                    if (DrawHubPill("##HeroPlayHelio", ImVec2(padX + 256.0f, hy + 3.0f), ImVec2(154.0f, 38.0f), "Play Helioclast", pal::LagoonTeal, false, fonts.small, dl)) {
                        actions.launchHelioclast = true; actions.helioArena = 0;
                    }
                    if (DrawHubPill("##HeroHangar", ImVec2(padX + 418.0f, hy + 3.0f), ImVec2(114.0f, 38.0f), "3D Hangar", pal::BronzeBright, false, fonts.small, dl)) {
                        activeTab_ = 2;
                    }
                }
            } else {
                DrawTxt(dl, fonts.small, ImVec2(padX, hy), pal::MoltenEmber,
                        "THE DEFECTOR PROTOCOL  //  ACT I & III: SURFACE FRONT (KAI-0)");
                hy += 20.0f;
                DrawTxt(dl, fonts.title, ImVec2(padX, hy), pal::IvoryText, "PRIMORDIA");
                hy += 50.0f;
                DrawTxt(dl, fonts.subtitle, ImVec2(padX, hy), pal::MoltenEmber, "A S H   &   T I D E");
                hy += 26.0f;
                dl->AddText(fonts.body, 0.0f, ImVec2(padX, hy), pal::MutedText,
                            "Awaken as defector geo-manipulator KAI-0: sculpt islands, quench erupting magma into Obsidian seawalls, freeze tsunamis, and defend human colonists from Directorate terraforming weapons.",
                            nullptr, heroWrap);
                hy += 66.0f;
                if (DrawPlayButton("##HeroStoryP", ImVec2(padX, hy), ImVec2(246.0f, 44.0f), continueLbl, fonts.body, dl)) {
                    if (!hasStoryProgress) actions.playStoryPrologue = true;
                    else actions.continueStory = true;
                }
                if (hasStoryProgress) {
                    if (DrawHubPill("##HeroNewStoryP", ImVec2(padX + 256.0f, hy + 3.0f), ImVec2(118.0f, 38.0f), "New Story", pal::MoltenEmber, false, fonts.small, dl)) {
                        actions.newStoryFromStart = true;
                    }
                    char playPrimLbl[32];
                    std::snprintf(playPrimLbl, sizeof(playPrimLbl), "Play %s", nextSectorCode);
                    if (DrawHubPill("##HeroPlayPrim", ImVec2(padX + 382.0f, hy + 3.0f), ImVec2(142.0f, 38.0f), playPrimLbl, pal::BronzeBright, false, fonts.small, dl)) {
                        actions.launchPrimordia = true; actions.primordiaLevel = nextSectorCode;
                    }
                } else {
                    if (DrawHubPill("##HeroPlayPrim", ImVec2(padX + 256.0f, hy + 3.0f), ImVec2(154.0f, 38.0f), "Skip to L01", pal::MoltenEmber, false, fonts.small, dl)) {
                        actions.launchPrimordia = true; actions.primordiaLevel = "L01";
                    }
                    if (DrawHubPill("##HeroHangarP", ImVec2(padX + 418.0f, hy + 3.0f), ImVec2(114.0f, 38.0f), "3D Hangar", pal::BronzeBright, false, fonts.small, dl)) {
                        activeTab_ = 2;
                    }
                }
            }

            // TOP-RIGHT TWO-FRONT WAR ROOM PANEL (Cross-Game Synergy & Campaign Status)
            const float wrW = std::min(388.0f, sw * 0.34f);
            const float wrH = 306.0f;
            ImVec2 wr0(sw - padX - wrW, 72.0f);
            ImVec2 wr1(wr0.x + wrW, wr0.y + wrH);
            dl->AddRectFilled(wr0, wr1, IM_COL32(12, 16, 26, 232), 12.0f);
            dl->AddRect(wr0, wr1, pal::BronzeFrame, 12.0f, 0, 1.5f);
            DrawTxt(dl, fonts.body, ImVec2(wr0.x + 16.0f, wr0.y + 12.0f), pal::BronzeBright, "TWO-FRONT WAR ROOM");
            char ovBuf[32];
            std::snprintf(ovBuf, sizeof(ovBuf), "SYNC %d%%", war.overallWarPct);
            ImVec2 ovSz = CalcSz(fonts.small, ovBuf);
            DrawTxt(dl, fonts.small, ImVec2(wr1.x - ovSz.x - 16.0f, wr0.y + 15.0f), pal::EmeraldPlay, ovBuf);

            // 4-Act Unified Story Roadmap (ACT 1: L01-05 -> ACT 2: ORBIT -> ACT 3: L06-12 -> EPILOGUE)
            const float stY = wr0.y + 212.0f;
            const bool actDone[4] = {act1Done, act2Done, clampedSector >= 12, storyDone};
            const int activeAct = !act1Done ? 0 : (!act2Done ? 1 : (!storyDone ? 2 : 3));
            const char* actLbl[4] = {"ACT1 L1-5", "ACT2 ORB", "ACT3 L6-12", "EPILOGUE"};
            const float pipW = (wrW - 32.0f - 12.0f) / 4.0f;
            for (int b = 0; b < 4; ++b) {
                ImVec2 bp0(wr0.x + 16.0f + static_cast<float>(b) * (pipW + 4.0f), stY);
                ImVec2 bp1(bp0.x + pipW, stY + 22.0f);
                const bool isCur = (b == activeAct && !storyDone);
                ImU32 bCol = actDone[b] ? pal::EmeraldPlay : (isCur ? pal::BronzeBright : IM_COL32(76, 86, 108, 190));
                ImU32 bgCol = actDone[b] ? IM_COL32(20, 62, 46, 220) : (isCur ? IM_COL32(58, 44, 18, 225) : IM_COL32(18, 22, 34, 210));
                dl->AddRectFilled(bp0, bp1, bgCol, 4.0f);
                dl->AddRect(bp0, bp1, bCol, 4.0f, 0, isCur ? 1.8f : 1.2f);
                ImVec2 bSz = CalcSz(fonts.small, actLbl[b]);
                DrawTxt(dl, fonts.small, ImVec2((bp0.x + bp1.x - bSz.x) * 0.5f, (bp0.y + bp1.y - bSz.y) * 0.5f),
                        (actDone[b] || isCur) ? pal::IvoryText : pal::MutedText, actLbl[b]);
            }
            char nextHint[96];
            if (!hasStoryProgress) {
                std::snprintf(nextHint, sizeof(nextHint), "Act I: PRIMORDIA L01-L05 -> shifts to HELIOCLAST!");
            } else if (!act1Done) {
                std::snprintf(nextHint, sizeof(nextHint), "Act I (%d/5): Shifts to HELIOCLAST after Sector L05!", clampedSector);
            } else if (!act2Done) {
                std::snprintf(nextHint, sizeof(nextHint), "Act II Ready: Shift to HELIOCLAST & defeat Boss!");
            } else if (!storyDone) {
                std::snprintf(nextHint, sizeof(nextHint), "Act III: Clear Veridia L06-L12 (or Wave 20)!");
            } else {
                std::snprintf(nextHint, sizeof(nextHint), "Story Complete: Dawn Over Veridia unlocked!");
            }
            DrawTxt(dl, fonts.small, ImVec2(wr0.x + 16.0f, stY + 28.0f), pal::BronzeBright, nextHint);
            char sBuf[64];
            std::snprintf(sBuf, sizeof(sBuf), "Surface Stability (Veridia): %d%%  (%d/36 Stars)",
                          war.surfaceStabilityPct, profile_.primordiaStars);
            DrawTxt(dl, fonts.small, ImVec2(wr0.x + 16.0f, wr0.y + 42.0f), pal::IvoryText, sBuf);
            DrawProgressBar(dl, ImVec2(wr0.x + 16.0f, wr0.y + 62.0f), ImVec2(wr1.x - 16.0f, wr0.y + 72.0f),
                            static_cast<float>(war.surfaceStabilityPct) / 100.0f, pal::MoltenEmber);

            // Orbital Integrity bar
            char oBuf[64];
            std::snprintf(oBuf, sizeof(oBuf), "Orbital Integrity (Foundry): %d%%  (Wave %d/20)",
                          war.orbitalIntegrityPct, profile_.helioBestWave);
            DrawTxt(dl, fonts.small, ImVec2(wr0.x + 16.0f, wr0.y + 82.0f), pal::IvoryText, oBuf);
            DrawProgressBar(dl, ImVec2(wr0.x + 16.0f, wr0.y + 102.0f), ImVec2(wr1.x - 16.0f, wr0.y + 112.0f),
                            static_cast<float>(war.orbitalIntegrityPct) / 100.0f, pal::LagoonTeal);

            // Cross-Front Perks
            DrawTxt(dl, fonts.small, ImVec2(wr0.x + 16.0f, wr0.y + 124.0f), pal::BronzeBright, "CROSS-FRONT SYNERGY PERKS");
            DrawTxt(dl, fonts.small, ImVec2(wr0.x + 16.0f, wr0.y + 144.0f),
                    war.tectonicCapacitorUnlocked ? pal::EmeraldPlay : pal::MutedText,
                    war.tectonicCapacitorUnlocked
                        ? "[ACTIVE] Tectonic Capacitor: +12% Helio Laser Wattage"
                        : "[LOCKED] Earn 3 Stars in Primordia -> +12% Helio Wattage");
            DrawTxt(dl, fonts.small, ImVec2(wr0.x + 16.0f, wr0.y + 164.0f),
                    war.orbitalCryoBeamUnlocked ? pal::EmeraldPlay : pal::MutedText,
                    war.orbitalCryoBeamUnlocked
                        ? "[ACTIVE] Orbital Cryo-Beam: +25% Cryo-Lock Duration"
                        : "[LOCKED] Reach Wave 3 in Helioclast -> +25% Cryo-Lock");

            // Loadout + Decisions quick summary
            char ldBuf[96];
            std::snprintf(ldBuf, sizeof(ldBuf), "Core: %s (%s)  |  Deck: %s",
                          story::StoryManager::CoreChassisName(storyState.coreChassis),
                          story::StoryManager::CoreColorName(storyState.coreColorTheme),
                          story::StoryManager::FoundryThemeName(storyState.foundryTheme));
            DrawTxt(dl, fonts.small, ImVec2(wr0.x + 16.0f, wr0.y + 190.0f), pal::LagoonTeal, ldBuf);

            if (DrawHubPill("##WrArchive", ImVec2(wr0.x + 16.0f, wr1.y - 38.0f), ImVec2((wrW - 40.0f) * 0.5f, 28.0f),
                            "Story Archive & Logs", pal::BronzeBright, false, fonts.small, dl)) {
                activeTab_ = 3;
            }
            if (DrawHubPill("##WrHangar", ImVec2(wr0.x + 24.0f + (wrW - 40.0f) * 0.5f, wr1.y - 38.0f), ImVec2((wrW - 40.0f) * 0.5f, 28.0f),
                            "Customize Loadout", pal::EmeraldPlay, false, fonts.small, dl)) {
                activeTab_ = 2;
            }

            // BOTTOM 3 EXPERIENCE / SHOWCASE CARDS
            const float cardY = std::max(sh - 246.0f, 344.0f);
            const float cardH = 220.0f;
            const float gap = 18.0f;
            const float totalW = sw - padX * 2.0f;
            const float cardW = (totalW - gap * 2.0f) / 3.0f;

            // Card 1: HELIOCLAST
            {
                ImVec2 c0(padX, cardY), c1(padX + cardW, cardY + cardH);
                ImGui::SetCursorScreenPos(c0);
                ImGui::InvisibleButton("##CardHelio", ImVec2(cardW, cardH - 50.0f));
                bool hov = ImGui::IsItemHovered();
                if (hov && highlightedExp_ != 0) { highlightedExp_ = 0; actions.previewExperience = 0; }
                if (ImGui::IsItemClicked()) { actions.launchHelioclast = true; actions.helioArena = 0; }
                dl->AddRectFilled(c0, c1, (highlightedExp_ == 0 || hov) ? pal::CardHover : pal::CardBg, 12.0f);
                dl->AddRect(c0, c1, highlightedExp_ == 0 ? pal::LagoonTeal : IM_COL32(75, 84, 108, 175), 12.0f, 0, highlightedExp_ == 0 ? 2.2f : 1.2f);

                ImVec2 art1(c1.x - 12.0f, c0.y + 80.0f);
                dl->AddRectFilled(ImVec2(c0.x + 12.0f, c0.y + 12.0f), art1, IM_COL32(10, 14, 24, 240), 8.0f);
                ImVec2 pc((c0.x + c1.x) * 0.5f, c0.y + 46.0f);
                dl->AddLine(ImVec2(c0.x + 24.0f, pc.y), pc, IM_COL32(255, 245, 220, 240), 3.0f);
                dl->AddLine(pc, ImVec2(c1.x - 24.0f, pc.y - 18.0f), IM_COL32(255, 68, 52, 240), 2.5f);
                dl->AddLine(pc, ImVec2(c1.x - 24.0f, pc.y),         IM_COL32(52, 255, 112, 240), 2.5f);
                dl->AddLine(pc, ImVec2(c1.x - 24.0f, pc.y + 18.0f), IM_COL32(58, 165, 255, 240), 2.5f);
                dl->AddTriangleFilled(ImVec2(pc.x, pc.y - 15.0f), ImVec2(pc.x + 14.0f, pc.y + 11.0f), ImVec2(pc.x - 14.0f, pc.y + 11.0f), IM_COL32(95, 232, 255, 220));

                DrawTxt(dl, fonts.body, ImVec2(c0.x + 16.0f, c0.y + 90.0f), pal::IvoryText, "HELIOCLAST: Orbital Front");
                DrawTxt(dl, fonts.small, ImVec2(c0.x + 16.0f, c0.y + 112.0f), pal::LagoonTeal, "RGB Lasers  |  Alchemy Combos  |  [F2] Deck POV");

                float bw = (cardW - 44.0f) / 3.0f;
                if (DrawHubPill("##HA1", ImVec2(c0.x + 14.0f, c1.y - 44.0f), ImVec2(bw, 30.0f), "Arena 1", pal::LagoonTeal, false, fonts.small, dl)) {
                    actions.launchHelioclast = true; actions.helioArena = 0;
                }
                if (DrawHubPill("##HA2", ImVec2(c0.x + 22.0f + bw, c1.y - 44.0f), ImVec2(bw, 30.0f), "Arena 2", pal::BronzeBright, false, fonts.small, dl)) {
                    actions.launchHelioclast = true; actions.helioArena = 1;
                }
                if (DrawHubPill("##HAS", ImVec2(c0.x + 30.0f + bw * 2.0f, c1.y - 44.0f), ImVec2(bw, 30.0f), "Sandbox", pal::PlasmaViolet, false, fonts.small, dl)) {
                    actions.launchHelioclast = true; actions.helioSandbox = true;
                }
            }

            // Card 2: PRIMORDIA
            {
                float cx = padX + cardW + gap;
                ImVec2 c0(cx, cardY), c1(cx + cardW, cardY + cardH);
                ImGui::SetCursorScreenPos(c0);
                ImGui::InvisibleButton("##CardPrim", ImVec2(cardW, cardH - 50.0f));
                bool hov = ImGui::IsItemHovered();
                if (hov && highlightedExp_ != 1) { highlightedExp_ = 1; actions.previewExperience = 1; }
                if (ImGui::IsItemClicked()) { actions.launchPrimordia = true; actions.primordiaLevel = nextSectorCode; }
                dl->AddRectFilled(c0, c1, (highlightedExp_ == 1 || hov) ? pal::CardHover : pal::CardBg, 12.0f);
                dl->AddRect(c0, c1, highlightedExp_ == 1 ? pal::MoltenEmber : IM_COL32(75, 84, 108, 175), 12.0f, 0, highlightedExp_ == 1 ? 2.2f : 1.2f);

                ImVec2 art1(c1.x - 12.0f, c0.y + 80.0f);
                dl->AddRectFilled(ImVec2(c0.x + 12.0f, c0.y + 12.0f), art1, IM_COL32(14, 22, 34, 240), 8.0f);
                ImVec2 vc((c0.x + c1.x) * 0.5f, c0.y + 68.0f);
                dl->AddTriangleFilled(ImVec2(vc.x - 42.0f, vc.y), ImVec2(vc.x, vc.y - 44.0f), ImVec2(vc.x + 42.0f, vc.y), IM_COL32(72, 64, 58, 255));
                dl->AddCircleFilled(ImVec2(vc.x, vc.y - 42.0f), 7.5f, pal::MoltenEmber);
                dl->AddRectFilled(ImVec2(c0.x + 12.0f, c0.y + 66.0f), art1, IM_COL32(18, 92, 138, 220), 6.0f);

                DrawTxt(dl, fonts.body, ImVec2(c0.x + 16.0f, c0.y + 90.0f), pal::IvoryText, "PRIMORDIA: Surface Front");
                DrawTxt(dl, fonts.small, ImVec2(c0.x + 16.0f, c0.y + 112.0f), pal::MoltenEmber, "12 Sectors  |  Water+Lava Sim  |  [F2] Scout POV");

                float bw = (cardW - 44.0f) / 3.0f;
                char pCardLbl[24];
                std::snprintf(pCardLbl, sizeof(pCardLbl), "Play %s", nextSectorCode);
                if (DrawHubPill("##PCamp", ImVec2(c0.x + 14.0f, c1.y - 44.0f), ImVec2(bw, 30.0f), pCardLbl, pal::MoltenEmber, false, fonts.small, dl)) {
                    actions.launchPrimordia = true; actions.primordiaLevel = nextSectorCode;
                }
                if (DrawHubPill("##PMap", ImVec2(c0.x + 22.0f + bw, c1.y - 44.0f), ImVec2(bw, 30.0f), "12 Sectors", pal::LagoonTeal, false, fonts.small, dl)) {
                    actions.launchPrimordia = true; actions.primordiaCampaignMap = true;
                }
                if (DrawHubPill("##PSand", ImVec2(c0.x + 30.0f + bw * 2.0f, c1.y - 44.0f), ImVec2(bw, 30.0f), "Sandbox", pal::EmeraldPlay, false, fonts.small, dl)) {
                    actions.launchPrimordia = true; actions.primordiaSandbox = true;
                }
            }

            // Card 3: INSTANT SHOWCASE & DEV STUDIO
            {
                float cx = padX + (cardW + gap) * 2.0f;
                ImVec2 c0(cx, cardY), c1(cx + cardW, cardY + cardH);
                dl->AddRectFilled(c0, c1, pal::CardBg, 12.0f);
                dl->AddRect(c0, c1, pal::BronzeFrame, 12.0f, 0, 1.3f);
                DrawTxt(dl, fonts.body, ImVec2(c0.x + 16.0f, c0.y + 14.0f), pal::BronzeBright, "INSTANT TECH SHOWCASE");
                DrawTxt(dl, fonts.small, ImVec2(c0.x + 16.0f, c0.y + 36.0f), pal::MutedText, "One-click presets for live demo & graphics inspection");

                float bw = (cardW - 36.0f) * 0.5f;
                if (DrawHubPill("##LabF9", ImVec2(c0.x + 14.0f, c0.y + 68.0f), ImVec2(bw, 36.0f), "[F9] Lava Shafts", pal::MoltenEmber, false, fonts.small, dl)) {
                    actions.launchPrimordia = true; actions.primordiaDemoPreset = 9;
                }
                if (DrawHubPill("##LabF10", ImVec2(c0.x + 22.0f + bw, c0.y + 68.0f), ImVec2(bw, 36.0f), "[F10] Storm Wave", pal::LagoonTeal, false, fonts.small, dl)) {
                    actions.launchPrimordia = true; actions.primordiaDemoPreset = 10;
                }
                if (DrawHubPill("##LabTabH", ImVec2(c0.x + 14.0f, c0.y + 114.0f), ImVec2(bw, 36.0f), "Helio Dev Studio", pal::BronzeBright, false, fonts.small, dl)) {
                    actions.openHelioInspector = true;
                }
                if (DrawHubPill("##LabTabP", ImVec2(c0.x + 22.0f + bw, c0.y + 114.0f), ImVec2(bw, 36.0f), "Prim Dev Studio", pal::EmeraldPlay, false, fonts.small, dl)) {
                    actions.openInspector = true;
                }
                if (DrawHubPill("##LabBoss", ImVec2(c0.x + 14.0f, c0.y + 160.0f), ImVec2(cardW - 28.0f, 36.0f), "HELIOCLAST Eclipse Sovereign Boss Showcase", pal::PlasmaViolet, false, fonts.small, dl)) {
                    actions.launchHelioclast = true; actions.helioBossShowcase = true;
                }
            }
        }
        // =====================================================================
        // TAB 1: CAMPAIGNS (Direct Orbital & Surface Mission Deployment)
        // =====================================================================
        else if (activeTab_ == 1) {
            DrawTxt(dl, fonts.heading, ImVec2(padX, 72.0f), pal::BronzeBright, "THE DEFECTOR PROTOCOL  //  CAMPAIGN DEPLOYMENT");
            DrawTxt(dl, fonts.small, ImVec2(padX, 100.0f), pal::MutedText,
                    "Fight on both fronts simultaneously. Progress in one theater unlocks live tactical perks in the other.");

            const float colW = (sw - padX * 2.0f - 24.0f) * 0.5f;
            const float cy = 132.0f;
            const float ch = sh - cy - 26.0f;

            // Left Column: HELIOCLAST
            ImVec2 h0(padX, cy), h1(padX + colW, cy + ch);
            dl->AddRectFilled(h0, h1, pal::CardBg, 14.0f);
            dl->AddRect(h0, h1, pal::LagoonTeal, 14.0f, 0, 1.8f);
            DrawTxt(dl, fonts.heading, ImVec2(h0.x + 22.0f, h0.y + 18.0f), pal::IvoryText, "ORBITAL FRONT: HELIOCLAST");
            DrawTxt(dl, fonts.small, ImVec2(h0.x + 22.0f, h0.y + 46.0f), pal::LagoonTeal, "Unit LUX-7  |  Optical Laser Physics  |  3-Path 5-2-0 Upgrades");
            dl->AddText(fonts.body, 0.0f, ImVec2(h0.x + 22.0f, h0.y + 74.0f), pal::MutedText,
                        "Aim Heliostat Mirrors, disperse sunlight into RGB & 5-beam Pentaprisms, combine cross-beam Alchemy reactions, and shatter A.E.G.I.S.'s Eclipse Sovereign dreadnought.",
                        nullptr, colW - 44.0f);

            const char* aNames[3] = {
                "Arena 1: Solar Observatory (2 Lanes - Entry Sector)",
                "Arena 2: Twin Eclipse Foundry (Cross-Beam Corridor)",
                "Arena 3: Shattered Prism Citadel (3-Lane Core Defense)"
            };
            for (int a = 0; a < 3; ++a) {
                float ay = h0.y + 156.0f + static_cast<float>(a) * 56.0f;
                if (DrawHubPill(("##ExpHA" + std::to_string(a)).c_str(), ImVec2(h0.x + 22.0f, ay), ImVec2(colW - 44.0f, 44.0f),
                                aNames[a], a == 0 ? pal::EmeraldPlay : pal::LagoonTeal, false, fonts.body, dl)) {
                    actions.launchHelioclast = true; actions.helioArena = a;
                }
            }
            if (DrawPlayButton("##ExpHelioPlay", ImVec2(h0.x + 22.0f, h1.y - 64.0f), ImVec2(colW - 44.0f, 44.0f), "DEPLOY TO PRISM FOUNDRY", fonts.body, dl)) {
                actions.launchHelioclast = true; actions.helioArena = 0;
            }

            // Right Column: PRIMORDIA
            ImVec2 p0(padX + colW + 24.0f, cy), p1(p0.x + colW, cy + ch);
            dl->AddRectFilled(p0, p1, pal::CardBg, 14.0f);
            dl->AddRect(p0, p1, pal::MoltenEmber, 14.0f, 0, 1.8f);
            DrawTxt(dl, fonts.heading, ImVec2(p0.x + 22.0f, p0.y + 18.0f), pal::IvoryText, "SURFACE FRONT: PRIMORDIA");
            DrawTxt(dl, fonts.small, ImVec2(p0.x + 22.0f, p0.y + 46.0f), pal::MoltenEmber, "Unit KAI-0  |  Dual-Fluid Terrain Sim  |  12 Story Sectors");
            dl->AddText(fonts.body, 0.0f, ImVec2(p0.x + 22.0f, p0.y + 74.0f), pal::MutedText,
                        "Sculpt shorelines, quench volcanic lava into solid Obsidian seawalls, freeze storm tsunamis, and activate Colony Terra-Relays across Veridia's 768m ocean archipelago.",
                        nullptr, colW - 44.0f);

            // All 12 Primordia Story Sectors aligned with Unified Acts:
            // Act I: L01-L05 -> (Act II: HELIOCLAST Orbital Front) -> Act III: L06-L12
            const char* allIds[12] = {"L01","L02","L03","L04","L05","L06","L07","L08","L09","L10","L11","L12"};
            struct SectorRow { const char* hdr; int startIdx; int count; };
            const SectorRow rows[3] = {
                {"ACT I: SURFACE AWAKENING (L01-L05)", 0, 5},
                {"ACT III: MANTLE COLLAPSE (L06-L09  -  POST-ACT II)", 5, 4},
                {"ACT III: CATACLYSM FINALE (L10-L12)", 9, 3}
            };
            for (int r = 0; r < 3; ++r) {
                float ay = p0.y + 146.0f + static_cast<float>(r) * 62.0f;
                DrawTxt(dl, fonts.small, ImVec2(p0.x + 22.0f, ay), pal::BronzeBright, rows[r].hdr);
                const float cellW = (colW - 44.0f - 6.0f * static_cast<float>(rows[r].count - 1)) / static_cast<float>(rows[r].count);
                for (int c = 0; c < rows[r].count; ++c) {
                    int idx = rows[r].startIdx + c;
                    ImVec2 bp(p0.x + 22.0f + static_cast<float>(c) * (cellW + 6.0f), ay + 18.0f);
                    bool highlight = (idx == std::min(clampedSector, 11));
                    if (DrawHubPill(("##ExpPL" + std::to_string(idx)).c_str(), bp, ImVec2(cellW, 34.0f),
                                    allIds[idx], highlight ? pal::EmeraldPlay : pal::MoltenEmber, highlight, fonts.small, dl)) {
                        actions.launchPrimordia = true; actions.primordiaLevel = allIds[idx];
                    }
                }
            }
            if (DrawPlayButton("##ExpPrimMap", ImVec2(p0.x + 22.0f, p1.y - 64.0f), ImVec2(colW - 44.0f, 44.0f), "OPEN 12-SECTOR VERIDIA MAP", fonts.body, dl)) {
                actions.launchPrimordia = true; actions.primordiaCampaignMap = true;
            }
        }
        // =====================================================================
        // TAB 2: HANGAR 3D (LIVE 3D GEO-CORE & FOUNDRY CUSTOMIZER!)
        // =====================================================================
        else if (activeTab_ == 2) {
            const float sideW = std::min(346.0f, sw * 0.285f);
            const float topY = 70.0f;
            const float panelH = sh - topY - 22.0f;

            // Top-center Preview Camera Switcher (leaves center 3D model unobstructed!)
            const float swW = 368.0f;
            const float swX = (sw - swW) * 0.5f;
            dl->AddRectFilled(ImVec2(swX, topY), ImVec2(swX + swW, topY + 42.0f), pal::BarBg, 10.0f);
            dl->AddRect(ImVec2(swX, topY), ImVec2(swX + swW, topY + 42.0f), pal::BronzeFrame, 10.0f, 0, 1.3f);
            if (DrawHubPill("##PrevPrim", ImVec2(swX + 6.0f, topY + 5.0f), ImVec2(174.0f, 32.0f),
                            "3D View: KAI-0 Core", pal::EmeraldPlay, highlightedExp_ == 1, fonts.small, dl)) {
                highlightedExp_ = 1;
                actions.previewExperience = 1;
            }
            if (DrawHubPill("##PrevHelio", ImVec2(swX + 188.0f, topY + 5.0f), ImVec2(174.0f, 32.0f),
                            "3D View: Prism Foundry", pal::LagoonTeal, highlightedExp_ == 0, fonts.small, dl)) {
                highlightedExp_ = 0;
                actions.previewExperience = 0;
            }

            // Bottom-center LIVE 3D CAPTION + DEPLOY CTA
            const float ctaW = 340.0f;
            const float ctaX = (sw - ctaW) * 0.5f;
            const float ctaY = sh - 102.0f;
            dl->AddRectFilled(ImVec2(ctaX, ctaY), ImVec2(ctaX + ctaW, ctaY + 82.0f), IM_COL32(10, 14, 22, 224), 12.0f);
            dl->AddRect(ImVec2(ctaX, ctaY), ImVec2(ctaX + ctaW, ctaY + 82.0f),
                        highlightedExp_ == 1 ? pal::EmeraldPlay : pal::LagoonTeal, 12.0f, 0, 1.5f);
            if (highlightedExp_ == 1) {
                char cap[96];
                std::snprintf(cap, sizeof(cap), "LIVE 3D: %s  |  %s",
                              story::StoryManager::CoreChassisName(config.coreChassis),
                              story::StoryManager::CoreColorName(config.coreColorTheme));
                DrawTxtCentered(dl, fonts.small, ImVec2(sw * 0.5f, ctaY + 18.0f), pal::EmeraldPlay, cap);
                if (DrawPlayButton("##HangarDeployP", ImVec2(ctaX + 16.0f, ctaY + 34.0f), ImVec2(ctaW - 32.0f, 38.0f),
                                   "DEPLOY KAI-0 TO VERIDIA", fonts.body, dl)) {
                    actions.launchPrimordia = true; actions.primordiaLevel = nextSectorCode;
                }
            } else {
                char cap[96];
                std::snprintf(cap, sizeof(cap), "LIVE 3D: %s  |  %s",
                              story::StoryManager::FoundryThemeName(config.foundryTheme),
                              story::StoryManager::HelioLoadoutName(config.helioLoadout));
                DrawTxtCentered(dl, fonts.small, ImVec2(sw * 0.5f, ctaY + 18.0f), pal::LagoonTeal, cap);
                if (DrawPlayButton("##HangarDeployH", ImVec2(ctaX + 16.0f, ctaY + 34.0f), ImVec2(ctaW - 32.0f, 38.0f),
                                   "DEPLOY LUX-7 TO FOUNDRY", fonts.body, dl)) {
                    actions.launchHelioclast = true; actions.helioArena = 0;
                }
            }

            // LEFT PANEL: PRIMORDIA KAI-0 GEO-CORE CUSTOMIZER
            ImVec2 lp0(20.0f, topY), lp1(20.0f + sideW, topY + panelH);
            dl->AddRectFilled(lp0, lp1, pal::CardBg, 14.0f);
            dl->AddRect(lp0, lp1, highlightedExp_ == 1 ? pal::EmeraldPlay : pal::BronzeFrame, 14.0f, 0, highlightedExp_ == 1 ? 2.0f : 1.2f);
            float ly = lp0.y + 14.0f;
            DrawTxt(dl, fonts.heading, ImVec2(lp0.x + 16.0f, ly), pal::EmeraldPlay, "KAI-0 GEO-CORE");
            ly += 24.0f;
            DrawTxt(dl, fonts.small, ImVec2(lp0.x + 16.0f, ly), pal::MutedText, "Surface Unit Chassis, Energy & Module");
            ly += 26.0f;

            DrawTxt(dl, fonts.small, ImVec2(lp0.x + 16.0f, ly), pal::BronzeBright, "3D CHASSIS GEOMETRY");
            ly += 20.0f;
            float bw2 = (sideW - 40.0f) * 0.5f;
            for (int c = 0; c < 4; ++c) {
                float bx = lp0.x + 16.0f + static_cast<float>(c % 2) * (bw2 + 8.0f);
                float by = ly + static_cast<float>(c / 2) * 38.0f;
                if (DrawHubPill(("##CoreCh" + std::to_string(c)).c_str(), ImVec2(bx, by), ImVec2(bw2, 32.0f),
                                story::StoryManager::CoreChassisName(c), pal::EmeraldPlay, config.coreChassis == c, fonts.small, dl)) {
                    config.coreChassis = c;
                    highlightedExp_ = 1;
                    actions.previewExperience = 1;
                    actions.customizationChanged = true;
                }
            }
            ly += 84.0f;

            DrawTxt(dl, fonts.small, ImVec2(lp0.x + 16.0f, ly), pal::BronzeBright, "CORE ENERGY THEME");
            ly += 20.0f;
            const ImU32 themeAcc[4] = {pal::EmeraldPlay, pal::BronzeBright, pal::LagoonTeal, pal::CrimsonAlert};
            for (int t = 0; t < 4; ++t) {
                float bx = lp0.x + 16.0f + static_cast<float>(t % 2) * (bw2 + 8.0f);
                float by = ly + static_cast<float>(t / 2) * 38.0f;
                if (DrawHubPill(("##CoreCol" + std::to_string(t)).c_str(), ImVec2(bx, by), ImVec2(bw2, 32.0f),
                                story::StoryManager::CoreColorName(t), themeAcc[t], config.coreColorTheme == t, fonts.small, dl)) {
                    config.coreColorTheme = t;
                    highlightedExp_ = 1;
                    actions.previewExperience = 1;
                    actions.customizationChanged = true;
                }
            }
            ly += 86.0f;

            DrawTxt(dl, fonts.small, ImVec2(lp0.x + 16.0f, ly), pal::BronzeBright, "TACTICAL MODULE (LIVE GAMEPLAY BUFF)");
            ly += 22.0f;
            for (int m = 0; m < 3; ++m) {
                bool act = (config.primModule == m);
                if (DrawHubPill(("##PrimMod" + std::to_string(m)).c_str(), ImVec2(lp0.x + 16.0f, ly), ImVec2(sideW - 32.0f, 34.0f),
                                story::StoryManager::PrimModuleName(m), pal::MoltenEmber, act, fonts.small, dl)) {
                    config.primModule = m;
                    highlightedExp_ = 1;
                    actions.previewExperience = 1;
                    actions.customizationChanged = true;
                }
                ly += 40.0f;
            }
            dl->AddRectFilled(ImVec2(lp0.x + 16.0f, ly + 4.0f), ImVec2(lp1.x - 16.0f, std::min(ly + 58.0f, lp1.y - 12.0f)), IM_COL32(10, 15, 24, 225), 8.0f);
            dl->AddText(fonts.small, 0.0f, ImVec2(lp0.x + 24.0f, ly + 12.0f), pal::IvoryText,
                        story::StoryManager::PrimModuleDesc(config.primModule), nullptr, sideW - 48.0f);

            // RIGHT PANEL: HELIOCLAST LUX-7 PRISM FOUNDRY CUSTOMIZER
            ImVec2 rp0(sw - 20.0f - sideW, topY), rp1(sw - 20.0f, topY + panelH);
            dl->AddRectFilled(rp0, rp1, pal::CardBg, 14.0f);
            dl->AddRect(rp0, rp1, highlightedExp_ == 0 ? pal::LagoonTeal : pal::BronzeFrame, 14.0f, 0, highlightedExp_ == 0 ? 2.0f : 1.2f);
            float ry = rp0.y + 14.0f;
            DrawTxt(dl, fonts.heading, ImVec2(rp0.x + 16.0f, ry), pal::LagoonTeal, "PRISM FOUNDRY");
            ry += 24.0f;
            DrawTxt(dl, fonts.small, ImVec2(rp0.x + 16.0f, ry), pal::MutedText, "Orbital Deck Materials & LUX-7 Loadout");
            ry += 26.0f;

            DrawTxt(dl, fonts.small, ImVec2(rp0.x + 16.0f, ry), pal::BronzeBright, "3D FOUNDRY DECK THEME");
            ry += 20.0f;
            const ImU32 deckAcc[4] = {pal::BronzeBright, pal::LagoonTeal, pal::CrimsonAlert, pal::IvoryText};
            for (int f = 0; f < 4; ++f) {
                float bx = rp0.x + 16.0f + static_cast<float>(f % 2) * (bw2 + 8.0f);
                float by = ry + static_cast<float>(f / 2) * 38.0f;
                if (DrawHubPill(("##FoundTh" + std::to_string(f)).c_str(), ImVec2(bx, by), ImVec2(bw2, 32.0f),
                                story::StoryManager::FoundryThemeName(f), deckAcc[f], config.foundryTheme == f, fonts.small, dl)) {
                    config.foundryTheme = f;
                    highlightedExp_ = 0;
                    actions.previewExperience = 0;
                    actions.customizationChanged = true;
                }
            }
            ry += 92.0f;

            DrawTxt(dl, fonts.small, ImVec2(rp0.x + 16.0f, ry), pal::BronzeBright, "COMMANDER LOADOUT (LIVE GAMEPLAY BUFF)");
            ry += 22.0f;
            for (int l = 0; l < 3; ++l) {
                bool act = (config.helioLoadout == l);
                if (DrawHubPill(("##HelioLd" + std::to_string(l)).c_str(), ImVec2(rp0.x + 16.0f, ry), ImVec2(sideW - 32.0f, 36.0f),
                                story::StoryManager::HelioLoadoutName(l), pal::PlasmaViolet, act, fonts.small, dl)) {
                    config.helioLoadout = l;
                    highlightedExp_ = 0;
                    actions.previewExperience = 0;
                    actions.customizationChanged = true;
                }
                ry += 42.0f;
            }
            dl->AddRectFilled(ImVec2(rp0.x + 16.0f, ry + 4.0f), ImVec2(rp1.x - 16.0f, std::min(ry + 62.0f, rp1.y - 12.0f)), IM_COL32(10, 15, 24, 225), 8.0f);
            dl->AddText(fonts.small, 0.0f, ImVec2(rp0.x + 24.0f, ry + 12.0f), pal::IvoryText,
                        story::StoryManager::HelioLoadoutDesc(config.helioLoadout), nullptr, sideW - 48.0f);

            // Cross-front bonus reminder at bottom of right panel
            float infoY = rp1.y - 78.0f;
            if (infoY > ry + 70.0f) {
                dl->AddLine(ImVec2(rp0.x + 16.0f, infoY - 8.0f), ImVec2(rp1.x - 16.0f, infoY - 8.0f), IM_COL32(72, 82, 108, 120), 1.0f);
                DrawTxt(dl, fonts.small, ImVec2(rp0.x + 16.0f, infoY), pal::BronzeBright, "FIRST-PERSON SCOUT POV: PRESS [F2]");
                dl->AddText(fonts.small, 0.0f, ImVec2(rp0.x + 16.0f, infoY + 20.0f), pal::MutedText,
                            "Drop to beach or deck eye-level inside either game to inspect breaking tsunamis & glowing RGB beams up close.",
                            nullptr, sideW - 32.0f);
            }
        }
        // =====================================================================
        // TAB 3: STORY ARCHIVE (3D Motion Cutscene Theater + Decisions + Logs)
        // =====================================================================
        else if (activeTab_ == 3) {
            DrawTxt(dl, fonts.heading, ImVec2(padX, 72.0f), pal::BronzeBright, "STORY ARCHIVE  //  THE DEFECTOR PROTOCOL");
            DrawTxt(dl, fonts.small, ImVec2(padX, 100.0f), pal::MutedText,
                    "Replay real-time 3D story cinematics, review Directorate classified transmissions, or adjust unlocked Command Decisions.");

            if (DrawHubPill("##ArchUnlockAll", ImVec2(sw - padX - 186.0f, 74.0f), ImVec2(186.0f, 30.0f),
                            archiveUnlockAll_ ? "Archive Demo: UNLOCKED" : "Unlock All (Demo)",
                            pal::PlasmaViolet, archiveUnlockAll_, fonts.small, dl)) {
                archiveUnlockAll_ = !archiveUnlockAll_;
            }

            const float cw = (sw - padX * 2.0f - 24.0f) * 0.5f;
            const float cy = 130.0f;
            const float ch = sh - cy - 26.0f;

            // Left Column: 5 Live-3D Motion Cutscenes + Branching Act Decisions
            ImVec2 s0(padX, cy), s1(padX + cw, cy + ch);
            dl->AddRectFilled(s0, s1, pal::CardBg, 14.0f);
            dl->AddRect(s0, s1, pal::BronzeFrame, 14.0f, 0, 1.5f);
            DrawTxt(dl, fonts.heading, ImVec2(s0.x + 20.0f, s0.y + 16.0f), pal::BronzeBright, "3D MOTION STORY ACTS");

            const bool cutUnlocked[5] = {
                true,
                archiveUnlockAll_ || storyState.act2TwistSeen || act1Done,
                archiveUnlockAll_ || storyState.orbitalIntroSeen || act1Done || profile_.helioBestWave > 0,
                archiveUnlockAll_ || storyState.bossIntroSeen || act2Done,
                archiveUnlockAll_ || storyState.epilogueSeen || storyDone
            };

            const auto& cuts = story::StoryManager::AllCutscenes();
            float by = s0.y + 52.0f;
            for (size_t i = 0; i < cuts.size(); ++i) {
                const bool unlocked = (i < 5) ? cutUnlocked[i] : archiveUnlockAll_;
                char lbl[128];
                if (unlocked) {
                    std::snprintf(lbl, sizeof(lbl), "[%s]  %s", cuts[i].actLabel.c_str(), cuts[i].title.c_str());
                } else {
                    std::snprintf(lbl, sizeof(lbl), "[LOCKED]  %s  (Advance Story to Unlock)", cuts[i].title.c_str());
                }
                ImU32 acc = (i == 0) ? pal::EmeraldPlay : ((i == 1 || i == 3) ? pal::CrimsonAlert : pal::LagoonTeal);
                if (DrawHubPill(("##CutPlay" + std::to_string(i)).c_str(), ImVec2(s0.x + 20.0f, by), ImVec2(cw - 40.0f, 38.0f),
                                lbl, acc, false, fonts.small, dl, !unlocked)) {
                    actions.replayCutsceneId = static_cast<int>(i);
                }
                by += 44.0f;
            }

            // Branching Strategic Command Decisions (gated until corresponding Act is reached!)
            const bool act1DecUnlocked = archiveUnlockAll_ || storyState.act2TwistSeen || storyState.act1Choice != 0 || act1Done;
            const bool act2DecUnlocked = archiveUnlockAll_ || storyState.bossIntroSeen || storyState.act2Choice != 0 || act2Done;
            float dy = by + 12.0f;
            dl->AddLine(ImVec2(s0.x + 20.0f, dy - 6.0f), ImVec2(s1.x - 20.0f, dy - 6.0f), IM_COL32(204, 162, 88, 95), 1.0f);
            DrawTxt(dl, fonts.body, ImVec2(s0.x + 20.0f, dy), pal::BronzeBright, "STRATEGIC COMMAND DECISIONS");
            dy += 28.0f;
            float dw = (cw - 48.0f) * 0.5f;
            DrawTxt(dl, fonts.small, ImVec2(s0.x + 20.0f, dy), pal::MutedText,
                    act1DecUnlocked ? "Act I Allocation (Affects Both Fronts):" : "Act I Allocation (Unlocks after Sector L05):");
            dy += 20.0f;
            if (DrawHubPill("##Dec1A", ImVec2(s0.x + 20.0f, dy), ImVec2(dw, 32.0f),
                            "Shield Veridia (+Uplift/Cryo)", pal::EmeraldPlay, storyState.act1Choice == 1, fonts.small, dl, !act1DecUnlocked)) {
                actions.setDecisionAct = 1; actions.setDecisionChoice = 1;
            }
            if (DrawHubPill("##Dec1B", ImVec2(s0.x + 28.0f + dw, dy), ImVec2(dw, 32.0f),
                            "Overclock Foundry (+120L)", pal::LagoonTeal, storyState.act1Choice == 2, fonts.small, dl, !act1DecUnlocked)) {
                actions.setDecisionAct = 1; actions.setDecisionChoice = 2;
            }
            dy += 42.0f;
            DrawTxt(dl, fonts.small, ImVec2(s0.x + 20.0f, dy), pal::MutedText,
                    act2DecUnlocked ? "Act II Crisis Response:" : "Act II Crisis Response (Unlocks at Eclipse Sovereign):");
            dy += 20.0f;
            if (DrawHubPill("##Dec2A", ImVec2(s0.x + 20.0f, dy), ImVec2(dw, 32.0f),
                            "Stabilize Mantle (+Petrify/Rain)", pal::MoltenEmber, storyState.act2Choice == 1, fonts.small, dl, !act2DecUnlocked)) {
                actions.setDecisionAct = 2; actions.setDecisionChoice = 1;
            }
            if (DrawHubPill("##Dec2B", ImVec2(s0.x + 28.0f + dw, dy), ImVec2(dw, 32.0f),
                            "Arm Orbital Array (+25 HP/-CD)", pal::PlasmaViolet, storyState.act2Choice == 2, fonts.small, dl, !act2DecUnlocked)) {
                actions.setDecisionAct = 2; actions.setDecisionChoice = 2;
            }

            // Right Column: 6 Directorate Encrypted Logs
            ImVec2 r0(padX + cw + 24.0f, cy), r1(r0.x + cw, cy + ch);
            dl->AddRectFilled(r0, r1, pal::CardBg, 14.0f);
            dl->AddRect(r0, r1, pal::LagoonTeal, 14.0f, 0, 1.5f);
            char logHdr[64];
            std::snprintf(logHdr, sizeof(logHdr), "DIRECTORATE CLASSIFIED LOGS (%d / 6 UNLOCKED)", war.unlockedLogs);
            DrawTxt(dl, fonts.heading, ImVec2(r0.x + 20.0f, r0.y + 16.0f), pal::LagoonTeal, logHdr);

            const auto& logs = story::StoryManager::AllLogs();
            float ly = r0.y + 52.0f;
            for (size_t i = 0; i < logs.size(); ++i) {
                bool unlocked = (static_cast<int>(i) < war.unlockedLogs);
                char btn[112];
                if (unlocked) {
                    std::snprintf(btn, sizeof(btn), "%s  -  %s", logs[i].code.c_str(), logs[i].title.c_str());
                } else {
                    std::snprintf(btn, sizeof(btn), "%s  -  [ENCRYPTED: EARN MORE CAMPAIGN PROGRESS]", logs[i].code.c_str());
                }
                if (DrawHubPill(("##LogBtn" + std::to_string(i)).c_str(), ImVec2(r0.x + 20.0f, ly), ImVec2(cw - 40.0f, 30.0f),
                                btn, unlocked ? pal::LagoonTeal : pal::MutedText,
                                selectedLogIdx_ == static_cast<int>(i), fonts.small, dl)) {
                    selectedLogIdx_ = static_cast<int>(i);
                }
                ly += 35.0f;
            }

            // Selected Log Reader Box
            selectedLogIdx_ = std::clamp(selectedLogIdx_, 0, static_cast<int>(logs.size()) - 1);
            const auto& selLog = logs[selectedLogIdx_];
            bool selUnlocked = (selectedLogIdx_ < war.unlockedLogs);
            ImVec2 rb0(r0.x + 20.0f, ly + 10.0f), rb1(r1.x - 20.0f, r1.y - 18.0f);
            dl->AddRectFilled(rb0, rb1, IM_COL32(9, 13, 21, 238), 10.0f);
            dl->AddRect(rb0, rb1, selUnlocked ? pal::BronzeFrame : IM_COL32(80, 86, 104, 140), 10.0f, 0, 1.2f);
            DrawTxt(dl, fonts.body, ImVec2(rb0.x + 14.0f, rb0.y + 12.0f),
                    selUnlocked ? pal::BronzeBright : pal::CrimsonAlert,
                    selUnlocked ? selLog.title.c_str() : "TRANSMISSION ENCRYPTED");
            dl->AddText(fonts.body, 0.0f, ImVec2(rb0.x + 14.0f, rb0.y + 42.0f),
                        selUnlocked ? pal::IvoryText : pal::MutedText,
                        selUnlocked
                            ? selLog.body.c_str()
                            : "Complete more Sectors in PRIMORDIA or survive higher Waves in HELIOCLAST to decrypt this Directorate dossier.",
                        nullptr, (rb1.x - rb0.x) - 28.0f);
        }
        // =====================================================================
        // TAB 4: SANDBOX & DEV (Sandboxes, AI Generators, Tech Demos & Specs)
        // =====================================================================
        else if (activeTab_ == 4) {
            DrawTxt(dl, fonts.heading, ImVec2(padX, 72.0f), pal::PlasmaViolet, "SANDBOX LABS, SHOWCASE & ENGINE ARCHITECTURE");
            DrawTxt(dl, fonts.small, ImVec2(padX, 100.0f), pal::MutedText,
                    "Unlimited sandboxes, evolutionary AI generators, instant grading presets, and live ImGuizmo Dev Studios.");

            const float cw = (sw - padX * 2.0f - 22.0f) * 0.5f;
            const float ch = (sh - 156.0f) * 0.5f;

            // Top-Left: Optical Laser Foundry Lab
            ImVec2 l1(padX, 130.0f), l1b(l1.x + cw, l1.y + ch);
            dl->AddRectFilled(l1, l1b, pal::CardBg, 12.0f);
            dl->AddRect(l1, l1b, pal::LagoonTeal, 12.0f, 0, 1.5f);
            DrawTxt(dl, fonts.heading, ImVec2(l1.x + 18.0f, l1.y + 14.0f), pal::LagoonTeal, "Optical Laser Foundry Lab");
            DrawTxt(dl, fonts.small, ImVec2(l1.x + 18.0f, l1.y + 40.0f), pal::MutedText, "Unlimited Lumens, instant boss spawning, Pentaprism & Singularity testing.");
            float bw = (cw - 52.0f) / 3.0f;
            for (int a = 0; a < 3; ++a) {
                char lbl[24]; std::snprintf(lbl, sizeof(lbl), "Sandbox %d", a + 1);
                if (DrawHubPill(("##SBLabA" + std::to_string(a)).c_str(), ImVec2(l1.x + 18.0f + static_cast<float>(a) * (bw + 8.0f), l1b.y - 96.0f),
                                ImVec2(bw, 34.0f), lbl, pal::LagoonTeal, false, fonts.small, dl)) {
                    actions.launchHelioclast = true; actions.helioArena = a; actions.helioSandbox = true;
                }
            }
            if (DrawPlayButton("##SBLabAI", ImVec2(l1.x + 18.0f, l1b.y - 52.0f), ImVec2(cw - 36.0f, 36.0f), "AI GENERATE NEW ARENA (EVOLUTIONARY)", fonts.small, dl)) {
                actions.launchHelioclast = true; actions.helioAiArena = true; actions.helioSandbox = true;
            }

            // Top-Right: PRIMORDIA Dual-Fluid Sandbox
            ImVec2 l2(padX + cw + 22.0f, 130.0f), l2b(l2.x + cw, l2.y + ch);
            dl->AddRectFilled(l2, l2b, pal::CardBg, 12.0f);
            dl->AddRect(l2, l2b, pal::EmeraldPlay, 12.0f, 0, 1.5f);
            DrawTxt(dl, fonts.heading, ImVec2(l2.x + 18.0f, l2.y + 14.0f), pal::EmeraldPlay, "PRIMORDIA Dual-Fluid Sandbox");
            DrawTxt(dl, fonts.small, ImVec2(l2.x + 18.0f, l2.y + 40.0f), pal::MutedText, "Sculpt terrain, trigger eruptions, storm lightning & tsunamis.");
            const char* archNames[4] = {"Waterfall Canyon", "Twin Calderas", "Volcanic Atoll", "Crater Citadel"};
            float aw = (cw - 46.0f) * 0.5f;
            for (int a = 0; a < 4; ++a) {
                float ax = l2.x + 18.0f + static_cast<float>(a % 2) * (aw + 10.0f);
                float ay = l2.y + 70.0f + static_cast<float>(a / 2) * 36.0f;
                if (DrawHubPill(("##SBArch" + std::to_string(a)).c_str(), ImVec2(ax, ay), ImVec2(aw, 30.0f),
                                archNames[a], pal::EmeraldPlay, false, fonts.small, dl)) {
                    actions.launchPrimordia = true; actions.primordiaSandbox = true; actions.primordiaSandboxArchetype = a;
                }
            }
            if (DrawPlayButton("##SBPrimAI", ImVec2(l2.x + 18.0f, l2b.y - 52.0f), ImVec2(cw - 36.0f, 36.0f), "AI GENERATE ISLAND (EVOLUTIONARY)", fonts.small, dl)) {
                actions.launchPrimordia = true; actions.primordiaSandbox = true; actions.primordiaAiIslandStyle = 0;
            }

            // Bottom-Left: Instant Tech Demo Presets & Tab Studios
            ImVec2 l3(padX, 148.0f + ch), l3b(l3.x + cw, l3.y + ch);
            dl->AddRectFilled(l3, l3b, pal::CardBg, 12.0f);
            dl->AddRect(l3, l3b, pal::BronzeBright, 12.0f, 0, 1.5f);
            DrawTxt(dl, fonts.heading, ImVec2(l3.x + 18.0f, l3.y + 14.0f), pal::BronzeBright, "TECH DEMO PRESETS & TAB DEV STUDIOS");
            if (DrawHubPill("##ShowBoss", ImVec2(l3.x + 18.0f, l3.y + 48.0f), ImVec2(cw - 36.0f, 34.0f),
                            "HELIOCLAST: RGB Pentaprism + Eclipse Sovereign Boss", pal::PlasmaViolet, false, fonts.small, dl)) {
                actions.launchHelioclast = true; actions.helioBossShowcase = true;
            }
            float pw = (cw - 44.0f) * 0.5f;
            if (DrawHubPill("##ShowF9", ImVec2(l3.x + 18.0f, l3.y + 88.0f), ImVec2(pw, 32.0f),
                            "[F9] Lava & Sun Shafts", pal::MoltenEmber, false, fonts.small, dl)) {
                actions.launchPrimordia = true; actions.primordiaDemoPreset = 9;
            }
            if (DrawHubPill("##ShowF10", ImVec2(l3.x + 26.0f + pw, l3.y + 88.0f), ImVec2(pw, 32.0f),
                            "[F10] Storm Tsunami", pal::LagoonTeal, false, fonts.small, dl)) {
                actions.launchPrimordia = true; actions.primordiaDemoPreset = 10;
            }
            if (DrawHubPill("##ShowF11", ImVec2(l3.x + 18.0f, l3.y + 126.0f), ImVec2(cw - 36.0f, 32.0f),
                            "[F11] Cataclysm & Wildfire Showcase", pal::CrimsonAlert, false, fonts.small, dl)) {
                actions.launchPrimordia = true; actions.primordiaDemoPreset = 11;
            }
            if (DrawHubPill("##SBHelioDev", ImVec2(l3.x + 18.0f, l3b.y - 46.0f), ImVec2(pw, 34.0f),
                            "Helioclast Tab Studio", pal::BronzeBright, false, fonts.small, dl)) {
                actions.openHelioInspector = true;
            }
            if (DrawHubPill("##SBPrimDev", ImVec2(l3.x + 26.0f + pw, l3b.y - 46.0f), ImVec2(pw, 34.0f),
                            "Primordia Tab Studio", pal::MoltenEmber, false, fonts.small, dl)) {
                actions.openInspector = true;
            }

            // Bottom-Right: OpenGL 4.6 Architecture Summary
            ImVec2 l4(padX + cw + 22.0f, 148.0f + ch), l4b(l4.x + cw, l4.y + ch);
            dl->AddRectFilled(l4, l4b, pal::CardBg, 12.0f);
            dl->AddRect(l4, l4b, pal::BronzeFrame, 12.0f, 0, 1.5f);
            DrawTxt(dl, fonts.heading, ImVec2(l4.x + 18.0f, l4.y + 14.0f), pal::BronzeBright, "OPENGL 4.6 ENGINE ARCHITECTURE");
            const char* specs[7] = {
                "- OpenGL 4.6 Core Direct State Access (DSA) + KHR_debug",
                "- Reversed-Z 32F Depth + RGBA16F HDR + 6-Mip Jimenez Bloom + AgX",
                "- GPU Compute Shallow-Water Pipe Sim + Thermal Magma -> Obsidian",
                "- 4-Cascade CSM + GTAO + Volumetric Sun Shafts + Storm Lightning",
                "- Analytical RGB Optical Ray-Bounce Solver + Snell Dispersion",
                "- Procedural Visor Awakening Shader + 3D Hangar Customizer + [F2] POV",
                "- Real-Time 48 kHz Stereo Procedural Music, Thunder & Comms DSP"
            };
            for (int i = 0; i < 7; ++i) {
                DrawTxt(dl, fonts.small, ImVec2(l4.x + 18.0f, l4.y + 48.0f + static_cast<float>(i) * 23.0f), pal::IvoryText, specs[i]);
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return actions;
}

} // namespace primordia::hub
