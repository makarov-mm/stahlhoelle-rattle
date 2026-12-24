#pragma once
#include "core/Vec3.h"

#include <cstdint>
#include <functional>
#include <span>
#include <type_traits>
#include <vector>

// Requests to the Rattle worker (rattle/stahl), a process that generates campaigns, builds levels and plays the game
// by its rules. A message consists of 32-bit little-endian words, except for a grid's lists of bytes.
namespace rattle {
    using Bytes = std::vector<std::uint8_t>;
    using Exchange = std::function<Bytes(std::span<const std::uint8_t> request)>;

    inline constexpr std::uint32_t kProtocol = 13; // Raise this with PROTOCOL in rattle/stahl/src/wire.rs.
    enum class Request : std::uint32_t { Campaign = 1, Forget, Route, Build, Play, Save, Load, Walk, Fish, Survey, Minds };

    // The game needs a worker before its first campaign. Returns the previous one.
    Exchange connect(Exchange exchange);
    [[nodiscard]] Bytes exchange(std::span<const std::uint8_t> request);

    // The number of something that the worker keeps for this side. It forgets that when this object goes.
    class Ticket {
        unsigned id_;

    public:
        explicit Ticket(unsigned id) : id_(id) {}
        ~Ticket();
        Ticket(const Ticket &) = delete;
        Ticket &operator=(const Ticket &) = delete;
        // A number that nothing has had yet.
        [[nodiscard]] static unsigned next();
        [[nodiscard]] unsigned id() const { return id_; }
    };

    class Writer {
        template <class T> void put(const T &value) {
            if constexpr (std::is_same_v<T, Vec3>)
                vector(value);
            else if constexpr (std::is_same_v<T, float>)
                real(value);
            else if constexpr (sizeof(T) > 4) {
                word(static_cast<std::uint32_t>(value));
                word(static_cast<std::uint32_t>(static_cast<std::uint64_t>(value) >> 32));
            } else
                number(value);
        }

    public:
        Bytes bytes;
        bool finite = true; // whether no number written so far is a NaN or infinite

        Writer() = default;
        explicit Writer(Request kind);
        void word(std::uint32_t value);
        void number(auto value) { word(static_cast<std::uint32_t>(value)); }
        void real(float value);
        void vector(const Vec3 &v);
        // Writes each value in the form of its type.
        void operator()(const auto &...values) { (put(values), ...); }
    };

    class Reader {
        std::span<const std::uint8_t> bytes_;

        template <class T> void get(T &value) {
            if constexpr (std::is_same_v<T, Vec3>)
                value = vector();
            else if constexpr (std::is_same_v<T, float>)
                value = real();
            else if constexpr (std::is_same_v<T, bool>)
                value = flag();
            else if constexpr (std::is_enum_v<T>)
                value = static_cast<T>(below(static_cast<std::size_t>(T::Count)));
            else if constexpr (sizeof(T) > 4) {
                const std::uint64_t low = word();
                value = static_cast<T>(low | std::uint64_t{word()} << 32);
            } else
                value = static_cast<T>(word());
        }

    public:
        explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
        // Throws the worker's own message if it refused the request.
        [[nodiscard]] static Reader reply(std::span<const std::uint8_t> bytes);
        std::uint8_t byte();
        std::uint32_t word();
        std::uint32_t below(std::size_t limit);
        // The length of a list whose entries take this many words each.
        std::size_t count(std::size_t words = 1);
        bool flag() { return below(2) != 0; }
        float real();
        Vec3 vector();
        // Reads each value in the form of its type. An enumeration ends with `Count`.
        void operator()(auto &...values) { (get(values), ...); }
        [[nodiscard]] std::span<const std::uint8_t> rest() const { return bytes_; }
        void finish() const; // throws if anything is left
    };
}
