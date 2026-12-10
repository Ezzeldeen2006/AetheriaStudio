#include "game/GameHUD.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace primordia::game {

namespace {

constexpr float kPi = 3.14159265f;

// =============================================================================
// PRIMORDIAL OBSIDIAN, BASALT, BURNISHED GOLD & LAGOON TEAL PALETTE
// =============================================================================
namespace pal {
    constexpr ImU32 ObsidianTop    = IM_COL32(16, 17, 22, 236);
    constexpr ImU32 ObsidianBot    = IM_COL32(10, 11, 15, 244);
    constexpr ImU32 BasaltMid      = IM_COL32(25, 27, 34, 232);
    constexpr ImU32 BronzeFrame    = IM_COL32(204, 162, 88, 185);
    constexpr ImU32 BronzeBright   = IM_COL32(238, 198, 118, 245);
    constexpr ImU32 BronzeDim      = IM_COL32(126, 102, 62, 160);
    constexpr ImU32 GoldHighlight  = IM_COL32(255, 224, 152, 70);
    constexpr ImU32 ShadowCol      = IM_COL32(4, 5, 8, 175);
    constexpr ImU32 IvoryText      = IM_COL32(246, 240, 226, 250);
    constexpr ImU32 MutedStone     = IM_COL32(168, 166, 162, 220);
    constexpr ImU32 LagoonTeal     = IM_COL32(56, 212, 218, 255);
    constexpr ImU32 MoltenEmber    = IM_COL32(245, 112, 42, 255);
    constexpr ImU32 VerdantEmerald = IM_COL32(82, 224, 142, 255);
    constexpr ImU32 DangerCrimson  = IM_COL32(255, 76, 58, 255);
} // namespace pal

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
        int shA = (colA * 215) / 255;
        if (shA > 4) {
            dl->AddText(ImVec2(pos.x + 1.2f, pos.y + 1.6f), IM_COL32(5, 6, 9, shA), text);
        }
    }
    dl->AddText(pos, col, text);
    if (font) ImGui::PopFont();
}

void DrawFontTextCentered(ImDrawList* dl, ImFont* font, ImVec2 center, ImU32 col, const char* text, bool shadow = true) {
    ImVec2 sz = CalcFontSize(font, text);
    DrawFontText(dl, font, ImVec2(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), col, text, shadow);
}

ImU32 WithAlpha(ImU32 col, int a) noexcept {
    return (col & 0x00FFFFFFu) | (static_cast<ImU32>(std::clamp(a, 0, 255)) << 24);
}

bool ProjectWorldToScreen(
    const glm::vec3& worldPos,
    const glm::mat4& stdVP,
    float screenW, float screenH,
    ImVec2& outScreen) noexcept {
    glm::vec4 clip = stdVP * glm::vec4(worldPos, 1.0f);
    if (clip.w <= 0.1f) return false;
    glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.x < -1.1f || ndc.x > 1.1f || ndc.y < -1.1f || ndc.y > 1.1f || ndc.z < -1.0f || ndc.z > 1.0f) {
        return false;
    }
    outScreen.x = (ndc.x * 0.5f + 0.5f) * screenW;
    outScreen.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * screenH;
    return true;
}

void BuildChamferedPts(ImVec2 p0, ImVec2 p1, float c, ImVec2 out[8]) {
    c = std::min({c, (p1.x - p0.x) * 0.35f, (p1.y - p0.y) * 0.35f});
    out[0] = ImVec2(p0.x + c, p0.y);
    out[1] = ImVec2(p1.x - c, p0.y);
    out[2] = ImVec2(p1.x,     p0.y + c);
    out[3] = ImVec2(p1.x,     p1.y - c);
    out[4] = ImVec2(p1.x - c, p1.y);
    out[5] = ImVec2(p0.x + c, p1.y);
    out[6] = ImVec2(p0.x,     p1.y - c);
    out[7] = ImVec2(p0.x,     p0.y + c);
}

void DrawSculptedPanel(
    ImDrawList* dl,
    ImVec2 p0, ImVec2 p1,
    ImU32 borderCol = pal::BronzeFrame,
    float chamfer = 8.0f,
    int alphaScale = 236) {
    ImVec2 sh[8];
    BuildChamferedPts(ImVec2(p0.x + 2.0f, p0.y + 4.0f), ImVec2(p1.x + 2.0f, p1.y + 4.0f), chamfer, sh);
    dl->AddConvexPolyFilled(sh, 8, IM_COL32(3, 4, 6, (alphaScale * 170) / 255));

    // Vertical obsidian-to-basalt gradient clipped cleanly via chamfered body
    ImVec2 pts[8];
    BuildChamferedPts(p0, p1, chamfer, pts);
    dl->AddConvexPolyFilled(pts, 8, WithAlpha(pal::ObsidianBot, alphaScale));
    dl->AddRectFilledMultiColor(
        ImVec2(p0.x + chamfer * 0.5f, p0.y + 1.0f),
        ImVec2(p1.x - chamfer * 0.5f, p0.y + (p1.y - p0.y) * 0.55f),
        WithAlpha(pal::BasaltMid, (alphaScale * 215) / 255),
        WithAlpha(pal::BasaltMid, (alphaScale * 215) / 255),
        WithAlpha(pal::ObsidianBot, 0),
        WithAlpha(pal::ObsidianBot, 0));

    // Top inner gold highlight + bronze border
    dl->AddLine(ImVec2(p0.x + chamfer + 2.0f, p0.y + 1.5f), ImVec2(p1.x - chamfer - 2.0f, p0.y + 1.5f), pal::GoldHighlight, 1.0f);
    dl->AddPolyline(pts, 8, borderCol, ImDrawFlags_Closed, 1.35f);

    // Subtle corner diamond rivets
    auto rivet = [&](float rx, float ry) {
        ImVec2 d[4] = {{rx, ry - 2.2f}, {rx + 2.2f, ry}, {rx, ry + 2.2f}, {rx - 2.2f, ry}};
        dl->AddConvexPolyFilled(d, 4, WithAlpha(borderCol, 220));
    };
    if ((p1.x - p0.x) > 80.0f && (p1.y - p0.y) > 40.0f) {
        rivet(p0.x + chamfer * 0.65f + 4.0f, p0.y + 6.0f);
        rivet(p1.x - chamfer * 0.65f - 4.0f, p0.y + 6.0f);
    }
}

bool DrawOrnateButton(
    const char* id,
    ImVec2 pos, ImVec2 size,
    const char* label,
    ImU32 accentCol,
    bool isPrimary,
    ImFont* font,
    ImDrawList* dl) {
    ImGui::SetCursorScreenPos(pos);
    bool clicked = ImGui::InvisibleButton(id, size);
    bool hovered = ImGui::IsItemHovered();
    bool active  = ImGui::IsItemActive();

    ImVec2 p1(pos.x + size.x, pos.y + size.y);
    ImU32 bgCol = isPrimary
        ? (active ? IM_COL32(185, 78, 22, 245) : (hovered ? IM_COL32(212, 92, 28, 245) : IM_COL32(158, 66, 18, 232)))
        : (active ? IM_COL32(36, 40, 50, 245) : (hovered ? IM_COL32(44, 48, 60, 240) : IM_COL32(22, 24, 30, 226)));
    ImU32 brd = hovered ? accentCol : (isPrimary ? pal::BronzeBright : pal::BronzeFrame);

    ImVec2 pts[8];
    BuildChamferedPts(pos, p1, 6.0f, pts);
    dl->AddConvexPolyFilled(pts, 8, bgCol);
    dl->AddPolyline(pts, 8, brd, ImDrawFlags_Closed, hovered ? 1.8f : 1.2f);
    if (hovered) {
        dl->AddRectFilled(ImVec2(pos.x + 2.0f, pos.y + 6.0f), ImVec2(pos.x + 5.0f, p1.y - 6.0f), accentCol, 1.5f);
    }
    DrawFontTextCentered(dl, font, ImVec2(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f), pal::IvoryText, label, true);
    return clicked;
}

void DrawArcRing(
    ImDrawList* dl,
    ImVec2 center, float radius, float thickness,
    float frac, ImU32 trackCol, ImU32 fillCol, ImU32 glowCol = 0) {
    dl->AddCircle(center, radius, trackCol, 36, thickness);
    float f = std::clamp(frac, 0.0f, 1.0f);
    if (f > 0.005f) {
        float a0 = -kPi * 0.5f;
        float a1 = a0 + f * 2.0f * kPi;
        if (glowCol != 0) {
            dl->PathClear();
            dl->PathArcTo(center, radius, a0, a1, 32);
            dl->PathStroke(glowCol, 0, thickness + 3.5f);
        }
        dl->PathClear();
        dl->PathArcTo(center, radius, a0, a1, 32);
        dl->PathStroke(fillCol, 0, thickness);
    }
}

void DrawVectorStar(ImDrawList* dl, ImVec2 c, float outerR, float innerR, ImU32 col, bool filled) {
    ImVec2 pts[10];
    for (int i = 0; i < 10; ++i) {
        float ang = -kPi * 0.5f + static_cast<float>(i) * (kPi / 5.0f);
        float r = (i % 2 == 0) ? outerR : innerR;
        pts[i] = ImVec2(c.x + std::cos(ang) * r, c.y + std::sin(ang) * r);
    }
    if (filled) {
        dl->AddConvexPolyFilled(pts, 10, col);
    } else {
        dl->AddPolyline(pts, 10, col, ImDrawFlags_Closed, 1.4f);
    }
}

void DrawHutIcon(ImDrawList* dl, ImVec2 c, float r, ImU32 col) {
    // Roof triangle + hut base
    dl->AddTriangleFilled(
        ImVec2(c.x, c.y - r * 0.85f),
        ImVec2(c.x + r * 0.90f, c.y + r * 0.05f),
        ImVec2(c.x - r * 0.90f, c.y + r * 0.05f), col);
    dl->AddRectFilled(
        ImVec2(c.x - r * 0.58f, c.y + r * 0.05f),
        ImVec2(c.x + r * 0.58f, c.y + r * 0.78f), col, 1.5f);
    dl->AddRectFilled(
        ImVec2(c.x - r * 0.18f, c.y + r * 0.30f),
        ImVec2(c.x + r * 0.18f, c.y + r * 0.78f), IM_COL32(16, 18, 24, 240));
}

void DrawLeafIcon(ImDrawList* dl, ImVec2 c, float r, ImU32 col) {
    ImVec2 p[4] = {
        {c.x, c.y - r * 0.85f},
        {c.x + r * 0.65f, c.y - r * 0.05f},
        {c.x, c.y + r * 0.85f},
        {c.x - r * 0.65f, c.y - r * 0.05f}
    };
    dl->AddConvexPolyFilled(p, 4, col);
    dl->AddLine(ImVec2(c.x, c.y - r * 0.65f), ImVec2(c.x, c.y + r * 0.85f), IM_COL32(16, 22, 18, 190), 1.4f);
}

void DrawDiamondIcon(ImDrawList* dl, ImVec2 c, float r, ImU32 col, bool filled = true) {
    ImVec2 p[4] = {{c.x, c.y - r}, {c.x + r * 0.78f, c.y}, {c.x, c.y + r}, {c.x - r * 0.78f, c.y}};
    if (filled) dl->AddConvexPolyFilled(p, 4, col);
    else dl->AddPolyline(p, 4, col, ImDrawFlags_Closed, 1.6f);
}

void DrawSunDialIcon(ImDrawList* dl, ImVec2 c, float r, ImU32 col) {
    dl->AddCircleFilled(c, r * 0.42f, col, 16);
    for (int i = 0; i < 8; ++i) {
        float a = static_cast<float>(i) * (kPi * 0.25f);
        dl->AddLine(
            ImVec2(c.x + std::cos(a) * r * 0.58f, c.y + std::sin(a) * r * 0.58f),
            ImVec2(c.x + std::cos(a) * r * 0.92f, c.y + std::sin(a) * r * 0.92f),
            col, 1.8f);
    }
}

void DrawFlameIcon(ImDrawList* dl, ImVec2 c, float r, ImU32 col) {
    dl->AddTriangleFilled(
        ImVec2(c.x, c.y - r * 0.95f),
        ImVec2(c.x + r * 0.68f, c.y + r * 0.55f),
        ImVec2(c.x - r * 0.68f, c.y + r * 0.55f), col);
    dl->AddCircleFilled(ImVec2(c.x, c.y + r * 0.35f), r * 0.52f, col, 14);
    dl->AddTriangleFilled(
        ImVec2(c.x, c.y - r * 0.35f),
        ImVec2(c.x + r * 0.32f, c.y + r * 0.50f),
        ImVec2(c.x - r * 0.32f, c.y + r * 0.50f), IM_COL32(255, 228, 145, 240));
}

void DrawWaveIcon(ImDrawList* dl, ImVec2 c, float r, ImU32 col) {
    dl->PathClear();
    for (int i = 0; i <= 12; ++i) {
        float u = static_cast<float>(i) / 12.0f;
        float x = c.x - r * 0.85f + u * r * 1.70f;
        float y = c.y - std::sin(u * kPi * 2.0f) * r * 0.38f;
        dl->PathLineTo(ImVec2(x, y));
    }
    dl->PathStroke(col, 0, 2.2f);
    dl->PathClear();
    for (int i = 0; i <= 12; ++i) {
        float u = static_cast<float>(i) / 12.0f;
        float x = c.x - r * 0.70f + u * r * 1.40f;
        float y = c.y + r * 0.42f - std::sin(u * kPi * 2.0f) * r * 0.25f;
        dl->PathLineTo(ImVec2(x, y));
    }
    dl->PathStroke(WithAlpha(col, 180), 0, 1.8f);
}

void DrawPowerVectorIcon(ImDrawList* dl, ImVec2 center, float r, int slot, ImU32 col) {
    if (slot == 0) {
        ImVec2 pts[4] = {
            {center.x, center.y - r},
            {center.x + r * 0.8f, center.y},
            {center.x, center.y + r},
            {center.x - r * 0.8f, center.y}
        };
        dl->AddConvexPolyFilled(pts, 4, col);
        dl->AddLine(pts[0], pts[2], IM_COL32(255, 255, 255, 165), 1.4f);
    } else if (slot == 1) {
        dl->AddCircleFilled(ImVec2(center.x - r * 0.3f, center.y - r * 0.25f), r * 0.38f, col);
        dl->AddCircleFilled(ImVec2(center.x + r * 0.22f, center.y - r * 0.32f), r * 0.44f, col);
        dl->AddRectFilled(ImVec2(center.x - r * 0.55f, center.y - r * 0.25f), ImVec2(center.x + r * 0.55f, center.y + r * 0.12f), col, 4.0f);
        for (int k = -1; k <= 1; ++k) {
            float x = center.x + static_cast<float>(k) * r * 0.38f;
            dl->AddLine(ImVec2(x, center.y + r * 0.28f), ImVec2(x - 2.0f, center.y + r * 0.78f), col, 2.0f);
        }
    } else if (slot == 2) {
        dl->AddTriangleFilled(
            ImVec2(center.x - r * 0.85f, center.y + r * 0.65f),
            ImVec2(center.x - r * 0.15f, center.y - r * 0.68f),
            ImVec2(center.x + r * 0.45f, center.y + r * 0.65f), col);
        dl->AddTriangleFilled(
            ImVec2(center.x - r * 0.10f, center.y + r * 0.65f),
            ImVec2(center.x + r * 0.42f, center.y - r * 0.42f),
            ImVec2(center.x + r * 0.88f, center.y + r * 0.65f), col);
    } else if (slot == 3) {
        dl->AddCircle(center, r * 0.82f, col, 20, 1.8f);
        dl->AddCircle(center, r * 0.44f, col, 16, 1.8f);
        dl->AddCircleFilled(center, r * 0.16f, col);
    } else {
        dl->AddLine(ImVec2(center.x - r * 0.8f, center.y - r * 0.75f), ImVec2(center.x + r * 0.2f, center.y + r * 0.25f), col, 3.0f);
        dl->AddLine(ImVec2(center.x - r * 0.35f, center.y - r * 0.85f), ImVec2(center.x + r * 0.3f, center.y + r * 0.1f), IM_COL32(255, 225, 130, 230), 2.0f);
        dl->AddCircleFilled(ImVec2(center.x + r * 0.32f, center.y + r * 0.32f), r * 0.38f, col);
    }
}

void DrawBadge(ImDrawList* dl, ImFont* font, ImVec2 pos, const char* title, const char* sub, ImU32 accentCol, float barFrac = -1.0f) {
    const float tw = CalcFontSize(font, title).x;
    const float sw = ImGui::CalcTextSize(sub).x;
    const float w = std::max({146.0f, tw + 22.0f, sw + 22.0f});
    const float h = (barFrac >= 0.0f) ? 50.0f : 40.0f;
    ImVec2 p0(pos.x - w * 0.5f, pos.y - h);
    ImVec2 p1(pos.x + w * 0.5f, pos.y);
    DrawSculptedPanel(dl, p0, p1, accentCol, 6.0f, 225);
    dl->AddTriangleFilled(ImVec2(pos.x - 5.5f, pos.y), ImVec2(pos.x + 5.5f, pos.y), ImVec2(pos.x, pos.y + 6.5f), accentCol);
    DrawFontText(dl, font, ImVec2(p0.x + 10.0f, p0.y + 4.0f), accentCol, title);
    dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 21.0f), pal::IvoryText, sub);

    if (barFrac >= 0.0f) {
        float frac = std::clamp(barFrac, 0.0f, 1.0f);
        ImVec2 b0(p0.x + 10.0f, p1.y - 10.0f);
        ImVec2 b1(p1.x - 10.0f, p1.y - 4.5f);
        dl->AddRectFilled(b0, b1, IM_COL32(30, 34, 44, 230), 2.0f);
        dl->AddRectFilled(b0, ImVec2(b0.x + (b1.x - b0.x) * frac, b1.y), accentCol, 2.0f);
    }
}

const char* EdgeDirectionName(int edge) noexcept {
    switch (edge) {
        case 0:  return "WEST COAST";
        case 1:  return "EAST COAST";
        case 2:  return "NORTH COAST";
        default: return "SOUTH COAST";
    }
}

ImU32 ArchetypeBadgeColor(sim::IslandArchetype a) noexcept {
    switch (a) {
        case sim::IslandArchetype::AtollLagoon:          return IM_COL32(56, 212, 218, 255);
        case sim::IslandArchetype::TwinCalderas:         return IM_COL32(245, 112, 42, 255);
        case sim::IslandArchetype::CanyonWaterfalls:     return IM_COL32(82, 224, 142, 255);
        case sim::IslandArchetype::ShatteredArchipelago: return IM_COL32(165, 145, 255, 255);
        case sim::IslandArchetype::CraterCitadel:        return IM_COL32(255, 82, 98, 255);
        default:                                         return IM_COL32(242, 182, 78, 255);
    }
}

} // namespace

void GameHUD::DrawHelpModal(float sw, float sh, const editor::UiFonts& fonts, HudActions& actions) const {
    const float modalW = std::min(920.0f, sw - 40.0f);
    const float modalH = std::min(550.0f, sh - 40.0f);
    ImVec2 p0((sw - modalW) * 0.5f, (sh - modalH) * 0.5f);
    ImVec2 p1(p0.x + modalW, p0.y + modalH);

    ImGui::SetNextWindowPos(p0, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(modalW, modalH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGuiWindowFlags hFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
    if (ImGui::Begin("##CodexModal", nullptr, hFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        DrawSculptedPanel(dl, p0, p1, pal::BronzeBright, 12.0f, 245);

        DrawFontText(dl, fonts.heading, ImVec2(p0.x + 24.0f, p0.y + 16.0f), pal::BronzeBright, "UNIT KAI-0  -  GEO-CORE FIELD MANUAL");
        if (DrawOrnateButton("##CloseCodexTop", ImVec2(p1.x - 134.0f, p0.y + 14.0f), ImVec2(110.0f, 30.0f), "Close [H]", pal::BronzeFrame, false, fonts.small, dl)) {
            actions.requestToggleHelp = true;
        }
        dl->AddLine(ImVec2(p0.x + 24.0f, p0.y + 52.0f), ImVec2(p1.x - 24.0f, p0.y + 52.0f), pal::BronzeDim, 1.2f);

        ImGui::SetCursorScreenPos(ImVec2(p0.x + 24.0f, p0.y + 62.0f));
        ImGui::BeginChild("##CodexBody", ImVec2(modalW - 48.0f, modalH - 126.0f), false);
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.45f, 1.0f), "THE DEFECTOR PROTOCOL & RESONANCE ENERGY");
        ImGui::TextWrapped(
            "Shield Veridia's Coastal Outposts from A.E.G.I.S. Purge strikes until stabilization completes. Sculpt dry sand or obsidian causeways so Colony Pathfinders synchronize every Terra-Relay, and spend Resonance Energy on [6] Colony Overdrive (+22%% Outpost HP & +55%% Pathfinder Speed) or recharging depleted Tech.");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::BeginTable("##ControlsGuideTable", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextColumn();
            ImGui::TextColored(ImVec4(0.35f, 0.88f, 0.94f, 1.0f), "CAMERA & NAVIGATION");
            ImGui::BulletText("W / A / S / D          Pan across island");
            ImGui::BulletText("Q / E  (or Left/Right) Rotate camera");
            ImGui::BulletText("Right-Click Drag       Orbit (when Core empty)");
            ImGui::BulletText("Alt + Drag / MMB Drag  Always Orbit camera");
            ImGui::BulletText("Mouse Wheel            Zoom In / Out");
            ImGui::BulletText("[M] / [F2] / [F1]      Map / Scout POV / Photo");

            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.98f, 0.78f, 0.35f, 1.0f), "GEO-CORE MANIPULATOR & TACTICAL WHEEL");
            ImGui::BulletText("Hold Left Mouse (LMB)  Scoop matter into Core");
            ImGui::BulletText("Hold Right Mouse (RMB) Pour carried matter");
            ImGui::BulletText("Hold [Left Shift]      Open 8-Wedge Tactical Wheel");
            ImGui::BulletText("Z / X / C / V / G      Auto / Sand / Water / Lava / Soil");
            ImGui::BulletText("[ / ] or Shift+Scroll  Shrink / Grow beam radius");

            ImGui::TableNextColumn();
            ImGui::TextColored(ImVec4(0.35f, 0.94f, 0.58f, 1.0f), "GEO-CORE TECH & RESONANCE");
            ImGui::BulletText("[1] Petrify      Freeze molten lava into Obsidian");
            ImGui::BulletText("[2] Rainstorm    Quench wildfires & regrow biosphere");
            ImGui::BulletText("[3] Uplift Wall  Raise permanent basalt seawall");
            ImGui::BulletText("[4] Cryo-Lock    Freeze ocean & tsunamis solid");
            ImGui::BulletText("[5] Meteor       Shatter obsidian & carve craters");
            ImGui::BulletText("[6] Overdrive    40 Resonance -> Repair & speed boost");
            ImGui::BulletText("Click Relay      Rally Pathfinders to priority pylon");

            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.85f, 0.68f, 1.0f, 1.0f), "TIME & ENGINE");
            ImGui::BulletText("[Space] / [, .]  Pause or 0.5x / 1x / 2x Speed");
            ImGui::BulletText("[Tab]            Live OpenGL 4.6 Dev Inspector");
            ImGui::BulletText("[F9 / F10 / F11] Instant Visual Showcase Presets");
            ImGui::EndTable();
        }
        ImGui::EndChild();

        if (DrawOrnateButton("##CodexReturn", ImVec2(sw * 0.5f - 130.0f, p1.y - 52.0f), ImVec2(260.0f, 36.0f), "CLOSE MANUAL [H]", pal::BronzeBright, true, fonts.body, dl)) {
            actions.requestToggleHelp = true;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void GameHUD::DrawCampaignMapModal(float sw, float sh, const GameDirector& director, const editor::UiFonts& fonts, HudActions& actions) const {
    const float modalW = std::min(1060.0f, sw - 36.0f);
    const float modalH = std::min(620.0f, sh - 36.0f);
    ImVec2 p0((sw - modalW) * 0.5f, (sh - modalH) * 0.5f);
    ImVec2 p1(p0.x + modalW, p0.y + modalH);

    ImGui::SetNextWindowPos(p0, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(modalW, modalH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 16.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGuiWindowFlags cFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
    if (ImGui::Begin("##CampaignMapModal", nullptr, cFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        DrawSculptedPanel(dl, p0, p1, pal::BronzeBright, 12.0f, 244);

        const auto& levels = director.AllLevels();
        const int maxStars = static_cast<int>(levels.size()) * 3;
        char titleBuf[96];
        std::snprintf(titleBuf, sizeof(titleBuf), "VERIDIA SECTORS   |   %d / %d STARS", director.TotalEarnedStars(), maxStars);
        DrawFontText(dl, fonts.heading, ImVec2(p0.x + 24.0f, p0.y + 16.0f), pal::BronzeBright, titleBuf);
        if (DrawOrnateButton("##BackCampaign", ImVec2(p1.x - 134.0f, p0.y + 14.0f), ImVec2(110.0f, 30.0f), "Back [Esc]", pal::BronzeFrame, false, fonts.small, dl)) {
            actions.requestToggleCampaignMap = true;
        }
        dl->AddLine(ImVec2(p0.x + 24.0f, p0.y + 52.0f), ImVec2(p1.x - 24.0f, p0.y + 52.0f), pal::BronzeDim, 1.2f);

        // 3x4 Grid of Sculpted Island Plaques with dotted golden voyage route lines!
        const int cols = 3;
        const int rows = 4;
        const float gridX = p0.x + 24.0f;
        const float gridY = p0.y + 66.0f;
        const float gapX = 16.0f;
        const float gapY = 14.0f;
        const float cardW = (modalW - 48.0f - gapX * (cols - 1)) / static_cast<float>(cols);
        const float cardH = (modalH - 86.0f - gapY * (rows - 1)) / static_cast<float>(rows);

        // Dotted voyage connectors behind cards
        for (size_t i = 0; i + 1 < levels.size(); ++i) {
            int r0 = static_cast<int>(i) / cols;
            int c0 = static_cast<int>(i) % cols;
            int r1 = static_cast<int>(i + 1) / cols;
            int c1 = static_cast<int>(i + 1) % cols;
            ImVec2 a(gridX + c0 * (cardW + gapX) + cardW * 0.5f, gridY + r0 * (cardH + gapY) + cardH * 0.5f);
            ImVec2 b(gridX + c1 * (cardW + gapX) + cardW * 0.5f, gridY + r1 * (cardH + gapY) + cardH * 0.5f);
            dl->AddLine(a, b, IM_COL32(204, 162, 88, 75), 2.0f);
        }

        for (size_t i = 0; i < levels.size(); ++i) {
            int row = static_cast<int>(i) / cols;
            int col = static_cast<int>(i) % cols;
            ImVec2 cp(gridX + col * (cardW + gapX), gridY + row * (cardH + gapY));
            ImVec2 cp1(cp.x + cardW, cp.y + cardH);
            const auto& lv = levels[i];
            int stars = director.EarnedStarsForLevel(i);

            ImGui::PushID(static_cast<int>(i));
            ImGui::SetCursorScreenPos(cp);
            if (ImGui::InvisibleButton("##IsleCard", ImVec2(cardW, cardH))) {
                actions.requestStartLevel = true;
                actions.levelId = lv.id;
            }
            bool hovered = ImGui::IsItemHovered();
            ImU32 archCol = ArchetypeBadgeColor(lv.archetype);
            DrawSculptedPanel(dl, cp, cp1, hovered ? archCol : pal::BronzeDim, 8.0f, hovered ? 245 : 220);

            dl->AddRectFilled(ImVec2(cp.x + 2.0f, cp.y + 8.0f), ImVec2(cp.x + 6.0f, cp1.y - 8.0f), archCol, 2.0f);
            std::string title = lv.id + "  " + lv.name;
            DrawFontText(dl, fonts.body, ImVec2(cp.x + 16.0f, cp.y + 10.0f), pal::IvoryText, title.c_str());

            const char* tag = sim::ArchetypeShortTag(lv.archetype);
            ImVec2 tagSz = CalcFontSize(fonts.small, tag);
            ImVec2 tagP0(cp.x + 16.0f, cp.y + 34.0f);
            dl->AddRectFilled(tagP0, ImVec2(tagP0.x + tagSz.x + 12.0f, tagP0.y + 18.0f), WithAlpha(archCol, 45), 4.0f);
            dl->AddRect(tagP0, ImVec2(tagP0.x + tagSz.x + 12.0f, tagP0.y + 18.0f), WithAlpha(archCol, 190), 4.0f);
            DrawFontText(dl, fonts.small, ImVec2(tagP0.x + 6.0f, tagP0.y + 1.0f), archCol, tag, false);

            for (int s = 0; s < 3; ++s) {
                ImVec2 sc(cp1.x - 58.0f + static_cast<float>(s) * 19.0f, cp.y + 20.0f);
                DrawVectorStar(dl, sc, 7.2f, 3.3f,
                               (s < stars) ? IM_COL32(255, 208, 62, 255) : IM_COL32(82, 86, 98, 185),
                               s < stars);
            }

            std::string subShort = lv.subtitle.size() > 62 ? (lv.subtitle.substr(0, 59) + "...") : lv.subtitle;
            dl->AddText(fonts.small, 0.0f, ImVec2(cp.x + 16.0f, cp.y + 58.0f), pal::MutedStone, subShort.c_str(), nullptr, cardW - 28.0f);
            ImGui::PopID();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void GameHUD::DrawLiveMinimap(
    float sw,
    const GameDirector& director,
    const render::SceneRenderer& renderer,
    const Camera& camera,
    const editor::UiFonts& fonts,
    float simTime,
    HudActions& actions) const {
    const bool compact = (sw < 1080.0f);
    const float mapSize = compact ? 108.0f : 152.0f;
    const float r = mapSize * 0.5f;
    const float pad = compact ? 10.0f : 16.0f;
    ImVec2 imgP0(sw - pad - mapSize, compact ? 48.0f : 16.0f);
    ImVec2 imgP1(imgP0.x + mapSize, imgP0.y + mapSize);
    ImVec2 center(imgP0.x + r, imgP0.y + r);

    ImGui::SetNextWindowPos(ImVec2(imgP0.x - 12.0f, imgP0.y - 12.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(mapSize + 24.0f, mapSize + 24.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGuiWindowFlags mFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;

    if (ImGui::Begin("##AstrolabeMinimap", nullptr, mFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Outer obsidian shadow + bronze bezel
        dl->AddCircleFilled(ImVec2(center.x + 1.5f, center.y + 3.0f), r + 7.5f, IM_COL32(4, 5, 8, 190), 48);
        dl->AddCircleFilled(center, r + 5.5f, IM_COL32(18, 20, 26, 240), 48);

        ImGui::SetCursorScreenPos(imgP0);
        ImGui::InvisibleButton("##MiniCircleClick", ImVec2(mapSize, mapSize));
        if (ImGui::IsItemActive()) {
            ImVec2 mp = ImGui::GetIO().MousePos;
            float dx = mp.x - center.x;
            float dy = mp.y - center.y;
            if (dx * dx + dy * dy <= (r + 12.0f) * (r + 12.0f)) {
                float u = std::clamp((mp.x - imgP0.x) / mapSize, 0.0f, 1.0f);
                float v = std::clamp((mp.y - imgP0.y) / mapSize, 0.0f, 1.0f);
                float worldSz = renderer.Heightfield().params.worldSize;
                actions.requestCameraJump = true;
                actions.cameraJumpXZ = glm::vec2((u - 0.5f) * worldSz, (v - 0.5f) * worldSz);
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Tactical Radar: Click or drag to jump camera");
        }

        GLuint miniId = renderer.Fluid().MinimapTextureId();
        if (miniId != 0) {
            dl->AddImageRounded(static_cast<ImTextureID>(miniId), imgP0, imgP1, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, r);
        } else {
            dl->AddCircleFilled(center, r, IM_COL32(14, 34, 56, 240), 48);
        }

        // Degree ticks around bronze astrolabe bezel
        for (int t = 0; t < 24; ++t) {
            float a = static_cast<float>(t) * (2.0f * kPi / 24.0f);
            bool major = (t % 6 == 0);
            float rIn  = r + (major ? 1.0f : 2.5f);
            float rOut = r + (major ? 6.5f : 5.0f);
            dl->AddLine(
                ImVec2(center.x + std::cos(a) * rIn, center.y + std::sin(a) * rIn),
                ImVec2(center.x + std::cos(a) * rOut, center.y + std::sin(a) * rOut),
                major ? pal::BronzeBright : pal::BronzeDim, major ? 1.8f : 1.0f);
        }
        dl->AddCircle(center, r + 1.0f, pal::BronzeFrame, 48, 2.0f);
        dl->AddCircle(center, r + 5.5f, pal::BronzeDim, 48, 1.2f);

        const float worldSz = std::max(renderer.Heightfield().params.worldSize, 1.0f);
        auto toMini = [&](float wx, float wz) -> ImVec2 {
            float u = std::clamp((wx + worldSz * 0.5f) / worldSz, 0.06f, 0.94f);
            float v = std::clamp((wz + worldSz * 0.5f) / worldSz, 0.06f, 0.94f);
            ImVec2 pt(imgP0.x + u * mapSize, imgP0.y + v * mapSize);
            ImVec2 d(pt.x - center.x, pt.y - center.y);
            float len = std::sqrt(d.x * d.x + d.y * d.y);
            if (len > r - 6.0f && len > 1e-4f) {
                pt.x = center.x + d.x / len * (r - 6.0f);
                pt.y = center.y + d.y / len * (r - 6.0f);
            }
            return pt;
        };

        // Villages
        const auto& hf = renderer.Heightfield();
        const auto& vHps = director.VillageHps();
        const auto& vSafes = director.VillageSafes();
        for (size_t vi = 0; vi < hf.stats.villages.size(); ++vi) {
            ImVec2 vp = toMini(hf.stats.villages[vi].center.x, hf.stats.villages[vi].center.z);
            bool alive = (vi >= vHps.size()) || (vHps[vi] > 0.01f);
            bool safe  = (vi >= vSafes.size()) || vSafes[vi];
            ImU32 vCol = !alive ? IM_COL32(110, 110, 115, 220) : (safe ? pal::VerdantEmerald : pal::DangerCrimson);
            dl->AddCircleFilled(vp, 4.2f, vCol, 12);
            dl->AddCircle(vp, 4.8f, IM_COL32(10, 12, 16, 235), 12, 1.3f);
        }

        // Totems
        for (const auto& tr : director.Villagers().Totems()) {
            ImVec2 tp = toMini(tr.pos.x, tr.pos.z);
            ImU32 tCol = tr.awakened ? pal::LagoonTeal : (tr.pathLinked ? IM_COL32(255, 214, 82, 255) : pal::MoltenEmber);
            DrawDiamondIcon(dl, tp, 4.8f, tCol, true);
        }

        // Marching Shamans
        for (const auto& ag : director.Villagers().Agents()) {
            if (ag.role != AgentRole::Shaman) continue;
            dl->AddCircleFilled(toMini(ag.pos.x, ag.pos.z), 1.8f, IM_COL32(255, 225, 115, 235));
        }

        // Live Camera Target + FOV Wedge Cone!
        ImVec2 cp = toMini(camera.Target().x, camera.Target().z);
        glm::vec3 fwd = camera.Forward();
        float fLen = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
        if (fLen > 1e-4f) {
            float ang = std::atan2(fwd.z / fLen, fwd.x / fLen);
            float halfFov = 0.44f;
            float coneLen = compact ? 14.0f : 20.0f;
            ImVec2 c1(cp.x + std::cos(ang - halfFov) * coneLen, cp.y + std::sin(ang - halfFov) * coneLen);
            ImVec2 c2(cp.x + std::cos(ang + halfFov) * coneLen, cp.y + std::sin(ang + halfFov) * coneLen);
            dl->AddTriangleFilled(cp, c1, c2, IM_COL32(255, 240, 200, 48));
            dl->AddLine(cp, c1, IM_COL32(255, 235, 185, 130), 1.0f);
            dl->AddLine(cp, c2, IM_COL32(255, 235, 185, 130), 1.0f);
        }
        dl->AddCircle(cp, 4.5f, IM_COL32(255, 250, 235, 235), 14, 1.4f);

        // Pulsing Tsunami Coastal Arc
        if (renderer.Fluid().IsTsunamiActive()) {
            float pulse = 0.55f + 0.45f * std::sin(simTime * 10.0f);
            ImU32 tCol = WithAlpha(pal::DangerCrimson, static_cast<int>(165 + 90 * pulse));
            int edge = renderer.Fluid().TsunamiEdge();
            float midA = (edge == 0) ? kPi : (edge == 1) ? 0.0f : (edge == 2) ? (-kPi * 0.5f) : (kPi * 0.5f);
            dl->PathClear();
            dl->PathArcTo(center, r + 2.5f, midA - 0.65f, midA + 0.65f, 18);
            dl->PathStroke(tCol, 0, 4.2f);
        }

        // Cardinal N/S/E/W Medallions on the Bronze Ring
        auto cardinal = [&](float ang, const char* lbl) {
            ImVec2 p(center.x + std::cos(ang) * (r + 2.0f), center.y + std::sin(ang) * (r + 2.0f));
            dl->AddCircleFilled(p, 7.5f, IM_COL32(16, 18, 24, 242), 14);
            dl->AddCircle(p, 7.5f, pal::BronzeFrame, 14, 1.1f);
            DrawFontTextCentered(dl, fonts.small, p, pal::BronzeBright, lbl, false);
        };
        cardinal(-kPi * 0.5f, "N");
        cardinal(kPi * 0.5f,  "S");
        cardinal(kPi,         "W");
        cardinal(0.0f,        "E");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void GameHUD::DrawQuickSettingsPopover(float sw, float sh, RenderConfig& config, const editor::UiFonts& fonts, HudActions& actions) const {
    const float w = 276.0f;
    const float h = 336.0f;
    ImVec2 p0(std::max(16.0f, sw - 462.0f), 52.0f);
    if (p0.x + w > sw - 196.0f) p0.x = std::max(16.0f, sw - 196.0f - w);
    if (p0.y + h > sh - 14.0f) p0.y = sh - h - 14.0f;
    ImVec2 p1(p0.x + w, p0.y + h);

    ImGui::SetNextWindowPos(p0, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGuiWindowFlags qFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
    if (ImGui::Begin("##QuickSettingsPopover", nullptr, qFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        DrawSculptedPanel(dl, p0, p1, pal::BronzeBright, 8.0f, 242);
        DrawFontText(dl, fonts.body, ImVec2(p0.x + 14.0f, p0.y + 10.0f), pal::BronzeBright, "QUICK SETTINGS");
        if (DrawOrnateButton("##CloseQS", ImVec2(p1.x - 36.0f, p0.y + 8.0f), ImVec2(24.0f, 22.0f), "X", pal::BronzeFrame, false, fonts.small, dl)) {
            actions.requestToggleSettings = true;
        }
        ImGui::SetCursorScreenPos(ImVec2(p0.x + 14.0f, p0.y + 40.0f));
        ImGui::BeginGroup();
        ImGui::Checkbox("Mute Audio", &config.audioMuted);
        ImGui::SetNextItemWidth(w - 28.0f);
        float masterPct = config.masterVolume * 100.0f;
        if (ImGui::SliderFloat("##MasterVol", &masterPct, 0.0f, 100.0f, "Master %.0f%%")) {
            config.masterVolume = masterPct * 0.01f;
        }
        ImGui::SetNextItemWidth(w - 28.0f);
        float musicPct = config.musicVolume * 100.0f;
        if (ImGui::SliderFloat("##MusicVol", &musicPct, 0.0f, 100.0f, "Music %.0f%%")) {
            config.musicVolume = musicPct * 0.01f;
        }
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.48f, 1.0f), "Graphics Quality (%s)", GraphicsQualityName(config.quality));
        const char* qLabels[4] = {"Low", "Med", "High", "Ultra"};
        const float qBtnW = (w - 28.0f - 12.0f) * 0.25f;
        for (int qi = 0; qi < 4; ++qi) {
            if (qi > 0) ImGui::SameLine(0.0f, 4.0f);
            bool activeQ = (static_cast<int>(config.quality) == qi);
            if (activeQ) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.56f, 0.40f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.14f, 0.68f, 0.48f, 1.0f));
            }
            if (ImGui::Button(qLabels[qi], ImVec2(qBtnW, 24.0f))) {
                ApplyGraphicsQualityPreset(config, static_cast<GraphicsQuality>(qi));
            }
            if (activeQ) ImGui::PopStyleColor(2);
        }
        ImGui::SetNextItemWidth(w - 28.0f);
        float scalePct = config.renderScale * 100.0f;
        if (ImGui::SliderFloat("##RenderScale", &scalePct, 60.0f, 100.0f, "3D Scale %.0f%%")) {
            config.renderScale = std::clamp(scalePct * 0.01f, 0.60f, 1.0f);
        }
        ImGui::Checkbox("Volumetric Sun Shafts", &config.enableVolumetrics);
        ImGui::Checkbox("AgX Bloom & Atmosphere", &config.enableBloom);
        ImGui::Checkbox("Screen-Space GTAO", &config.enableGTAO);
        if (ImGui::Button("Reset Hero Camera [F12]", ImVec2(w - 28.0f, 26.0f))) {
            actions.requestResetCamera = true;
            actions.requestToggleSettings = true;
        }
        ImGui::EndGroup();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void GameHUD::DrawRadialWheel(
    float sw, float sh,
    const GameDirector& director,
    const BreathController& breath,
    const HudViewState& viewState,
    const editor::UiFonts& fonts,
    float /*simTime*/,
    HudActions& actions) const {
    const float innerR = 44.0f;
    const float outerR = 134.0f;
    ImVec2 c(
        std::clamp(viewState.radialCenter.x, outerR + 18.0f, sw - outerR - 18.0f),
        std::clamp(viewState.radialCenter.y, outerR + 18.0f, sh - outerR - 18.0f));

    // Invisible ImGui capture window over the radial wheel prevents click-through to HUD/world underneath!
    const float capR = outerR + 24.0f;
    ImGui::SetNextWindowPos(ImVec2(c.x - capR, c.y - capR), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(capR * 2.0f, capR * 2.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##RadialWheelCapture", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
                     | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus)) {
        ImGui::InvisibleButton("##RadialCapBtn", ImVec2(capR * 2.0f, capR * 2.0f));
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddCircleFilled(c, outerR + 10.0f, IM_COL32(6, 7, 11, 210), 48);
    dl->AddCircle(c, outerR + 4.0f, pal::BronzeFrame, 48, 1.8f);

    ImVec2 mp = ImGui::GetIO().MousePos;
    float mdx = mp.x - c.x;
    float mdy = mp.y - c.y;
    float mDist = std::sqrt(mdx * mdx + mdy * mdy);
    float mAng = std::atan2(mdy, mdx); // [-pi, pi]

    int hovered = -1;
    if (mDist < innerR) {
        hovered = 8; // Center hub: Auto
    } else if (mDist <= outerR + 36.0f) {
        // 8 wedges starting from top (-pi/2) clockwise
        float rel = mAng - (-kPi * 0.5f - kPi / 8.0f);
        while (rel < 0.0f) rel += 2.0f * kPi;
        while (rel >= 2.0f * kPi) rel -= 2.0f * kPi;
        hovered = std::clamp(static_cast<int>(rel / (2.0f * kPi / 8.0f)), 0, 7);
    }
    actions.hoveredRadialWedge = hovered;

    const char* wNames[8] = {"Petrify", "Rain", "Uplift", "CryoLock", "Meteor", "Sand", "Water", "Surge"};
    const ImU32 wCols[8] = {
        IM_COL32(115, 185, 255, 255),
        IM_COL32(82, 224, 142, 255),
        IM_COL32(255, 195, 70, 255),
        IM_COL32(56, 212, 218, 255),
        IM_COL32(245, 102, 48, 255),
        IM_COL32(242, 194, 82, 255),
        IM_COL32(64, 196, 255, 255),
        IM_COL32(255, 215, 92, 255)
    };

    for (int i = 0; i < 8; ++i) {
        float a0 = -kPi * 0.5f - kPi / 8.0f + static_cast<float>(i) * (2.0f * kPi / 8.0f);
        float a1 = a0 + (2.0f * kPi / 8.0f);
        float aMid = 0.5f * (a0 + a1);
        bool isHov = (hovered == i);
        bool enabled = true;
        if (i < 5) enabled = (director.PowerCharges(i) > 0);
        else if (i == 7) enabled = (director.Devotion() >= 40.0f);

        ImU32 fillCol = isHov
            ? WithAlpha(wCols[i], enabled ? 95 : 35)
            : IM_COL32(22, 24, 32, enabled ? 215 : 140);
        ImU32 rimCol = isHov ? wCols[i] : pal::BronzeDim;

        // Draw annular wedge polygon
        const int segs = 8;
        ImVec2 poly[(segs + 1) * 2];
        for (int s = 0; s <= segs; ++s) {
            float a = a0 + (a1 - a0) * (static_cast<float>(s) / segs);
            poly[s] = ImVec2(c.x + std::cos(a) * outerR, c.y + std::sin(a) * outerR);
        }
        for (int s = 0; s <= segs; ++s) {
            float a = a1 - (a1 - a0) * (static_cast<float>(s) / segs);
            poly[segs + 1 + s] = ImVec2(c.x + std::cos(a) * innerR, c.y + std::sin(a) * innerR);
        }
        dl->AddConvexPolyFilled(poly, (segs + 1) * 2, fillCol);
        dl->AddPolyline(poly, (segs + 1) * 2, rimCol, ImDrawFlags_Closed, isHov ? 2.2f : 1.1f);

        float midR = (innerR + outerR) * 0.5f;
        ImVec2 icPos(c.x + std::cos(aMid) * midR, c.y + std::sin(aMid) * midR - 8.0f);
        ImU32 iconCol = enabled ? wCols[i] : IM_COL32(95, 98, 108, 150);
        if (i < 5) {
            DrawPowerVectorIcon(dl, icPos, 10.0f, i, iconCol);
        } else if (i == 5) {
            DrawDiamondIcon(dl, icPos, 9.0f, iconCol, true);
        } else if (i == 6) {
            DrawWaveIcon(dl, icPos, 9.0f, iconCol);
        } else {
            DrawSunDialIcon(dl, icPos, 9.5f, iconCol);
        }
        DrawFontTextCentered(dl, fonts.small, ImVec2(icPos.x, icPos.y + 18.0f), enabled ? pal::IvoryText : pal::MutedStone, wNames[i]);
    }

    // Center Hub
    bool hubHov = (hovered == 8);
    dl->AddCircleFilled(c, innerR - 2.0f, hubHov ? IM_COL32(42, 46, 58, 245) : IM_COL32(16, 18, 24, 245), 28);
    dl->AddCircle(c, innerR - 2.0f, hubHov ? pal::BronzeBright : pal::BronzeFrame, 28, 1.8f);
    const char* hubTxt = (hovered >= 0 && hovered < 8) ? wNames[hovered]
                       : (breath.State().pickupFilter == BreathMaterial::None ? "AUTO [Z]" : "LOCK AUTO");
    DrawFontTextCentered(dl, fonts.small, c, pal::BronzeBright, hubTxt);

    // Also allow clicking inside the radial wheel when toggled via button, or dismissing on outside/RMB click!
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        actions.requestCloseRadial = true;
    } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (hovered < 0) {
            actions.requestCloseRadial = true;
        } else {
            bool wedEnabled = true;
            if (hovered < 5) wedEnabled = (director.PowerCharges(hovered) > 0);
            else if (hovered == 7) wedEnabled = (director.Devotion() >= 40.0f);
            if (wedEnabled) {
                if (hovered < 5) actions.requestPowerSlot = hovered;
                else if (hovered == 5) actions.requestElementFilter = 1;
                else if (hovered == 6) actions.requestElementFilter = 2;
                else if (hovered == 7) actions.requestTriggerZealBlessing = true;
                else if (hovered == 8) actions.requestElementFilter = 0;
                actions.requestCloseRadial = true;
            }
        }
    }
}

void GameHUD::DrawWorldMarkers(
    const GameDirector& director,
    const BreathController& breath,
    const render::SceneRenderer& renderer,
    const Camera& camera,
    const RenderConfig& config,
    const editor::UiFonts& fonts,
    float simTime,
    HudActions& actions) const {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float sw = vp->Size.x;
    const float sh = vp->Size.y;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const glm::mat4 stdVP = camera.GetStandardProj() * camera.GetView();
    const auto& hf = renderer.Heightfield();
    const auto& stats = hf.stats;
    const auto& obj = director.Objectives();
    const glm::vec2 curXZ = breath.State().cursorXZ;
    const ImVec2 mp = ImGui::GetIO().MousePos;

    // 0. Live BFS Safe-Path Spirit Trails
    for (const auto& tr : director.Villagers().Totems()) {
        if (!tr.pathLinked || tr.bfsPathXZ.size() < 2) continue;
        std::vector<ImVec2> pts;
        pts.reserve(tr.bfsPathXZ.size());
        for (const auto& xz : tr.bfsPathXZ) {
            float y = hf.SampleHeight(xz.x, xz.y) + 1.15f;
            ImVec2 scr;
            if (ProjectWorldToScreen(glm::vec3(xz.x, y, xz.y), stdVP, sw, sh, scr)) {
                pts.push_back(scr);
            }
        }
        if (pts.size() >= 2) {
            ImU32 glowCol = tr.awakened ? IM_COL32(56, 212, 218, 62) : IM_COL32(255, 195, 75, 72);
            ImU32 lineCol = tr.awakened ? IM_COL32(180, 248, 255, 165) : IM_COL32(255, 230, 145, 175);
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                dl->AddLine(pts[i], pts[i + 1], glowCol, 6.0f);
                dl->AddLine(pts[i], pts[i + 1], lineCol, 2.0f);
            }
            for (int b = 0; b < 3; ++b) {
                float u = std::fmod(simTime * 0.24f + static_cast<float>(b) / 3.0f, 1.0f);
                float fIdx = u * static_cast<float>(pts.size() - 1);
                size_t i0 = std::min(static_cast<size_t>(fIdx), pts.size() - 2);
                float frac = fIdx - static_cast<float>(i0);
                ImVec2 pos(pts[i0].x + (pts[i0 + 1].x - pts[i0].x) * frac,
                           pts[i0].y + (pts[i0 + 1].y - pts[i0].y) * frac);
                dl->AddCircleFilled(pos, 7.0f, glowCol, 14);
                dl->AddCircleFilled(pos, 3.4f, IM_COL32(255, 248, 195, 240), 12);
            }
        }
    }

    // 0b. Subtle crimson danger vignette when any Village takes active damage
    if (!obj.villageSafe && !director.IsSandbox()) {
        float pulse = 0.55f + 0.45f * std::sin(simTime * 7.5f);
        int alpha = static_cast<int>(85.0f * pulse);
        dl->AddRect(ImVec2(2.0f, 2.0f), ImVec2(sw - 2.0f, sh - 2.0f), IM_COL32(255, 42, 28, alpha), 0.0f, 0, 7.0f);
    }

    // 1. Clean Circular Village Shield Crests
    const auto& vHps = director.VillageHps();
    const auto& vSafes = director.VillageSafes();
    for (size_t vi = 0; vi < stats.villages.size(); ++vi) {
        const auto& vs = stats.villages[vi];
        ImVec2 vScr;
        if (ProjectWorldToScreen(vs.center + glm::vec3(0.0f, 9.5f, 0.0f), stdVP, sw, sh, vScr)) {
            float hp = (vi < vHps.size()) ? vHps[vi] : obj.villageHp;
            bool safe = (vi < vSafes.size()) ? vSafes[vi] : obj.villageSafe;
            ImU32 vCol = (hp <= 0.01f) ? IM_COL32(140, 140, 145, 230) : (safe ? pal::VerdantEmerald : pal::DangerCrimson);

            dl->AddCircleFilled(vScr, 13.0f, IM_COL32(14, 16, 22, 224), 20);
            dl->AddCircle(vScr, 13.0f, vCol, 20, 2.0f);
            DrawHutIcon(dl, vScr, 7.0f, vCol);
            ImVec2 b0(vScr.x - 20.0f, vScr.y + 16.0f);
            ImVec2 b1(vScr.x + 20.0f, vScr.y + 20.5f);
            dl->AddRectFilled(b0, b1, IM_COL32(18, 20, 28, 220), 2.0f);
            dl->AddRectFilled(b0, ImVec2(b0.x + 40.0f * std::clamp(hp * 0.01f, 0.0f, 1.0f), b1.y), vCol, 2.0f);

            float distToCur = glm::length(curXZ - glm::vec2(vs.center.x, vs.center.z));
            if (!safe && hp > 0.01f) {
                char sub[48];
                std::snprintf(sub, sizeof(sub), "DANGER: %s (%.0f%%)", obj.activeHazard, hp);
                DrawBadge(dl, fonts.body, ImVec2(vScr.x, vScr.y - 16.0f), vs.name.c_str(), sub, vCol, hp * 0.01f);
            } else if (distToCur < 48.0f) {
                char sub[32];
                std::snprintf(sub, sizeof(sub), "HP %.0f%% - Safe", hp);
                DrawBadge(dl, fonts.body, ImVec2(vScr.x, vScr.y - 16.0f), vs.name.c_str(), sub, vCol);
            }
        }
    }

    // 2. Clean Totem Diamond Runes (with Click-to-Rally Shamans!)
    const auto& totems = director.Villagers().Totems();
    const int prioIdx = director.PriorityTotemIndex();
    for (int ti = 0; ti < static_cast<int>(totems.size()); ++ti) {
        const auto& tr = totems[ti];
        ImVec2 tScr;
        if (ProjectWorldToScreen(tr.pos + glm::vec3(0.0f, 12.0f, 0.0f), stdVP, sw, sh, tScr)) {
            bool isPrio = (ti == prioIdx && !tr.awakened);
            ImU32 tCol = tr.awakened ? pal::LagoonTeal
                       : (tr.ritualProgress > 0.01f ? pal::VerdantEmerald
                       : (isPrio ? IM_COL32(255, 224, 96, 255)
                       : (tr.pathLinked ? IM_COL32(255, 205, 85, 255) : pal::MoltenEmber)));
            ImVec2 d[4] = {{tScr.x, tScr.y - 12.0f}, {tScr.x + 12.0f, tScr.y}, {tScr.x, tScr.y + 12.0f}, {tScr.x - 12.0f, tScr.y}};
            dl->AddConvexPolyFilled(d, 4, IM_COL32(14, 16, 22, 225));
            dl->AddPolyline(d, 4, tCol, ImDrawFlags_Closed, isPrio ? 2.6f : 2.0f);
            dl->AddCircleFilled(tScr, 3.6f, tCol, 10);
            if (isPrio) {
                dl->AddCircle(tScr, 16.0f + std::sin(simTime * 5.0f) * 2.0f, WithAlpha(tCol, 150), 20, 1.4f);
            }

            bool mouseNear = ((mp.x - tScr.x) * (mp.x - tScr.x) + (mp.y - tScr.y) * (mp.y - tScr.y)) < (22.0f * 22.0f);
            if (!tr.awakened && mouseNear && !ImGui::GetIO().WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                actions.requestRallyTotemIdx = ti;
            }

            float distToCur = glm::length(curXZ - glm::vec2(tr.pos.x, tr.pos.z));
            if (distToCur < 48.0f || tr.ritualProgress > 0.01f || mouseNear) {
                const char* status = tr.awakened ? "ONLINE!"
                    : (tr.ritualProgress > 0.01f ? "SYNCING RELAY..."
                    : (mouseNear ? "Click to Rally Pathfinders!"
                    : (tr.pathLinked ? "Pathfinders En Route" : "Bridge Needed")));
                DrawBadge(dl, fonts.body, ImVec2(tScr.x, tScr.y - 16.0f), tr.name.c_str(), status, tCol,
                          (tr.ritualProgress > 0.01f && !tr.awakened) ? tr.ritualProgress : -1.0f);
            }
        }
    }

    // 2b. Compact Volcano Eruption Triangle
    bool eruptImminent = false;
    if (const auto* nextD = director.NextUpcomingDisaster()) {
        if (nextD->kind == DisasterKind::Eruption) {
            eruptImminent = (std::max(0.0f, nextD->timeSec - obj.elapsedSec) <= 6.0f);
        }
    }
    if (config.eruptionRate > 0.25f || eruptImminent) {
        ImVec2 cScr;
        if (ProjectWorldToScreen(stats.calderaCenter + glm::vec3(0.0f, 8.0f, 0.0f), stdVP, sw, sh, cScr)) {
            cScr.y = std::clamp(cScr.y, 134.0f, sh - 160.0f);
            float pulse = 0.7f + 0.3f * std::sin(simTime * 8.0f);
            ImU32 vCol = WithAlpha(pal::MoltenEmber, static_cast<int>(255 * pulse));
            dl->AddTriangleFilled(ImVec2(cScr.x, cScr.y - 14.0f), ImVec2(cScr.x + 13.0f, cScr.y + 8.0f), ImVec2(cScr.x - 13.0f, cScr.y + 8.0f), vCol);
            DrawFontTextCentered(dl, fonts.small, ImVec2(cScr.x, cScr.y), IM_COL32(16, 10, 6, 255), "!", false);
        }
    }

    // 3. Water Bridge Prompt & Ancient Passage Portal
    for (const auto& t : totems) {
        if (!t.awakened && !t.pathLinked && t.hasBlockedGap) {
            ImVec2 gapScr;
            float gh = renderer.Heightfield().SampleHeight(t.blockedGapXZ.x, t.blockedGapXZ.y);
            if (ProjectWorldToScreen(glm::vec3(t.blockedGapXZ.x, std::max(gh, 0.5f) + 3.0f, t.blockedGapXZ.y), stdVP, sw, sh, gapScr)) {
                DrawBadge(dl, fonts.body, gapScr, "BRIDGE HERE", "Pour Sand [LMB->RMB]", pal::BronzeBright);
            }
            break;
        }
    }
    // 3b. Interactive L01 First-Moment 3D World Guide Markers (shows new players EXACTLY where to scoop & build!)
    const auto& tutW = director.Tutorial();
    if (director.ActiveLevel().id == "L01" && !director.IsSandbox() && tutW.guidedActive && !tutW.dismissed && tutW.guidedStep <= 2) {
        glm::vec3 wp = stats.breachSpot;
        const char* wTitle = "POUR WALL HERE";
        const char* wSub   = "Hold [RIGHT CLICK] to Pour Sand";
        ImU32 wCol = pal::VerdantEmerald;
        if (tutW.guidedStep == 0) {
            wp = glm::mix(stats.villageSpot, stats.totemSpot, 0.45f);
            wp.y = std::max(renderer.Heightfield().SampleHeight(wp.x, wp.z), 0.5f);
            wTitle = "1. SCOOP SAND HERE";
            wSub   = "Hold [LEFT CLICK] on beach";
            wCol   = pal::BronzeBright;
        } else if (tutW.guidedStep == 2) {
            wp = stats.breachSpot;
            wp.y = std::max(renderer.Heightfield().SampleHeight(wp.x, wp.z), 1.0f);
            wTitle = "3. RAISE SEAWALL HERE";
            wSub   = "Press [3] UPLIFT + Left-Click";
            wCol   = pal::LagoonTeal;
        } else {
            wp = stats.breachSpot;
            wp.y = std::max(renderer.Heightfield().SampleHeight(wp.x, wp.z), 1.0f);
            wTitle = "2. POUR SAND WALL HERE";
        }
        ImVec2 wScr;
        float bob = std::sin(simTime * 5.0f) * 3.0f;
        if (ProjectWorldToScreen(wp + glm::vec3(0.0f, 9.0f + bob * 0.4f, 0.0f), stdVP, sw, sh, wScr)) {
            dl->AddCircle(wScr, 18.0f + std::sin(simTime * 6.0f) * 3.0f, wCol, 24, 2.4f);
            DrawBadge(dl, fonts.body, ImVec2(wScr.x, wScr.y - 26.0f), wTitle, wSub, wCol);
        }
    }
    if (director.Villagers().IsPassageOpen()) {
        ImVec2 passScr;
        if (ProjectWorldToScreen(stats.passageSpot + glm::vec3(0.0f, 15.0f, 0.0f), stdVP, sw, sh, passScr)) {
            DrawBadge(dl, fonts.body, passScr, "EVACUATION GATE", "All Relays Synchronized!", pal::LagoonTeal);
        }
    }

    // 4. Floating World Callouts (rising & fading smoothly)
    for (const auto& co : director.Callouts()) {
        float t = std::clamp(co.age / std::max(co.lifetime, 0.1f), 0.0f, 1.0f);
        float alpha = (t < 0.2f) ? (t / 0.2f) : (1.0f - (t - 0.2f) / 0.8f);
        ImVec2 cScr;
        if (ProjectWorldToScreen(co.worldPos + glm::vec3(0.0f, t * 14.0f, 0.0f), stdVP, sw, sh, cScr)) {
            ImU32 col = IM_COL32(
                static_cast<int>(co.color.r * 255.0f),
                static_cast<int>(co.color.g * 255.0f),
                static_cast<int>(co.color.b * 255.0f),
                static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
            DrawFontTextCentered(dl, fonts.body, cScr, col, co.text.c_str(), true);
        }
    }

    // 5. Off-Screen Directional Threat Pointers (for active volcano or tsunami coast!)
    auto drawOffscreenPointer = [&](const glm::vec3& worldPos, const char* lbl, ImU32 col, int focusKind) {
        ImVec2 scr;
        if (ProjectWorldToScreen(worldPos, stdVP, sw, sh, scr)) {
            if (scr.x > 40.0f && scr.x < sw - 40.0f && scr.y > 60.0f && scr.y < sh - 130.0f) return;
        }
        glm::vec4 clip = stdVP * glm::vec4(worldPos, 1.0f);
        glm::vec2 dir(clip.x, -clip.y);
        if (clip.w < 0.0f) dir = -dir;
        float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
        if (len < 1e-4f) dir = glm::vec2(0.0f, -1.0f);
        else dir /= len;

        float marginX = sw * 0.5f - 62.0f;
        float marginY = sh * 0.5f - 86.0f;
        float sx = (std::abs(dir.x) > 1e-4f) ? (marginX / std::abs(dir.x)) : 1e6f;
        float sy = (std::abs(dir.y) > 1e-4f) ? (marginY / std::abs(dir.y)) : 1e6f;
        float scale = std::min(sx, sy);
        ImVec2 edgePos(sw * 0.5f + dir.x * scale, sh * 0.5f + dir.y * scale);
        dl->AddCircleFilled(edgePos, 17.0f, IM_COL32(16, 18, 24, 232), 20);
        dl->AddCircle(edgePos, 17.0f, col, 20, 2.0f);
        DrawFontTextCentered(dl, fonts.small, edgePos, col, lbl, false);
        if (((mp.x - edgePos.x) * (mp.x - edgePos.x) + (mp.y - edgePos.y) * (mp.y - edgePos.y)) < (20.0f * 20.0f)
            && !ImGui::GetIO().WantCaptureMouse
            && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            actions.requestFocusKind = focusKind;
        }
    };
    if (config.eruptionRate > 0.25f) {
        drawOffscreenPointer(stats.calderaCenter, "VOLC", pal::MoltenEmber, 1);
    }
    if (renderer.Fluid().IsTsunamiActive()) {
        int edge = renderer.Fluid().TsunamiEdge();
        glm::vec3 coast(0.0f, 8.0f, 160.0f);
        if (edge == 0) coast = glm::vec3(-160.0f, 8.0f, 0.0f);
        else if (edge == 1) coast = glm::vec3(160.0f, 8.0f, 0.0f);
        else if (edge == 2) coast = glm::vec3(0.0f, 8.0f, -160.0f);
        drawOffscreenPointer(coast, "WAVE", pal::LagoonTeal, 2);
    }

    // 6. Diegetic Cursor Probe Pill (sculpted obsidian mini-tag)
    if (director.Mode() == GameMode::Playing) {
        const auto& bs = breath.State();
        ImVec2 orbScr;
        if (ProjectWorldToScreen(breath.OrbWorldPosition(0.0f) + glm::vec3(5.5f, 1.5f, 0.0f), stdVP, sw, sh, orbScr)) {
            char probeTxt[64];
            if (bs.activeMode == 1)      std::snprintf(probeTxt, sizeof(probeTxt), "Scooping %s (%.0f%%)", BreathMaterialName(bs.carried), bs.fill * 100.0f);
            else if (bs.activeMode == 2) std::snprintf(probeTxt, sizeof(probeTxt), "Pouring %s (%.0f%%)", BreathMaterialName(bs.carried), bs.fill * 100.0f);
            else if (bs.fill > 0.02f)    std::snprintf(probeTxt, sizeof(probeTxt), "%s | Hold RMB to Pour", BreathMaterialName(bs.carried));
            else                         std::snprintf(probeTxt, sizeof(probeTxt), "%s | Hold LMB", BreathMaterialName(bs.hoveredMat));
            ImVec2 sz = CalcFontSize(fonts.small, probeTxt);
            float px = orbScr.x;
            float py = orbScr.y;
            bool overlapsHud = (py < 130.0f) || (py > sh - 165.0f) || (px < 265.0f && py < 340.0f) || (px > sw - 210.0f && py < 230.0f);
            if (!overlapsHud && px > 12.0f && px + sz.x + 18.0f < sw) {
                ImVec2 pp0(px - 8.0f, py - 4.0f);
                ImVec2 pp1(px + sz.x + 8.0f, py + sz.y + 4.0f);
                DrawSculptedPanel(dl, pp0, pp1, pal::BronzeDim, 4.0f, 200);
                DrawFontText(dl, fonts.small, ImVec2(px, py), pal::IvoryText, probeTxt, false);
            }
        }
    }
}

HudActions GameHUD::Draw(
    const GameDirector& director,
    const BreathController& breath,
    const render::SceneRenderer& renderer,
    const Camera& camera,
    RenderConfig& config,
    const TimeStep& timeStep,
    const rhi::GpuProfiler& /*profiler*/,
    const editor::UiFonts& fonts,
    const HudViewState& viewState) const {
    HudActions actions;
    if (!viewState.showHud || config.inspectorOpen) return actions;

    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float sw = vp->Size.x;
    const float sh = vp->Size.y;
    const bool compact = (sw < 1080.0f);
    const GameMode mode = director.Mode();
    const float simTime = static_cast<float>(timeStep.SimTime());

    if (viewState.showHelpModal) {
        DrawHelpModal(sw, sh, fonts, actions);
        return actions;
    }

    if (mode == GameMode::MainMenu && viewState.showCampaignMap) {
        DrawCampaignMapModal(sw, sh, director, fonts, actions);
        return actions;
    }

    // =========================================================================
    // 1. FRAMELESS CINEMATIC TITLE SCREEN (smooth dark vignette, zero opaque box!)
    // =========================================================================
    if (mode == GameMode::MainMenu) {
        ImDrawList* bgDl = ImGui::GetBackgroundDrawList();
        const float vigW = std::min(560.0f, sw * 0.56f);
        bgDl->AddRectFilledMultiColor(
            ImVec2(0.0f, 0.0f), ImVec2(vigW, sh),
            IM_COL32(8, 10, 14, 228), IM_COL32(8, 10, 14, 0),
            IM_COL32(8, 10, 14, 0),   IM_COL32(8, 10, 14, 228));

        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(vigW, sh), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        ImGuiWindowFlags mFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
            | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
        if (ImGui::Begin("##FramelessMenu", nullptr, mFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float x0 = compact ? 22.0f : 48.0f;
            float y = std::max(36.0f, sh * 0.5f - 220.0f);

            // Monumental Serif Title + Gold Diamond Flourish + Lagoon Subtitle
            DrawFontText(dl, fonts.title, ImVec2(x0, y), IM_COL32(248, 232, 192, 255), "PRIMORDIA");
            y += 52.0f;
            dl->AddLine(ImVec2(x0, y), ImVec2(x0 + 250.0f, y), pal::BronzeFrame, 1.5f);
            DrawDiamondIcon(dl, ImVec2(x0 + 125.0f, y), 4.5f, pal::BronzeBright, true);
            y += 10.0f;
            DrawFontText(dl, fonts.subtitle, ImVec2(x0, y), pal::LagoonTeal, "A S H   &   T I D E");
            y += 28.0f;

            char starBuf[48];
            std::snprintf(starBuf, sizeof(starBuf), "Voyage Stars: %d / %d",
                          director.TotalEarnedStars(), static_cast<int>(director.AllLevels().size()) * 3);
            DrawFontText(dl, fonts.small, ImVec2(x0, y), pal::BronzeBright, starBuf);
            y += 32.0f;

            const float btnW = std::min(300.0f, vigW - x0 - 24.0f);
            if (DrawOrnateButton("##MenuPlay", ImVec2(x0, y), ImVec2(btnW, 44.0f), "PLAY  L01: TETHER SEVERED", pal::BronzeBright, true, fonts.body, dl)) {
                actions.requestStartLevel = true;
                actions.levelId = "L01";
            }
            y += 54.0f;
            if (DrawOrnateButton("##MenuCamp", ImVec2(x0, y), ImVec2(btnW, 38.0f), "CAMPAIGN ARCHIPELAGO (12)", pal::LagoonTeal, false, fonts.body, dl)) {
                actions.requestToggleCampaignMap = true;
            }
            y += 46.0f;
            if (DrawOrnateButton("##MenuSand", ImVec2(x0, y), ImVec2(btnW, 38.0f), "SANDBOX WORLD (CANYON)", pal::VerdantEmerald, false, fonts.body, dl)) {
                actions.requestStartSandbox = true;
                actions.sandboxArchetype = sim::IslandArchetype::CanyonWaterfalls;
            }
            y += 46.0f;
            if (DrawOrnateButton("##MenuCodex", ImVec2(x0, y), ImVec2(btnW * 0.38f, 34.0f), "MANUAL [H]", pal::BronzeFrame, false, fonts.small, dl)) {
                actions.requestToggleHelp = true;
            }
            if (DrawOrnateButton("##MenuHub", ImVec2(x0 + btnW * 0.40f, y), ImVec2(btnW * 0.34f, 34.0f), "HUB", pal::LagoonTeal, false, fonts.small, dl)) {
                actions.requestReturnToHub = true;
            }
            if (DrawOrnateButton("##MenuQuit", ImVec2(x0 + btnW * 0.76f, y), ImVec2(btnW * 0.24f, 34.0f), "QUIT", pal::DangerCrimson, false, fonts.small, dl)) {
                actions.requestQuit = true;
            }

            // Discreet Bottom-Left Showcase Strip
            const float footY = sh - 38.0f;
            auto footBtn = [&](const char* id, float fx, float fw, const char* lbl, auto onClick) {
                ImGui::SetCursorScreenPos(ImVec2(fx, footY));
                if (ImGui::InvisibleButton(id, ImVec2(fw, 24.0f))) onClick();
                bool hov = ImGui::IsItemHovered();
                DrawFontText(dl, fonts.small, ImVec2(fx, footY + 3.0f), hov ? pal::BronzeBright : pal::MutedStone, lbl);
            };
            footBtn("##F9Btn",  x0,         88.0f, "[F9] Eruption", [&]() { actions.requestDemoPreset = 9; });
            footBtn("##F10Btn", x0 + 96.0f, 96.0f, "[F10] Night Tide", [&]() { actions.requestDemoPreset = 10; });
            footBtn("##F11Btn", x0 + 200.0f, 96.0f, "[F11] Cataclysm", [&]() { actions.requestDemoPreset = 11; });
            footBtn("##TabBtn", x0 + 304.0f, 96.0f, "[Tab] Inspector", [&]() { actions.requestOpenInspector = true; });
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        return actions;
    }

    // =========================================================================
    // 1b. ZEN PHOTO MODE [F1] — Pure unobstructed 3D world + whisper-thin exit pill
    // =========================================================================
    if (viewState.zenPhotoMode && mode == GameMode::Playing) {
        ImGui::SetNextWindowPos(ImVec2(sw - 196.0f, sh - 44.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(182.0f, 30.0f), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##ZenPill", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            if (DrawOrnateButton("##ExitZen", ImVec2(sw - 196.0f, sh - 44.0f), ImVec2(182.0f, 30.0f), "Photo Mode  |  [F1] HUD", pal::BronzeFrame, false, fonts.small, dl)) {
                actions.requestToggleZenMode = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        return actions;
    }

    // =========================================================================
    // 1B. STRICT MODAL EXCLUSIVITY: PAUSE / VICTORY / DEFEAT ISOLATED FROM HUD
    // =========================================================================
    if (mode == GameMode::Paused || mode == GameMode::Victory || mode == GameMode::Defeat) {
        const auto& lv = director.ActiveLevel();
        const auto& obj = director.Objectives();
        const float mW = 470.0f;
        const float mH = 290.0f;
        ImVec2 mp0((sw - mW) * 0.5f, (sh - mH) * 0.5f);
        ImVec2 mp1(mp0.x + mW, mp0.y + mH);
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(sw, sh), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##EndModal", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(sw, sh), IM_COL32(4, 6, 12, 152));
            ImU32 acc = (mode == GameMode::Victory) ? pal::VerdantEmerald
                      : ((mode == GameMode::Defeat) ? pal::DangerCrimson : pal::BronzeBright);
            DrawSculptedPanel(dl, mp0, mp1, acc, 12.0f, 246);

            if (mode == GameMode::Victory) {
                const bool isLastIsland = (director.ActiveLevelIndex() + 1 >= director.AllLevels().size());
                const bool isAct1Finale = (director.ActiveLevel().id == "L05");
                const char* vicHdr = isLastIsland ? "VERIDIA SAVED! CAMPAIGN COMPLETE!"
                                   : (isAct1Finale ? "ACT I COMPLETE! SHIFT TO ORBITAL FRONT!" : "SECTOR STABILIZED!");
                DrawFontTextCentered(dl, fonts.heading, ImVec2(sw * 0.5f, mp0.y + 32.0f),
                                     isAct1Finale ? pal::LagoonTeal : pal::VerdantEmerald, vicHdr);
                for (int s = 0; s < 3; ++s) {
                    DrawVectorStar(dl, ImVec2(sw * 0.5f + static_cast<float>(s - 1) * 34.0f, mp0.y + 68.0f),
                                   13.0f, 5.8f,
                                   (s < obj.starsEarned) ? IM_COL32(255, 212, 68, 255) : IM_COL32(72, 76, 88, 190),
                                   s < obj.starsEarned);
                }
                char stat1[64], stat2[96];
                std::snprintf(stat1, sizeof(stat1), "Outpost HP: %.0f%%   |   Biosphere: %.0f%%", obj.villageHp, obj.vegetationPct);
                if (isAct1Finale) {
                    std::snprintf(stat2, sizeof(stat2), "A.E.G.I.S. is firing from orbit! Switch to LUX-7 in HELIOCLAST (Act II)!");
                } else {
                    std::snprintf(stat2, sizeof(stat2), "Terra-Relays Online: %d / %d   |   Feats: %d",
                                  director.Villagers().AwakenedTotemCount(), director.Villagers().TotalTotemCount(), director.EngineeringFeats());
                }
                DrawFontTextCentered(dl, fonts.body, ImVec2(sw * 0.5f, mp0.y + 114.0f), pal::IvoryText, stat1);
                DrawFontTextCentered(dl, fonts.small, ImVec2(sw * 0.5f, mp0.y + 140.0f),
                                     isAct1Finale ? pal::LagoonTeal : pal::MutedStone, stat2);

                if (isAct1Finale) {
                    if (DrawOrnateButton("##VicAct2", ImVec2(mp0.x + 28.0f, mp0.y + 178.0f), ImVec2(226.0f, 40.0f),
                                         "ACT II: HELIOCLAST (ORBIT)", pal::LagoonTeal, true, fonts.body, dl)) {
                        actions.requestShiftToAct2Helioclast = true;
                    }
                    if (DrawOrnateButton("##VicNext6", ImVec2(mp0.x + 264.0f, mp0.y + 178.0f), ImVec2(178.0f, 40.0f),
                                         "STAY: SECTOR L06", pal::BronzeFrame, false, fonts.small, dl)) {
                        actions.requestNextLevel = true;
                    }
                } else {
                    if (DrawOrnateButton("##VicNext", ImVec2(mp0.x + 28.0f, mp0.y + 178.0f), ImVec2(200.0f, 40.0f),
                                         isLastIsland ? "REPLAY CAMPAIGN" : "NEXT SECTOR", pal::BronzeBright, true, fonts.body, dl)) actions.requestNextLevel = true;
                    if (DrawOrnateButton("##VicRep",  ImVec2(mp0.x + 242.0f, mp0.y + 178.0f), ImVec2(200.0f, 40.0f), "REPLAY", pal::BronzeFrame, false, fonts.body, dl)) actions.requestRestartLevel = true;
                }
                if (DrawOrnateButton("##VicMenu", ImVec2(mp0.x + 28.0f, mp0.y + 228.0f), ImVec2(200.0f, 36.0f), "MAIN MENU", pal::BronzeDim, false, fonts.small, dl)) actions.requestMainMenu = true;
                if (DrawOrnateButton("##VicHub",  ImVec2(mp0.x + 242.0f, mp0.y + 228.0f), ImVec2(200.0f, 36.0f), "WAR ROOM (HUB)", pal::LagoonTeal, false, fonts.small, dl)) actions.requestReturnToHub = true;
            } else if (mode == GameMode::Defeat) {
                DrawFontTextCentered(dl, fonts.heading, ImVec2(sw * 0.5f, mp0.y + 36.0f), pal::DangerCrimson, "OUTPOSTS OVERWHELMED");
                dl->AddLine(ImVec2(mp0.x + 32.0f, mp0.y + 64.0f), ImVec2(mp1.x - 32.0f, mp0.y + 64.0f), pal::BronzeDim, 1.0f);
                dl->AddText(fonts.body, 0.0f, ImVec2(mp0.x + 34.0f, mp0.y + 84.0f), pal::IvoryText,
                            "A.E.G.I.S. Purge strikes overwhelmed the colony. Forge obsidian dams early, deploy Geo-Core Tech [1-5], or trigger [6] Colony Overdrive!",
                            nullptr, mW - 68.0f);
                if (DrawOrnateButton("##DefRetry", ImVec2(mp0.x + 28.0f, mp0.y + 182.0f), ImVec2(414.0f, 40.0f), "RETRY SECTOR", pal::MoltenEmber, true, fonts.body, dl)) actions.requestRestartLevel = true;
                if (DrawOrnateButton("##DefMenu",  ImVec2(mp0.x + 28.0f, mp0.y + 230.0f), ImVec2(200.0f, 36.0f), "MAIN MENU", pal::BronzeFrame, false, fonts.small, dl)) actions.requestMainMenu = true;
                if (DrawOrnateButton("##DefHub",   ImVec2(mp0.x + 242.0f, mp0.y + 230.0f), ImVec2(200.0f, 36.0f), "WAR ROOM (HUB)", pal::LagoonTeal, false, fonts.small, dl)) actions.requestReturnToHub = true;
            } else {
                char pTitle[64];
                if (director.IsSandbox()) std::snprintf(pTitle, sizeof(pTitle), "PAUSED  -  CREATIVE SANDBOX");
                else std::snprintf(pTitle, sizeof(pTitle), "PAUSED  -  %s: %s", lv.id.c_str(), lv.name.c_str());
                DrawFontTextCentered(dl, fonts.heading, ImVec2(sw * 0.5f, mp0.y + 34.0f), pal::BronzeBright, pTitle);
                if (DrawOrnateButton("##PRes", ImVec2(mp0.x + 28.0f, mp0.y + 78.0f), ImVec2(200.0f, 40.0f), "RESUME [Esc]", pal::BronzeBright, true, fonts.body, dl)) actions.requestTogglePause = true;
                if (DrawOrnateButton("##PHlp", ImVec2(mp0.x + 242.0f, mp0.y + 78.0f), ImVec2(200.0f, 40.0f), "MANUAL [H]", pal::BronzeFrame, false, fonts.body, dl)) actions.requestToggleHelp = true;
                if (DrawOrnateButton("##PRst", ImVec2(mp0.x + 28.0f, mp0.y + 130.0f), ImVec2(200.0f, 40.0f), "RESTART", pal::BronzeFrame, false, fonts.body, dl)) actions.requestRestartLevel = true;
                if (DrawOrnateButton("##PIns", ImVec2(mp0.x + 242.0f, mp0.y + 130.0f), ImVec2(200.0f, 40.0f), "INSPECTOR [Tab]", pal::LagoonTeal, false, fonts.body, dl)) actions.requestOpenInspector = true;
                if (DrawOrnateButton("##PMen", ImVec2(mp0.x + 28.0f, mp0.y + 186.0f), ImVec2(200.0f, 38.0f), "MAIN MENU", pal::BronzeDim, false, fonts.small, dl)) actions.requestMainMenu = true;
                if (DrawOrnateButton("##PHub", ImVec2(mp0.x + 242.0f, mp0.y + 186.0f), ImVec2(200.0f, 38.0f), "WAR ROOM (HUB)", pal::LagoonTeal, false, fonts.small, dl)) actions.requestReturnToHub = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        return actions;
    }

    // =========================================================================
    // 2. WORLD MARKERS, FLOATING CALLOUTS & CIRCULAR ASTROLABE MINIMAP
    // =========================================================================
    DrawWorldMarkers(director, breath, renderer, camera, config, fonts, simTime, actions);
    if (mode == GameMode::Playing && (!compact || sh >= 340.0f)) {
        DrawLiveMinimap(sw, director, renderer, camera, fonts, simTime, actions);
    }

    const auto& lv  = director.ActiveLevel();
    const auto& obj = director.Objectives();

    // =========================================================================
    // 3. TOP-CENTER SLIM BRONZE CHRONOMETER & DISASTER ARC (ZERO OVERLAP AT 1280x720!)
    // =========================================================================
    const float uW = 330.0f;
    const float uLeftX = sw - 190.0f - uW; // 760 at 1280px (minimap sits at 1100..1276)
    const float leftClearX = compact ? 12.0f : 266.0f;
    const float freeCenterW = std::max(uLeftX - leftClearX - 10.0f, 260.0f);
    const float chronoW = compact ? std::min(sw - 24.0f, 500.0f) : std::min(510.0f, freeCenterW);
    const float chronoH = 38.0f;
    const float chronoCenterX = compact ? (sw * 0.5f) : (leftClearX + freeCenterW * 0.5f);
    ImVec2 chP0(std::max(leftClearX, chronoCenterX - chronoW * 0.5f), 10.0f);
    ImVec2 chP1(chP0.x + chronoW, chP0.y + chronoH);

    ImGui::SetNextWindowPos(chP0, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(chronoW, chronoH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGuiWindowFlags topFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
        | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
    if (ImGui::Begin("##BronzeChronometer", nullptr, topFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        DrawSculptedPanel(dl, chP0, chP1, pal::BronzeFrame, 8.0f, 234);

        char lvLbl[64];
        if (director.IsSandbox()) {
            std::snprintf(lvLbl, sizeof(lvLbl), "SANDBOX: %s", sim::ArchetypeName(lv.archetype));
        } else {
            std::snprintf(lvLbl, sizeof(lvLbl), "%s %s", lv.id.c_str(), lv.name.c_str());
        }
        const float lblMaxX = director.IsSandbox() ? (chP1.x - 142.0f) : (chP0.x + std::min(156.0f, chronoW * 0.34f));
        dl->PushClipRect(ImVec2(chP0.x + 10.0f, chP0.y + 4.0f), ImVec2(lblMaxX, chP1.y - 4.0f), true);
        DrawFontText(dl, fonts.small, ImVec2(chP0.x + 12.0f, chP0.y + 12.0f), pal::BronzeBright, lvLbl);
        dl->PopClipRect();

        if (!director.IsSandbox()) {
            const float barStartX = lblMaxX + 6.0f;
            const float spdStartX = chP1.x - 134.0f;
            const float clockW = 48.0f;
            const float barW = std::max(56.0f, spdStartX - barStartX - clockW - 10.0f);
            const float barH = 12.0f;
            ImVec2 bp(barStartX, chP0.y + 13.0f);
            dl->AddRectFilled(bp, ImVec2(bp.x + barW, bp.y + barH), IM_COL32(22, 26, 36, 235), 6.0f);
            float prog = std::clamp(obj.elapsedSec / std::max(obj.durationSec, 1.0f), 0.0f, 1.0f);
            bool overtimeLink = (obj.elapsedSec >= obj.durationSec && lv.requireTotemLink && !obj.totemLinked);
            dl->AddRectFilled(bp, ImVec2(bp.x + barW * prog, bp.y + barH),
                              overtimeLink ? pal::BronzeBright : IM_COL32(56, 192, 212, 210), 6.0f);
            dl->AddRect(bp, ImVec2(bp.x + barW, bp.y + barH), pal::BronzeDim, 6.0f);

            for (size_t di = 0; di < lv.disasters.size(); ++di) {
                const auto& d = lv.disasters[di];
                float frac = std::clamp(d.timeSec / std::max(obj.durationSec, 1.0f), 0.03f, 0.97f);
                float px = bp.x + barW * frac;
                float py = bp.y + barH * 0.5f;
                ImU32 pinCol = (d.kind == DisasterKind::Tsunami) ? pal::LagoonTeal
                             : ((d.kind == DisasterKind::Wildfire) ? pal::DangerCrimson : pal::MoltenEmber);
                if (d.triggered) pinCol = IM_COL32(118, 124, 136, 175);
                dl->AddTriangleFilled(ImVec2(px, py - 6.0f), ImVec2(px + 4.5f, py + 4.5f), ImVec2(px - 4.5f, py + 4.5f), pinCol);

                ImGui::SetCursorScreenPos(ImVec2(px - 7.0f, py - 8.0f));
                ImGui::PushID(static_cast<int>(di) + 500);
                ImGui::InvisibleButton("##PinTip", ImVec2(14.0f, 16.0f));
                if (ImGui::IsItemHovered()) {
                    float eta = std::max(0.0f, d.timeSec - obj.elapsedSec);
                    if (d.triggered) ImGui::SetTooltip("%s (Triggered)", d.label.c_str());
                    else ImGui::SetTooltip("%s in %.0fs", d.label.c_str(), eta);
                }
                ImGui::PopID();
            }

            char tmBuf[32];
            if (overtimeLink) {
                std::snprintf(tmBuf, sizeof(tmBuf), "LINK!");
            } else {
                std::snprintf(tmBuf, sizeof(tmBuf), "%02d:%02d", static_cast<int>(obj.elapsedSec) / 60, static_cast<int>(obj.elapsedSec) % 60);
            }
            DrawFontText(dl, fonts.small, ImVec2(bp.x + barW + 7.0f, chP0.y + 12.0f),
                         overtimeLink ? pal::BronzeBright : pal::IvoryText, tmBuf);
        }

        // Speed Controls on right of Chronometer (cleanly clear of TopRightUtils!)
        float sx = chP1.x - 134.0f;
        const bool simPaused = timeStep.IsPaused();
        if (DrawOrnateButton("##SpdPause", ImVec2(sx, chP0.y + 7.0f), ImVec2(24.0f, 24.0f), simPaused ? ">" : "||",
                             simPaused ? pal::DangerCrimson : pal::BronzeFrame, simPaused, fonts.small, dl)) {
            actions.requestToggleSimPause = true;
        }
        const float scales[3] = {0.5f, 1.0f, 2.0f};
        const char* sLbl[3]   = {".5x", "1x", "2x"};
        for (int i = 0; i < 3; ++i) {
            bool act = !simPaused && (std::abs(timeStep.TimeScale() - scales[i]) < 0.1f);
            char bid[16];
            std::snprintf(bid, sizeof(bid), "##Spd%d", i);
            if (DrawOrnateButton(bid, ImVec2(sx + 28.0f + static_cast<float>(i) * 34.0f, chP0.y + 7.0f), ImVec2(31.0f, 24.0f),
                                 sLbl[i], act ? pal::LagoonTeal : pal::BronzeDim, false, fonts.small, dl)) {
                actions.requestTimeScale = scales[i];
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // =========================================================================
    // 3b. TOP-RIGHT UTILITY PILLS (left of Astrolabe Minimap, includes Hub!)
    // =========================================================================
    if (!compact) {
        const float uH = 30.0f;
        ImVec2 uP0(uLeftX, 14.0f);
        ImGui::SetNextWindowPos(uP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(uW, uH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##TopRightUtils", nullptr, topFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            float ux = uP0.x;
            if (DrawOrnateButton("##UAI",   ImVec2(ux, uP0.y), ImVec2(50.0f, 28.0f), "[B] AI", viewState.showAiOverlay ? pal::LagoonTeal : pal::BronzeFrame, viewState.showAiOverlay, fonts.small, dl)) actions.requestToggleAiOverlay = true;
            ux += 54.0f;
            if (DrawOrnateButton("##UMap",  ImVec2(ux, uP0.y), ImVec2(40.0f, 28.0f), "Map",   viewState.tacticalMapView ? pal::LagoonTeal : pal::BronzeFrame, false, fonts.small, dl)) actions.requestToggleMapView = true;
            ux += 44.0f;
            if (DrawOrnateButton("##UPOV",  ImVec2(ux, uP0.y), ImVec2(44.0f, 28.0f), "POV", config.scoutPovActive ? pal::LagoonTeal : pal::BronzeFrame, config.scoutPovActive, fonts.small, dl)) actions.requestToggleScoutPov = true;
            ux += 48.0f;
            if (DrawOrnateButton("##UGear", ImVec2(ux, uP0.y), ImVec2(44.0f, 28.0f), "Audio", viewState.showQuickSettings ? pal::BronzeBright : pal::BronzeFrame, false, fonts.small, dl)) actions.requestToggleSettings = true;
            ux += 48.0f;
            if (DrawOrnateButton("##UHelp", ImVec2(ux, uP0.y), ImVec2(40.0f, 28.0f), "Help",  pal::BronzeFrame, false, fonts.small, dl)) actions.requestToggleHelp = true;
            ux += 44.0f;
            if (DrawOrnateButton("##UTab",  ImVec2(ux, uP0.y), ImVec2(38.0f, 28.0f), "Dev",   pal::BronzeDim, false, fonts.small, dl)) actions.requestOpenInspector = true;
            ux += 42.0f;
            if (DrawOrnateButton("##UHub",  ImVec2(ux, uP0.y), ImVec2(46.0f, 28.0f), "Hub",   pal::LagoonTeal, false, fonts.small, dl)) actions.requestReturnToHub = true;
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    if (viewState.showQuickSettings && mode == GameMode::Playing) {
        DrawQuickSettingsPopover(sw, sh, config, fonts, actions);
    }

    // =========================================================================
    // 4. TOP-LEFT VITALITY CREST OR CREATIVE SANDBOX TOYBOX
    // =========================================================================
    if (director.IsSandbox()) {
        ImGui::SetNextWindowPos(ImVec2(14.0f, 16.0f), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.86f);
        ImGuiWindowFlags sFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus;
        if (ImGui::Begin("##SandboxToybox", nullptr, sFlags)) {
            ImGui::TextColored(ImVec4(0.32f, 0.88f, 0.56f, 1.0f), "CREATIVE SANDBOX TOYBOX");
            ImGui::Separator();
            const char* aNames[6] = {"Cove", "Atoll", "Twin", "Canyon", "Shattered", "Citadel"};
            for (int a = 0; a < 6; ++a) {
                bool sel = (static_cast<int>(lv.archetype) == a);
                if (sel) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.86f, 0.44f, 0.14f, 1.0f));
                if (ImGui::SmallButton(aNames[a])) {
                    actions.requestStartSandbox = true;
                    actions.sandboxArchetype = static_cast<sim::IslandArchetype>(a);
                }
                if (sel) ImGui::PopStyleColor();
                if (a % 3 != 2) ImGui::SameLine(0.0f, 4.0f);
            }
            ImGui::TextColored(ImVec4(0.22f, 0.84f, 0.92f, 1.0f), "AI Island Architect:");
            if (ImGui::SmallButton("AI Balanced")) actions.requestAiIslandStyle = 0;
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::SmallButton("AI Volcanic")) actions.requestAiIslandStyle = 1;
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::SmallButton("AI Lagoon")) actions.requestAiIslandStyle = 2;
            if (ImGui::SmallButton("New Seed")) {
                actions.requestSandboxRegen = true;
                actions.sandboxNewSeed = lv.seed + 137ULL;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Reset")) actions.requestSandboxReset = true;
            ImGui::SetNextItemWidth(200.0f);
            ImGui::SliderFloat("Sun", &config.sunElevationDeg, -14.0f, 70.0f, "%.0f deg");
            if (ImGui::SmallButton(config.eruptionRate > 0.1f ? "Stop Erupt" : "Erupt")) actions.requestSandboxEruptToggle = true;
            ImGui::SameLine();
            if (ImGui::SmallButton("Meteor")) actions.requestSandboxMeteorCenter = true;
            ImGui::SameLine();
            if (ImGui::SmallButton("Tsunami")) actions.requestSandboxTsunamiEdge = 3;
            ImGui::SameLine();
            if (ImGui::SmallButton("Fire")) actions.requestSandboxWildfire = true;
        }
        ImGui::End();
    } else {
        const float vW = compact ? 204.0f : 244.0f;
        const float vH = compact ? 106.0f : 124.0f;
        ImVec2 vP0(14.0f, 12.0f);
        ImVec2 vP1(vP0.x + vW, vP0.y + vH);
        ImGui::SetNextWindowPos(vP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(vW, vH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##VitalityCrest", nullptr, topFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawSculptedPanel(dl, vP0, vP1, obj.villageSafe ? pal::BronzeFrame : pal::DangerCrimson, 10.0f, 232);

            // Left Circular Village Vitality Ring
            const float ringR = compact ? 22.0f : 27.0f;
            ImVec2 rc(vP0.x + (compact ? 32.0f : 38.0f), vP0.y + (compact ? 40.0f : 46.0f));
            ImU32 hpCol = obj.villageSafe ? pal::VerdantEmerald : pal::DangerCrimson;
            DrawArcRing(dl, rc, ringR, 4.5f, obj.villageHp * 0.01f, IM_COL32(32, 36, 46, 220), hpCol, WithAlpha(hpCol, 70));
            DrawHutIcon(dl, ImVec2(rc.x, rc.y - 6.0f), 6.5f, hpCol);
            char hpBuf[16];
            std::snprintf(hpBuf, sizeof(hpBuf), "%.0f%%", obj.villageHp);
            DrawFontTextCentered(dl, fonts.small, ImVec2(rc.x, rc.y + 9.0f), pal::IvoryText, hpBuf);

            // Right Icon Rows: Totems + Green Valley + Tribe
            const float rx = rc.x + ringR + 14.0f;
            int awTot = director.Villagers().AwakenedTotemCount();
            int totCnt = director.Villagers().TotalTotemCount();
            char totBuf[32];
            std::snprintf(totBuf, sizeof(totBuf), "Relays  %d / %d", awTot, totCnt);
            DrawDiamondIcon(dl, ImVec2(rx + 6.0f, vP0.y + 22.0f), 5.5f, (totCnt > 0 && awTot >= totCnt) ? pal::LagoonTeal : pal::BronzeBright, true);
            DrawFontText(dl, fonts.small, ImVec2(rx + 18.0f, vP0.y + 14.0f), pal::IvoryText, totBuf);

            char vegBuf[32];
            std::snprintf(vegBuf, sizeof(vegBuf), "Biosphere %.0f%%/%.0f%%", obj.vegetationPct, lv.targetVegPct);
            bool vegMet = obj.vegetationPct >= lv.targetVegPct;
            DrawLeafIcon(dl, ImVec2(rx + 6.0f, vP0.y + 44.0f), 6.0f, vegMet ? pal::VerdantEmerald : pal::MutedStone);
            DrawFontText(dl, fonts.small, ImVec2(rx + 18.0f, vP0.y + 36.0f), vegMet ? pal::VerdantEmerald : pal::IvoryText, vegBuf);

            char trBuf[36];
            std::snprintf(trBuf, sizeof(trBuf), "Colonists %d | Feats %d", director.Villagers().ActiveVillagerCount(), director.EngineeringFeats());
            DrawFontText(dl, fonts.small, ImVec2(rx, vP0.y + 58.0f), pal::MutedStone, trBuf);

            // Bottom concise guidance strip inside Vitality Crest
            const char* brief = !obj.villageSafe ? obj.activeHazard
                              : (!obj.totemLinked ? "Bridge Sand to Relay"
                              : (awTot < totCnt ? "Pathfinders en route..." : "Colony stabilized"));
            dl->AddLine(ImVec2(vP0.x + 12.0f, vP1.y - 26.0f), ImVec2(vP1.x - 12.0f, vP1.y - 26.0f), pal::BronzeDim, 1.0f);
            DrawFontText(dl, fonts.small, ImVec2(vP0.x + 14.0f, vP1.y - 21.0f),
                         obj.villageSafe ? pal::BronzeBright : pal::DangerCrimson, brief);
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // =========================================================================
    // 4b. L01 PROMINENT FIRST-MOMENT ONBOARDING GUIDE BANNER (TOP-CENTER)
    // =========================================================================
    const auto& tut = director.Tutorial();
    const bool onboardingVisible = (lv.id == "L01" && !director.IsSandbox() && tut.guidedActive && !tut.dismissed && tut.guidedStep < 5 && mode == GameMode::Playing);
    if (onboardingVisible) {
        const float tw = std::min(560.0f, sw - (compact ? 24.0f : 540.0f));
        const float th = 84.0f;
        ImVec2 tP0(sw * 0.5f - tw * 0.5f, 54.0f);
        ImVec2 tP1(tP0.x + tw, tP0.y + th);
        ImGui::SetNextWindowPos(tP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(tw, th), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##OnboardingCard", nullptr, topFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            int gs = std::clamp(tut.guidedStep, 0, 4);
            const bool isPausedPrep = (gs < 3);
            ImU32 cardAcc = isPausedPrep ? pal::VerdantEmerald : pal::MoltenEmber;
            DrawSculptedPanel(dl, tP0, tP1, cardAcc, 10.0f, 244);

            char hdr[96];
            if (isPausedPrep) {
                std::snprintf(hdr, sizeof(hdr), "MISSION GUIDE (%d/5)  -  DISASTERS PAUSED WHILE YOU LEARN", gs + 1);
            } else {
                std::snprintf(hdr, sizeof(hdr), "MISSION GUIDE (%d/5)  -  LIVE A.E.G.I.S. STRIKE", gs + 1);
            }
            DrawFontText(dl, fonts.small, ImVec2(tP0.x + 14.0f, tP0.y + 8.0f), cardAcc, hdr);

            // Step pips
            for (int p = 0; p < 5; ++p) {
                ImVec2 pc(tP1.x - 134.0f + static_cast<float>(p) * 12.0f, tP0.y + 15.0f);
                ImU32 pcCol = (p < gs) ? pal::VerdantEmerald : ((p == gs) ? pal::BronzeBright : IM_COL32(76, 84, 100, 180));
                dl->AddCircleFilled(pc, (p == gs) ? 4.2f : 3.0f, pcCol, 12);
            }
            if (DrawOrnateButton("##SkipTut", ImVec2(tP1.x - 68.0f, tP0.y + 6.0f), ImVec2(58.0f, 20.0f),
                                 isPausedPrep ? "Start!" : "Hide", pal::BronzeDim, false, fonts.small, dl)) {
                actions.requestDismissTutorial = true;
            }
            const char* stepTitle[5] = {
                "HOLD [LEFT CLICK] on the golden beach to Scoop Sand into your Geo-Core.",
                "HOLD [RIGHT CLICK] between volcano & village to Pour a protective Sand Wall.",
                "PRESS [3] UPLIFT then Left-Click the volcano path to raise a Basalt Barrier!",
                "VOLCANO ERUPTING! Press [1] PETRIFY + Click Lava (or scoop & pour Ocean Water)!",
                "TSUNAMI INCOMING! Press [4] CRYO-LOCK to freeze the ocean solid!"
            };
            dl->AddText(fonts.body, 0.0f, ImVec2(tP0.x + 14.0f, tP0.y + 30.0f), pal::IvoryText, stepTitle[gs], nullptr, tw - 28.0f);
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // =========================================================================
    // 5. TOP-CENTER DRAMATIC DISASTER SCROLL OR ORACLE WHISPERS (Tsunami takes top urgency!)
    // =========================================================================
    int activeDisasterKind = 0; // 1=Eruption, 2=Tsunami, 3=Wildfire
    float imminentEta = 99.0f;
    int imminentTsunamiEdge = renderer.Fluid().TsunamiEdge();
    const auto* nextD = director.NextUpcomingDisaster();
    const bool imminentTsunami = (nextD && nextD->kind == DisasterKind::Tsunami && (nextD->timeSec - obj.elapsedSec) <= 8.0f);
    if (renderer.Fluid().IsTsunamiActive()) {
        activeDisasterKind = 2;
        imminentTsunamiEdge = renderer.Fluid().TsunamiEdge();
    } else if (imminentTsunami) {
        activeDisasterKind = 2;
        imminentEta = std::max(0.0f, nextD->timeSec - obj.elapsedSec);
        imminentTsunamiEdge = nextD->edge;
    } else if (config.eruptionRate > 0.25f) {
        activeDisasterKind = 1;
    } else if (std::string(obj.activeHazard) == "WILDFIRE!") {
        activeDisasterKind = 3;
    } else if (nextD) {
        imminentEta = std::max(0.0f, nextD->timeSec - obj.elapsedSec);
        if (imminentEta <= 8.0f) {
            if (nextD->kind == DisasterKind::Eruption) activeDisasterKind = 1;
            else if (nextD->kind == DisasterKind::Tsunami) { activeDisasterKind = 2; imminentTsunamiEdge = nextD->edge; }
            else if (nextD->kind == DisasterKind::Wildfire) activeDisasterKind = 3;
        }
    }

    const float baseBannerY = onboardingVisible ? 144.0f : 54.0f;
    float nextBannerY = baseBannerY;
    if (activeDisasterKind > 0 && mode == GameMode::Playing) {
        const float dW = std::min(530.0f, sw - (compact ? 24.0f : 560.0f));
        const float dH = 58.0f;
        const float dTopY = baseBannerY;
        nextBannerY = dTopY + dH + 6.0f;
        ImVec2 dP0(sw * 0.5f - dW * 0.5f, dTopY);
        ImVec2 dP1(dP0.x + dW, dP0.y + dH);
        ImGui::SetNextWindowPos(dP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(dW, dH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##DisasterScroll", nullptr, topFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImU32 dCol = (activeDisasterKind == 2) ? pal::LagoonTeal : ((activeDisasterKind == 3) ? pal::DangerCrimson : pal::MoltenEmber);
            DrawSculptedPanel(dl, dP0, dP1, dCol, 8.0f, 240);

            ImVec2 ic(dP0.x + 24.0f, dP0.y + dH * 0.5f);
            if (activeDisasterKind == 2) DrawWaveIcon(dl, ic, 11.0f, dCol);
            else DrawFlameIcon(dl, ic, 11.0f, dCol);

            char head[64];
            const char* sub = "";
            const char* fBtn = "Focus";
            if (activeDisasterKind == 1) {
                if (config.eruptionRate > 0.25f) std::snprintf(head, sizeof(head), "VOLCANO ERUPTING!  Lava flowing downhill");
                else std::snprintf(head, sizeof(head), "ERUPTION IN %.0fs!  Prepare defenses", imminentEta);
                sub = "STOP IT: Pour Ocean Water [LMB->RMB]  OR  Cast [1] Petrify on lava";
                fBtn = "Focus Volcano";
            } else if (activeDisasterKind == 2) {
                const char* coast = EdgeDirectionName(imminentTsunamiEdge);
                if (renderer.Fluid().IsTsunamiActive()) std::snprintf(head, sizeof(head), "TSUNAMI FROM %s!", coast);
                else std::snprintf(head, sizeof(head), "%s TSUNAMI IN %.0fs!  Watch the coast", coast, imminentEta);
                sub = "STOP IT: Cast [4] Cryo-Lock  OR  Raise [3] Uplift / Sand wall";
                fBtn = "Focus Coast";
            } else {
                std::snprintf(head, sizeof(head), "WILDFIRE SPREADING NEAR OUTPOST!");
                sub = "STOP IT: Cast [2] Rainstorm on flames  OR  Pour Ocean Water";
                fBtn = "Focus Fire";
            }
            DrawFontText(dl, fonts.body, ImVec2(dP0.x + 44.0f, dP0.y + 8.0f), dCol, head);
            DrawFontText(dl, fonts.small, ImVec2(dP0.x + 44.0f, dP0.y + 32.0f), pal::IvoryText, sub);
            if (DrawOrnateButton("##FocusDis", ImVec2(dP1.x - 118.0f, dP0.y + 7.0f), ImVec2(108.0f, 22.0f), fBtn, dCol, false, fonts.small, dl)) {
                actions.requestFocusKind = activeDisasterKind;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    } else if (!director.Whispers().empty() && mode == GameMode::Playing) {
        const auto& w = director.Whispers().back();
        float frac = std::clamp(w.age / std::max(w.lifetime, 0.1f), 0.0f, 1.0f);
        float alpha = (frac < 0.12f) ? (frac / 0.12f) : (frac > 0.78f ? (1.0f - (frac - 0.78f) / 0.22f) : 1.0f);
        int a255 = static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 235.0f);
        if (a255 > 10) {
            ImDrawList* dl = ImGui::GetBackgroundDrawList();
            ImVec2 tsz = CalcFontSize(fonts.small, w.text.c_str());
            float pw = std::min(tsz.x + 36.0f, sw - 40.0f);
            ImVec2 wp0(sw * 0.5f - pw * 0.5f, baseBannerY + 2.0f);
            ImVec2 wp1(wp0.x + pw, wp0.y + 28.0f);
            nextBannerY = wp1.y + 6.0f;
            ImU32 wCol = (w.kind == 1) ? pal::MoltenEmber : ((w.kind == 2) ? pal::LagoonTeal : ((w.kind == 3) ? pal::VerdantEmerald : pal::BronzeBright));
            DrawSculptedPanel(dl, wp0, wp1, WithAlpha(wCol, a255), 6.0f, (a255 * 210) / 255);
            DrawFontTextCentered(dl, fonts.small, ImVec2(sw * 0.5f, wp0.y + 14.0f), WithAlpha(pal::IvoryText, a255), w.text.c_str());
        }
    }

    // Subtle Simulation Paused banner stacked cleanly below Onboarding / DisasterScroll / Whispers
    if (timeStep.IsPaused() && mode == GameMode::Playing) {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const float pw = 310.0f;
        const float pauseY = nextBannerY;
        ImVec2 pp0(sw * 0.5f - pw * 0.5f, pauseY);
        ImVec2 pp1(pp0.x + pw, pp0.y + 26.0f);
        DrawSculptedPanel(bg, pp0, pp1, pal::BronzeBright, 6.0f, 232);
        DrawFontTextCentered(bg, fonts.small, ImVec2(sw * 0.5f, pp0.y + 13.0f), pal::BronzeBright, "SIMULATION PAUSED  -  Press [Space] to Resume");
    }

    // Armed Power Prompt
    if (viewState.armedPowerSlot >= 0 && mode == GameMode::Playing) {
        const char* armNames[5] = {"[1] PETRIFY (Freeze Lava)", "[2] RAINSTORM (Stop Fire)", "[3] UPLIFT (Raise Wall)", "[4] CRYO-LOCK (Freeze Sea)", "[5] METEOR (Blast Rock)"};
        char armTxt[128];
        std::snprintf(armTxt, sizeof(armTxt), "ARMED: %s  -  Left-Click Island to Cast  |  Right-Click Cancel",
                      armNames[std::clamp(viewState.armedPowerSlot, 0, 4)]);
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        ImVec2 asz = CalcFontSize(fonts.small, armTxt);
        float aw = asz.x + 30.0f;
        ImVec2 ap0(sw * 0.5f - aw * 0.5f, sh - (compact ? 114.0f : 136.0f));
        DrawSculptedPanel(dl, ap0, ImVec2(ap0.x + aw, ap0.y + 26.0f), pal::LagoonTeal, 6.0f, 232);
        DrawFontTextCentered(dl, fonts.small, ImVec2(sw * 0.5f, ap0.y + 13.0f), pal::LagoonTeal, armTxt);
    }

    // =========================================================================
    // 6. BOTTOM-CENTER SCULPTED OBSIDIAN & GOLD DIVINE ALTAR DOCK
    // =========================================================================
    {
        const auto& bs = breath.State();
        const float dockW = compact ? std::min(sw - 20.0f, 610.0f) : 760.0f;
        const float dockH = compact ? 90.0f : 104.0f;
        ImVec2 dkP0(sw * 0.5f - dockW * 0.5f, sh - 10.0f - dockH);
        ImVec2 dkP1(dkP0.x + dockW, dkP0.y + dockH);

        ImGui::SetNextWindowPos(dkP0, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(dockW, dockH), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##DivineAltarDock", nullptr, topFlags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            DrawSculptedPanel(dl, dkP0, dkP1, pal::BronzeFrame, 12.0f, 236);

            // 6A. Left: Animated Liquid-Fill Radial Breath Vessel
            const float orbR = compact ? 28.0f : 34.0f;
            ImVec2 orbC(dkP0.x + orbR + 16.0f, dkP0.y + dockH * 0.5f - 2.0f);
            ImU32 elemCol = pal::LagoonTeal;
            if (bs.carried == BreathMaterial::Sand)       elemCol = IM_COL32(246, 192, 74, 255);
            else if (bs.carried == BreathMaterial::Water) elemCol = IM_COL32(52, 198, 255, 255);
            else if (bs.carried == BreathMaterial::Lava)  elemCol = pal::MoltenEmber;
            else if (bs.carried == BreathMaterial::Soil)  elemCol = pal::VerdantEmerald;

            dl->AddCircleFilled(orbC, orbR, IM_COL32(14, 16, 22, 245), 32);
            if (bs.fill > 0.01f) {
                float fillR = (orbR - 4.0f) * std::sqrt(std::clamp(bs.fill, 0.0f, 1.0f));
                float wave = std::sin(simTime * 4.5f) * 1.4f;
                dl->AddCircleFilled(ImVec2(orbC.x, orbC.y + wave * 0.4f), fillR, WithAlpha(elemCol, 195), 28);
            }
            if (bs.activeMode > 0) {
                for (int m = 0; m < 4; ++m) {
                    float a = simTime * (bs.activeMode == 1 ? 5.0f : -5.0f) + static_cast<float>(m) * (kPi * 0.5f);
                    dl->AddCircleFilled(ImVec2(orbC.x + std::cos(a) * (orbR - 5.0f), orbC.y + std::sin(a) * (orbR - 5.0f)), 2.5f, elemCol);
                }
            }
            dl->AddCircle(orbC, orbR, elemCol, 32, 2.2f);
            char pctBuf[16];
            std::snprintf(pctBuf, sizeof(pctBuf), "%.0f%%", bs.fill * 100.0f);
            DrawFontTextCentered(dl, fonts.body, orbC, pal::IvoryText, pctBuf);

            // Brush radius - / + rim pills
            if (DrawOrnateButton("##BrMinus", ImVec2(orbC.x - orbR + 2.0f, dkP1.y - 20.0f), ImVec2(18.0f, 16.0f), "-", pal::BronzeDim, false, fonts.small, dl)) {
                actions.requestBrushRadiusDelta = -2.0f;
            }
            if (DrawOrnateButton("##BrPlus", ImVec2(orbC.x + orbR - 20.0f, dkP1.y - 20.0f), ImVec2(18.0f, 16.0f), "+", pal::BronzeDim, false, fonts.small, dl)) {
                actions.requestBrushRadiusDelta = 2.0f;
            }

            // 6B. Top Strip: Element Lock Pills + [Shift] Wheel
            const float midX = orbC.x + orbR + 16.0f;
            const char* fNames[5] = {"Auto[Z]", "Sand[X]", "Water[C]", "Lava[V]", "Soil[G]"};
            const ImU32 fCols[5]  = {pal::BronzeBright, IM_COL32(246, 192, 74, 255), IM_COL32(52, 198, 255, 255), pal::MoltenEmber, pal::VerdantEmerald};
            float fx = midX;
            const float fW = compact ? 58.0f : 68.0f;
            for (int f = 0; f < 5; ++f) {
                bool act = (static_cast<int>(bs.pickupFilter) == f);
                char fid[16];
                std::snprintf(fid, sizeof(fid), "##Elem%d", f);
                if (DrawOrnateButton(fid, ImVec2(fx, dkP0.y + 8.0f), ImVec2(fW, 22.0f), fNames[f], fCols[f], act, fonts.small, dl)) {
                    actions.requestElementFilter = f;
                }
                fx += fW + 4.0f;
            }
            if (!compact) {
                if (DrawOrnateButton("##OpenWheel", ImVec2(fx + 6.0f, dkP0.y + 8.0f), ImVec2(92.0f, 22.0f), "[Shift] Wheel",
                                     viewState.radialOpen ? pal::LagoonTeal : pal::BronzeFrame, false, fonts.small, dl)) {
                    actions.requestToggleRadial = true;
                }
            }

            // 6C. Center Row: 5 Carved Power Medallions (with Resonance Recharge when empty!)
            const char* pNames[5] = {"Petrify", "Rain", "Uplift", "Cryo", "Meteor"};
            const char* pVerbs[5] = {"Freeze", "Quench", "Seawall", "Freeze Sea", "Blast"};
            const ImU32 pCols[5] = {
                IM_COL32(115, 185, 255, 255),
                pal::VerdantEmerald,
                IM_COL32(255, 195, 70, 255),
                pal::LagoonTeal,
                pal::MoltenEmber
            };
            char cryoTip[128];
            std::snprintf(cryoTip, sizeof(cryoTip),
                "[4] Cryo-Lock: Instant cast - cancels tsunamis, relieves coastal floods & freezes the sea solid for %.0fs!",
                director.JellifyDurationSec());
            const char* pTips[5] = {
                "[1] Petrify: Click then click over molten lava to freeze it into Obsidian!",
                "[2] Rainstorm: Click then click over fire to quench wildfires & bloom greenery!",
                "[3] Uplift: Click then click on coast/valley to raise a permanent basalt seawall!",
                cryoTip,
                "[5] Meteor: Click then click to shatter obsidian dams & carve craters!"
            };
            const float dev = director.Devotion();
            const float mw = compact ? 76.0f : 104.0f;
            const float mh = compact ? 42.0f : 48.0f;
            const float mGap = compact ? 4.0f : 6.0f;
            float mx = midX;
            const float my = dkP0.y + (compact ? 36.0f : 38.0f);

            for (int s = 0; s < 5; ++s) {
                int ch = director.PowerCharges(s);
                bool canChannel = (ch <= 0 && !director.IsSandbox() && dev >= 50.0f);
                bool isArmed = (viewState.armedPowerSlot == s);
                bool cryoRunning = (s == 3 && config.stillWaterTimer > 0.1f);
                ImVec2 mp(mx, my);
                ImVec2 mp1(mx + mw, my + mh);

                ImGui::PushID(s + 200);
                ImGui::SetCursorScreenPos(mp);
                ImGui::BeginDisabled(ch <= 0 && !canChannel);
                if (ImGui::InvisibleButton("##Med", ImVec2(mw, mh))) {
                    if (ch > 0) actions.requestPowerSlot = s;
                    else if (canChannel) actions.requestChannelPowerSlot = s;
                }
                bool hov = ImGui::IsItemHovered();
                ImU32 ic = (ch > 0 || canChannel || cryoRunning) ? pCols[s] : IM_COL32(90, 95, 106, 145);
                ImU32 brd = cryoRunning ? pal::LagoonTeal : (isArmed ? pal::BronzeBright : (canChannel ? pal::BronzeBright : (hov ? ic : pal::BronzeDim)));
                DrawSculptedPanel(dl, mp, mp1, brd, 6.0f, (ch > 0 || canChannel || cryoRunning) ? (hov ? 248 : 228) : 165);
                DrawPowerVectorIcon(dl, ImVec2(mp.x + (compact ? 14.0f : 18.0f), mp.y + mh * 0.5f), compact ? 8.5f : 10.5f, s, ic);

                char hdr[24];
                if (director.IsSandbox()) std::snprintf(hdr, sizeof(hdr), "[%d] %s", s + 1, pNames[s]);
                else if (ch > 0)          std::snprintf(hdr, sizeof(hdr), "[%d]%s x%d", s + 1, pNames[s], ch);
                else                      std::snprintf(hdr, sizeof(hdr), "[%d]%s", s + 1, pNames[s]);
                DrawFontText(dl, fonts.small, ImVec2(mp.x + (compact ? 26.0f : 34.0f), mp.y + 6.0f),
                             (ch > 0 || canChannel || cryoRunning) ? pal::IvoryText : pal::MutedStone, hdr);

                char subBuf[24];
                const char* subTxt = pVerbs[s];
                if (cryoRunning) {
                    std::snprintf(subBuf, sizeof(subBuf), "FROZEN %.0fs", config.stillWaterTimer);
                    subTxt = subBuf;
                } else if (isArmed) {
                    subTxt = "CLICK MAP";
                } else if (canChannel) {
                    subTxt = "Route 50";
                }
                DrawFontText(dl, fonts.small, ImVec2(mp.x + (compact ? 26.0f : 34.0f), mp.y + (compact ? 22.0f : 25.0f)),
                             cryoRunning ? pal::LagoonTeal : (canChannel ? pal::BronzeBright : ic), subTxt, false);
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    if (canChannel) ImGui::SetTooltip("Out of charges! Click to route 50 Resonance into +1 %s charge.", pNames[s]);
                    else ImGui::SetTooltip("%s", pTips[s]);
                }
                ImGui::PopID();
                mx += mw + mGap;
            }

            // 6D. Right: Resonance Energy Dial & [6] Colony Overdrive
            const float dialR = compact ? 25.0f : 30.0f;
            ImVec2 dc(dkP1.x - dialR - 14.0f, dkP0.y + dockH * 0.5f - 2.0f);
            bool zealReady = (dev >= 40.0f);
            bool zealActive = (director.ShamanZealTimer() > 0.1f);
            ImGui::SetCursorScreenPos(ImVec2(dc.x - dialR, dc.y - dialR));
            ImGui::BeginDisabled(!zealReady);
            if (ImGui::InvisibleButton("##OverdriveDial", ImVec2(dialR * 2.0f, dialR * 2.0f))) {
                actions.requestTriggerZealBlessing = true;
            }
            bool dHov = ImGui::IsItemHovered();
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("Resonance Energy (%.0f%%)\nCosts 40%% to trigger [6] Colony Overdrive:\n+22%% Outpost HP & +55%% Pathfinder Speed for 12s!", dev);
            }

            ImU32 dCol = zealActive ? pal::VerdantEmerald : (zealReady ? pal::BronzeBright : pal::BronzeDim);
            dl->AddCircleFilled(dc, dialR, IM_COL32(16, 18, 24, 240), 28);
            DrawArcRing(dl, dc, dialR, 4.0f, dev * 0.01f, IM_COL32(34, 36, 44, 220),
                        zealReady ? pal::BronzeBright : IM_COL32(165, 132, 70, 200),
                        (zealReady && dHov) ? WithAlpha(pal::BronzeBright, 90) : 0);
            DrawSunDialIcon(dl, ImVec2(dc.x, dc.y - 7.0f), 8.0f, dCol);
            char zBuf[20];
            if (zealActive) std::snprintf(zBuf, sizeof(zBuf), "%.0fs", director.ShamanZealTimer());
            else if (zealReady) std::snprintf(zBuf, sizeof(zBuf), "SURGE[6]");
            else std::snprintf(zBuf, sizeof(zBuf), "%.0f%%", dev);
            DrawFontTextCentered(dl, fonts.small, ImVec2(dc.x, dc.y + 10.0f), dCol, zBuf);
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // =========================================================================
    // 6E. FAST-FLICK 8-WEDGE RADIAL SPIRIT WHEEL [Left Shift]
    // =========================================================================
    if (viewState.radialOpen && mode == GameMode::Playing) {
        DrawRadialWheel(sw, sh, director, breath, viewState, fonts, simTime, actions);
    }

    // =========================================================================
    // 6F. [B] LIVE UTILITY-AI TRIBE OVERLAY & ISLAND FITNESS CARD
    // =========================================================================
    if (viewState.showAiOverlay && mode == GameMode::Playing) {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const glm::mat4 stdVP = camera.GetStandardProj() * camera.GetView();
        int fleeCnt = 0, repairCnt = 0, ritualCnt = 0, gatherCnt = 0;
        int drawnBadges = 0;
        for (const auto& a : director.Villagers().Agents()) {
            if (a.role != AgentRole::Settler && a.role != AgentRole::Shaman) continue;
            if (a.aiAction == UtilityAction::FleeDanger) ++fleeCnt;
            else if (a.aiAction == UtilityAction::RepairVillage) ++repairCnt;
            else if (a.aiAction == UtilityAction::TotemRitual) ++ritualCnt;
            else ++gatherCnt;

            if (drawnBadges < 12 && (a.role == AgentRole::Shaman || drawnBadges % 2 == 0)) {
                glm::vec4 clip = stdVP * glm::vec4(a.pos + glm::vec3(0.0f, 4.2f, 0.0f), 1.0f);
                if (clip.w > 0.1f) {
                    glm::vec3 ndc = glm::vec3(clip) / clip.w;
                    if (ndc.x >= -0.95f && ndc.x <= 0.95f && ndc.y >= -0.95f && ndc.y <= 0.95f && ndc.z >= -1.0f && ndc.z <= 1.0f) {
                        ImVec2 scr((ndc.x * 0.5f + 0.5f) * sw, (1.0f - (ndc.y * 0.5f + 0.5f)) * sh);
                        char bTxt[32];
                        std::snprintf(bTxt, sizeof(bTxt), "%s %.2f", UtilityActionName(a.aiAction), a.aiScore);
                        ImU32 bCol = (a.aiAction == UtilityAction::FleeDanger) ? pal::DangerCrimson
                                   : ((a.aiAction == UtilityAction::TotemRitual) ? pal::LagoonTeal
                                   : ((a.aiAction == UtilityAction::RepairVillage) ? pal::VerdantEmerald : pal::BronzeBright));
                        DrawFontTextCentered(bg, fonts.small, scr, bCol, bTxt);
                        ++drawnBadges;
                    }
                }
            }
        }

        const float aw = 264.0f, ah = 104.0f;
        const float aiTopY = director.IsSandbox() ? 266.0f : (onboardingVisible ? 246.0f : 146.0f);
        ImVec2 ap0(14.0f, aiTopY), ap1(14.0f + aw, ap0.y + ah);
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        DrawSculptedPanel(dl, ap0, ap1, pal::LagoonTeal, 8.0f, 228);
        DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 8.0f), pal::LagoonTeal, "AI VISION: COLONY UTILITY AI");
        char uBuf[96];
        std::snprintf(uBuf, sizeof(uBuf), "Flee:%d  Repair:%d  Relay:%d  Gather:%d", fleeCnt, repairCnt, ritualCnt, gatherCnt);
        DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 30.0f), pal::IvoryText, uBuf);
        if (viewState.aiIslandFitnessScore > 0) {
            std::snprintf(uBuf, sizeof(uBuf), "AI Island: %s (%d/100)", viewState.aiIslandStyleName.c_str(), viewState.aiIslandFitnessScore);
            DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 52.0f), pal::BronzeBright, uBuf);
        } else {
            DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 52.0f), pal::MutedStone, "Live Utility scores above colonists");
        }
        DrawFontText(dl, fonts.small, ImVec2(ap0.x + 12.0f, ap0.y + 74.0f), pal::VerdantEmerald, "Colonists repair outposts ONLY when safe!");
    }

    // =========================================================================
    // 6G. CLASH-OF-CLANS STYLE SPOTLIGHT POP-UP: KAI, THE ISLAND SPIRIT
    // =========================================================================
    if (!compact && mode == GameMode::Playing && !viewState.zenPhotoMode) {
        if (director.KaiMessageRevision() != kaiLastSeenRev_) {
            kaiLastSeenRev_ = director.KaiMessageRevision();
            if (!kaiTipsMuted_) {
                kaiPopupOpen_ = true;
                kaiPopupAge_ = 0.0f;
                kaiHasUnread_ = false;
            } else {
                kaiHasUnread_ = true;
            }
        }
        kaiPopupAge_ += static_cast<float>(timeStep.LastRawDt());
        if (kaiPopupOpen_ && kaiPopupAge_ > 9.0f) {
            kaiPopupOpen_ = false;
        }

        const float t = static_cast<float>(simTime);
        ImU32 kCol = (director.KaiMood() == 2) ? pal::DangerCrimson
                   : ((director.KaiMood() == 3) ? pal::BronzeBright : pal::VerdantEmerald);

        // Compact circular avatar badge on Bottom-Left (always available to re-open)
        {
            ImVec2 bp0(16.0f, sh - 78.0f);
            ImGui::SetNextWindowPos(bp0, ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(64.0f, 64.0f), ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::SetNextWindowBgAlpha(0.0f);
            if (ImGui::Begin("##KaiBadge", nullptr, topFlags)) {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 c(bp0.x + 32.0f, bp0.y + 32.0f);
                ImGui::SetCursorScreenPos(bp0);
                if (ImGui::InvisibleButton("##KaiBadgeBtn", ImVec2(64.0f, 64.0f))) {
                    kaiPopupOpen_ = !kaiPopupOpen_;
                    kaiPopupAge_ = 0.0f;
                    kaiTipsMuted_ = false;
                    kaiHasUnread_ = false;
                }
                bool hov = ImGui::IsItemHovered();
                dl->AddCircleFilled(c, 27.0f, IM_COL32(14, 24, 20, 242), 28);
                dl->AddCircle(c, 27.0f, hov ? pal::BronzeBright : kCol, 28, hov ? 2.4f : 1.8f);
                dl->AddCircleFilled(c, 14.0f, IM_COL32(72, 224, 152, 235), 24);
                dl->AddTriangleFilled(ImVec2(c.x, c.y - 22.0f), ImVec2(c.x + 6.0f, c.y - 11.0f), ImVec2(c.x - 6.0f, c.y - 11.0f), IM_COL32(142, 248, 120, 245));
                dl->AddCircleFilled(ImVec2(c.x - 4.0f, c.y - 1.0f), 2.3f, IM_COL32(12, 22, 16, 255));
                dl->AddCircleFilled(ImVec2(c.x + 4.0f, c.y - 1.0f), 2.3f, IM_COL32(12, 22, 16, 255));
                DrawFontTextCentered(dl, fonts.small, ImVec2(c.x, bp0.y + 56.0f), pal::IvoryText, "KAI");
                if (!kaiPopupOpen_ && kaiHasUnread_) {
                    dl->AddCircleFilled(ImVec2(c.x + 19.0f, c.y - 19.0f), 5.5f, pal::BronzeBright);
                }
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
        }

        // Sleek Compact KAI Toast anchored cleanly at Bottom-Left (lifts above Armed Prompt at narrow widths!)
        if (kaiPopupOpen_ && viewState.armedPowerSlot < 0) {
            float slide = std::min(1.0f, kaiPopupAge_ / 0.24f);
            float ease = 1.0f - (1.0f - slide) * (1.0f - slide);
            float xOff = (1.0f - ease) * -26.0f;

            const float kw = std::min(392.0f, sw * 0.34f), kh = 96.0f;
            ImVec2 kp0(16.0f + xOff, sh - 242.0f);
            ImVec2 kp1(kp0.x + kw, kp0.y + kh);
            ImGui::SetNextWindowPos(kp0, ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(kw, kh), ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::SetNextWindowBgAlpha(0.0f);
            if (ImGui::Begin("##KaiSpotlight", nullptr, topFlags)) {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                DrawSculptedPanel(dl, kp0, kp1, kCol, 10.0f, 238);

                float bob = std::sin(t * 3.2f) * 2.5f;
                ImVec2 kc(kp0.x + 34.0f, kp0.y + kh * 0.5f + bob);
                dl->AddCircleFilled(kc, 24.0f, IM_COL32(14, 26, 22, 245), 24);
                dl->AddCircle(kc, 24.0f, kCol, 24, 2.2f);
                dl->AddTriangleFilled(ImVec2(kc.x, kc.y - 26.0f), ImVec2(kc.x + 7.0f, kc.y - 12.0f), ImVec2(kc.x - 7.0f, kc.y - 12.0f), IM_COL32(138, 248, 118, 248));
                dl->AddCircleFilled(kc, 15.0f, IM_COL32(68, 226, 152, 242), 20);
                dl->AddCircleFilled(ImVec2(kc.x - 5.0f, kc.y - 1.0f), 2.5f, IM_COL32(12, 22, 16, 255));
                dl->AddCircleFilled(ImVec2(kc.x + 5.0f, kc.y - 1.0f), 2.5f, IM_COL32(12, 22, 16, 255));

                DrawFontText(dl, fonts.small, ImVec2(kp0.x + 68.0f, kp0.y + 8.0f), kCol, "KAI-0  -  ROGUE GEO-CORE");
                if (fonts.small) ImGui::PushFont(fonts.small);
                dl->AddText(fonts.small, 0.0f, ImVec2(kp0.x + 68.0f, kp0.y + 28.0f), pal::IvoryText,
                            director.KaiMessage().c_str(), nullptr, kw - 154.0f);
                if (fonts.small) ImGui::PopFont();

                if (DrawOrnateButton("##KaiGotIt", ImVec2(kp1.x - 78.0f, kp1.y - 34.0f), ImVec2(68.0f, 24.0f), "OK", pal::VerdantEmerald, true, fonts.small, dl)) {
                    kaiPopupOpen_ = false;
                    kaiHasUnread_ = false;
                }
                if (DrawOrnateButton("##KaiMute", ImVec2(kp1.x - 78.0f, kp0.y + 10.0f), ImVec2(68.0f, 22.0f), "Mute", pal::BronzeDim, false, fonts.small, dl)) {
                    kaiTipsMuted_ = true;
                    kaiPopupOpen_ = false;
                    kaiHasUnread_ = false;
                }
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
        }
    }

    return actions;
}

} // namespace primordia::game
