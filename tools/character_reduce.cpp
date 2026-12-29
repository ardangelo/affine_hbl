// Host-only character sheet reducer. Read 64 indexed tiles per logical pose,
// then one bit per pixel (low bit first) marking protected contacts.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
constexpr int walkRows = 72;
constexpr int beats = 13;
constexpr int sprintRows = 76;
constexpr int weaponPoses = walkRows * beats + sprintRows + 117;
constexpr int actorPoses = 4 * (weaponPoses + 246 + 83);

using Tile = std::array<unsigned char, 64>;
using Mask = std::uint64_t;
constexpr Mask locked = ~Mask(0);

struct Key {
    Tile tile;
    int representative;
    int uses = 0;
    Mask protect = 0;
};

struct Pose {
    std::array<int, 64> ids;
    std::array<Mask, 64> protect;
};

Pose poses[2 * actorPoses];
std::vector<Key> keys;
std::map<Tile, int> lookup;

bool readPoses() {
    for (auto& pose : poses) {
        for (auto& id : pose.ids) {
            Tile tile;
            if (std::fread(tile.data(), 1, tile.size(), stdin) != tile.size()) return false;
            auto [it, inserted] = lookup.emplace(tile, keys.size());
            id = it->second;
            if (inserted) keys.push_back({tile, id});
            ++keys[id].uses;
        }
    }
    for (auto& pose : poses) {
        for (int i = 0; i < 64; ++i) {
            unsigned char rows[8];
            if (std::fread(rows, 1, 8, stdin) != 8) return false;
            Mask mask = 0;
            for (int y = 0; y < 8; ++y) mask |= Mask(rows[y]) << (8 * y);
            pose.protect[i] = mask;
            keys[pose.ids[i]].protect |= mask;
        }
    }
    return std::getc(stdin) == EOF && !std::ferror(stdin);
}

// Only adjacent fabric shades 1..4 are interchangeable. Changes to brighter
// folds are more visible, so they consume more of the tile's error budget.
int cost(const Tile& a, const Tile& b, Mask protect, int limit) {
    int score = 0;
    for (int i = 0; i < 64; ++i) {
        if (a[i] == b[i]) continue;
        const int lo = std::min(a[i], b[i]), hi = std::max(a[i], b[i]);
        if (!lo || hi > 4 || hi - lo > 1 || ((protect >> i) & 1)) return limit + 1;
        score += 1 << (lo - 1);
        if (score > limit) return limit + 1;
    }
    return score;
}

// Each weapon and hand beat votes for the leg drawing at the same facing,
// grade and step. Freeze substitutions so global matching can't shade twice.
void alignLegs(int limit) {
    for (int base : {0, actorPoses}) {
        for (int row = 0; row < walkRows + sprintRows; ++row) {
            const int start = row < walkRows ? row * beats : walkRows * beats + row - walkRows;
            const int count = row < walkRows ? beats : 1;
            std::vector<Pose*> group;
            for (int kit = 0; kit < 4; ++kit) {
                for (int beat = 0; beat < count; ++beat) {
                    group.push_back(&poses[base + kit * weaponPoses + start + beat]);
                }
            }
            for (int slot = 40; slot < 64; ++slot) {
                std::map<int, int> votes;
                for (auto pose : group) ++votes[pose->ids[slot]];
                if (votes.size() == 1) continue;
                for (auto pose : group) {
                    int& id = pose->ids[slot];
                    const int original = id;
                    int best = votes[original], error = 0;
                    for (auto [other, frequency] : votes) {
                        if (frequency < best || frequency <= votes[original]) continue;
                        int score = cost(keys[original].tile, keys[other].tile, pose->protect[slot], limit);
                        if (score > limit || (frequency == best && score >= error)) continue;
                        best = frequency;
                        error = score;
                        id = other;
                    }
                    if (id == original) continue;
                    --keys[original].uses;
                    ++keys[id].uses;
                    keys[id].protect = locked;
                }
            }
        }
    }
}

void matchTiles(int limit) {
    // Break ties lexicographically so dictionary iteration order cannot
    // influence which complete tile becomes the representative.
    std::vector<int> order;
    for (const auto& entry : lookup) {
        if (keys[entry.second].uses) order.push_back(entry.second);
    }
    std::stable_sort(order.begin(), order.end(), [](int a, int b) { return keys[a].uses > keys[b].uses; });

    std::unordered_map<std::string, std::vector<int>> pools;
    for (int id : order) {
        auto& key = keys[id];
        std::string shape;
        for (auto p : key.tile) shape += char(p && p <= 4 ? 1 : p);
        auto& pool = pools[shape];
        if (key.protect != locked) {
            int best = limit + 1;
            for (int other : pool) {
                int score = cost(key.tile, keys[other].tile, key.protect, best - 1);
                if (score >= best) continue;
                best = score;
                key.representative = other;
                if (best == 1) break;
            }
        }
        if (key.representative == id) pool.push_back(id);
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const std::string pass = argv[1];
    if (pass != "stride" && pass != "compact") return 1;
    if (!readPoses()) return 2;
    alignLegs(pass == "stride" ? 16 : 32);
    matchTiles(pass == "stride" ? 7 : 23);
    for (const auto& pose : poses) {
        for (int id : pose.ids) {
            const Tile& tile = keys[keys[id].representative].tile;
            if (std::fwrite(tile.data(), 1, tile.size(), stdout) != tile.size()) return 3;
        }
    }
    return std::fflush(stdout) == 0 ? 0 : 3;
}
