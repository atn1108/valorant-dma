#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "dma.h"
#include "offsets.h"

struct Vec3 { float x{}, y{}, z{}; };
struct Vec2 { float x{}, y{}; };
struct FQuat { float x{}, y{}, z{}, w{}; };
struct FTransform { FQuat rot; Vec3 trans; Vec3 scale{ 1.f, 1.f, 1.f }; };
static_assert(sizeof(FTransform) == 0x28);

// UE4: packed 0x28, stride 0x30. UE5 LWC: 3 doubles, stride 0x40.
constexpr uint64_t BONE_STRIDE = 0x30;

struct Camera
{
    Vec3  loc{};
    Vec3  rot{};        // pitch, yaw, roll
    float fov = 90.f;   // horizontal degrees
    bool  valid = false;
};

struct Player
{
    uint64_t    pawn = 0;
    std::string name;
    int         team = 0;
    float       health = 0.f;

    Vec3 head{}, neck{}, pelvis{}, lhand{}, rhand{}, lfoot{}, rfoot{};
    Vec2 head2d{}, neck2d{}, pelvis2d{};
    Vec2 lhand2d{}, rhand2d{}, lfoot2d{}, rfoot2d{};

    bool onScreen = false;
};

struct Snapshot
{
    Camera cam;
    std::vector<Player> players;
    int  localTeam = -1;
    bool valid = false;
};

class Reader
{
public:
    explicit Reader(Dma& dma) : m_dma(dma) {}

    bool update(Snapshot& out, int screenW, int screenH);
    bool project(const Vec3& world, const Camera& cam,
                 int sw, int sh, Vec2& out) const;

    Dma& dma() { return m_dma; }

private:
    bool read_bones(uint64_t pawn, Player& p);
    Dma& m_dma;
};
