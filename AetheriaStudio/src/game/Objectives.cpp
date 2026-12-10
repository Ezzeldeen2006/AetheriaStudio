#include "game/Objectives.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <queue>

namespace primordia::game {

bool HasSafeWalkablePath64(
    const uint32_t walkMaskBits[128],
    const glm::vec2& startXZ,
    const glm::vec2& goalXZ,
    float worldSize,
    std::vector<glm::vec2>* outPathXZ) noexcept {
    if (outPathXZ) outPathXZ->clear();
    if (worldSize <= 1.0f) return false;

    auto isWalkableRaw = [&](int x, int y) -> bool {
        if (x < 0 || x >= 64 || y < 0 || y >= 64) return false;
        uint32_t bit = static_cast<uint32_t>(y * 64 + x);
        return ((walkMaskBits[bit >> 5u] >> (bit & 31u)) & 1u) != 0u;
    };
    auto isWalkable = [&](int x, int y) -> bool {
        if (isWalkableRaw(x, y)) return true;
        // 1-cell micro-bump tolerance so villagers never snag on tiny terrain ripples
        return (isWalkableRaw(x - 1, y) && isWalkableRaw(x + 1, y)) ||
               (isWalkableRaw(x, y - 1) && isWalkableRaw(x, y + 1));
    };

    auto toGrid = [&](const glm::vec2& xz) -> glm::ivec2 {
        float u = (xz.x + worldSize * 0.5f) / worldSize;
        float v = (xz.y + worldSize * 0.5f) / worldSize;
        int gx = std::clamp(static_cast<int>(std::floor(u * 64.0f)), 0, 63);
        int gy = std::clamp(static_cast<int>(std::floor(v * 64.0f)), 0, 63);
        return glm::ivec2(gx, gy);
    };

    auto toWorld = [&](int gx, int gy) -> glm::vec2 {
        float u = (static_cast<float>(gx) + 0.5f) / 64.0f;
        float v = (static_cast<float>(gy) + 0.5f) / 64.0f;
        return glm::vec2(-worldSize * 0.5f + u * worldSize, -worldSize * 0.5f + v * worldSize);
    };

    glm::ivec2 s = toGrid(startXZ);
    glm::ivec2 g = toGrid(goalXZ);

    // Allow snapping start/goal within 2 cells in case a building plinth overlaps exact center
    auto snapWalkable = [&](glm::ivec2& c) -> bool {
        if (isWalkable(c.x, c.y)) return true;
        for (int r = 1; r <= 2; ++r) {
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if (isWalkable(c.x + dx, c.y + dy)) {
                        c.x += dx;
                        c.y += dy;
                        return true;
                    }
                }
            }
        }
        return false;
    };

    if (!snapWalkable(s) || !snapWalkable(g)) {
        return false;
    }

    std::array<uint8_t, 64 * 64> visited{};
    std::array<int16_t, 64 * 64> parent{};
    parent.fill(-1);

    std::queue<glm::ivec2> q;
    q.push(s);
    const int startIdx = s.y * 64 + s.x;
    visited[static_cast<size_t>(startIdx)] = 1;

    static constexpr int kDx[8] = {-1, 1, 0, 0, -1, 1, -1, 1};
    static constexpr int kDy[8] = {0, 0, -1, 1, -1, -1, 1, 1};

    while (!q.empty()) {
        glm::ivec2 cur = q.front();
        q.pop();
        if (std::abs(cur.x - g.x) <= 1 && std::abs(cur.y - g.y) <= 1) {
            if (outPathXZ) {
                std::vector<glm::vec2> rev;
                rev.push_back(goalXZ);
                int idx = cur.y * 64 + cur.x;
                int guard = 0;
                while (idx >= 0 && guard++ < 512) {
                    rev.push_back(toWorld(idx % 64, idx / 64));
                    if (idx == startIdx) break;
                    idx = parent[static_cast<size_t>(idx)];
                }
                rev.push_back(startXZ);
                std::reverse(rev.begin(), rev.end());
                *outPathXZ = std::move(rev);
            }
            return true;
        }
        const int curIdx = cur.y * 64 + cur.x;
        for (int k = 0; k < 8; ++k) {
            int nx = cur.x + kDx[k];
            int ny = cur.y + kDy[k];
            if (nx < 0 || nx >= 64 || ny < 0 || ny >= 64) continue;
            size_t idx = static_cast<size_t>(ny * 64 + nx);
            if (visited[idx] || !isWalkable(nx, ny)) continue;
            visited[idx] = 1;
            parent[idx] = static_cast<int16_t>(curIdx);
            q.push(glm::ivec2(nx, ny));
        }
    }
    return false;
}

bool FindClosestBlockedGap64(
    const uint32_t walkMaskBits[128],
    const glm::vec2& startXZ,
    const glm::vec2& goalXZ,
    float worldSize,
    glm::vec2& outGapXZ) noexcept {
    if (worldSize <= 1.0f) return false;
    auto isWalkableRaw = [&](int x, int y) -> bool {
        if (x < 0 || x >= 64 || y < 0 || y >= 64) return false;
        uint32_t bit = static_cast<uint32_t>(y * 64 + x);
        return ((walkMaskBits[bit >> 5u] >> (bit & 31u)) & 1u) != 0u;
    };
    auto isWalkable = [&](int x, int y) -> bool {
        if (isWalkableRaw(x, y)) return true;
        return (isWalkableRaw(x - 1, y) && isWalkableRaw(x + 1, y)) ||
               (isWalkableRaw(x, y - 1) && isWalkableRaw(x, y + 1));
    };
    auto toGrid = [&](const glm::vec2& xz) -> glm::ivec2 {
        float u = (xz.x + worldSize * 0.5f) / worldSize;
        float v = (xz.y + worldSize * 0.5f) / worldSize;
        return glm::ivec2(
            std::clamp(static_cast<int>(std::floor(u * 64.0f)), 0, 63),
            std::clamp(static_cast<int>(std::floor(v * 64.0f)), 0, 63));
    };
    auto toWorld = [&](int gx, int gy) -> glm::vec2 {
        float u = (static_cast<float>(gx) + 0.5f) / 64.0f;
        float v = (static_cast<float>(gy) + 0.5f) / 64.0f;
        return glm::vec2(-worldSize * 0.5f + u * worldSize, -worldSize * 0.5f + v * worldSize);
    };

    glm::ivec2 s = toGrid(startXZ);
    glm::ivec2 g = toGrid(goalXZ);
    // Match HasSafeWalkablePath64: snap start within radius 2 so building plinths don't misplace BRIDGE HERE!
    if (!isWalkable(s.x, s.y)) {
        bool snapped = false;
        for (int r = 1; r <= 2 && !snapped; ++r) {
            for (int dy = -r; dy <= r && !snapped; ++dy) {
                for (int dx = -r; dx <= r && !snapped; ++dx) {
                    if (isWalkable(s.x + dx, s.y + dy)) {
                        s.x += dx;
                        s.y += dy;
                        snapped = true;
                    }
                }
            }
        }
    }

    std::array<uint8_t, 64 * 64> visited{};
    std::queue<glm::ivec2> q;
    q.push(s);
    visited[static_cast<size_t>(s.y * 64 + s.x)] = 1;

    static constexpr int kDx[8] = {-1, 1, 0, 0, -1, 1, -1, 1};
    static constexpr int kDy[8] = {0, 0, -1, 1, -1, -1, 1, 1};
    float bestDist = 1e9f;
    bool found = false;

    while (!q.empty()) {
        glm::ivec2 cur = q.front();
        q.pop();
        for (int k = 0; k < 8; ++k) {
            int nx = cur.x + kDx[k];
            int ny = cur.y + kDy[k];
            if (nx < 0 || nx >= 64 || ny < 0 || ny >= 64) continue;
            size_t idx = static_cast<size_t>(ny * 64 + nx);
            if (isWalkable(nx, ny)) {
                if (!visited[idx]) {
                    visited[idx] = 1;
                    q.push(glm::ivec2(nx, ny));
                }
            } else {
                float d = glm::length(glm::vec2(static_cast<float>(nx - g.x), static_cast<float>(ny - g.y)));
                if (d < bestDist) {
                    bestDist = d;
                    outGapXZ = toWorld(nx, ny);
                    found = true;
                }
            }
        }
    }
    return found;
}

} // namespace primordia::game
