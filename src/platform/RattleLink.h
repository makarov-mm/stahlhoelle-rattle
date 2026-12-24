#pragma once
#include "core/Vec3.h"

#include <cstdint>
#include <functional>
#include <span>
#include <type_traits>
#include <vector>

// Requests to the Rattle worker (rattle/stahl), a process that generates campaigns, builds levels, finds ways and
// moves the enemies. A message consists of 32-bit little-endian words, except for a grid's lists of bytes.
namespace rattle {
    using Bytes = std::vector<std::uint8_t>;
    using Exchange = std::function<Bytes(std::span<const std::uint8_t> request)>;

    inline constexpr std::uint32_t kProtocol = 11; // Raise this with PROTOCOL in rattle/stahl/src/wire.rs.
    enum class Request : std::uint32_t { Campaign = 1, Forget, Route, Build, Dispatch, Bout };

    // The game needs a worker before its first campaign. Returns the previous one.
    Exchange connect(Exchange exchange);
    [[nodiscard]] Bytes exchange(std::span<const std::uint8_t> request);

    class Writer {
        template <class T> void put(const T &value) {
            if constexpr (std::is_same_v<T, Vec3>)
                vector(value);
            else if constexpr (std::is_same_v<T, float>)
                real(value);
            else
                number(value);
        }

    public:
        Bytes bytes;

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
            else
                value = static_cast<T>(word());
        }

    public:
        // Throws the worker's own message if it refused the request.
        explicit Reader(std::span<const std::uint8_t> reply);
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
        void finish() const; // throws if anything is left
    };
}
