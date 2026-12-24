#pragma once
#include "physics/ContactBody.h"

#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

class Checkpoint;

namespace physics {
    // Resolves deck-plane contacts between circles and oriented boxes.
    class ContactWorld {
    public:
        // Advances every body by `dt` seconds; throws std::invalid_argument unless dt is in (0, 0.05].
        void step(std::span<Body *const> bodies, double dt);

    private:
        friend class ::Checkpoint;

        struct Point {
            Vec2 p;
            double penetration{}, vn0{}, normal{}, tangent{}, massN{}, massT{}, bias{};
        };

        struct Contact {
            Body *a{}, *b{};
            Vec2 n;
            std::array<Point, 2> p{};
            int count{};
        };

        // Accumulated (normal, tangent) impulses of a pair, carried into the next step.
        struct Warm {
            std::array<Vec2, 2> impulses{};
            Vec2 normal{};
        };

        struct Candidate {
            std::uint64_t key{};
            Body *a{}, *b{};
        };

        [[nodiscard]] static std::uint64_t pairKey(const Body &a, const Body &b);
        void findCandidates(std::span<Body *const> bodies);
        void collide(Body &a, Body &b);
        void prepareContacts(double dt);
        void solveContacts();
        void storeImpulses();
        static void integrate(std::span<Body *const> bodies, double dt);

        std::vector<Contact> contacts_;
        std::unordered_map<std::uint64_t, Warm> warm_;

        // The cells and the candidate list keep their memory from one step to the next.
        std::unordered_map<std::uint64_t, std::vector<Body *>> grid_;
        std::vector<Candidate> candidates_;
    };
}
