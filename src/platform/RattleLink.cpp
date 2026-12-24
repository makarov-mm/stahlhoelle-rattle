#include "platform/RattleLink.h"

#include <atomic>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace rattle {
    namespace {
        Exchange worker;
    }

    Exchange connect(Exchange exchange) { return std::exchange(worker, std::move(exchange)); }
    Bytes exchange(std::span<const std::uint8_t> request) { return worker(request); }

    unsigned Ticket::next() {
        static std::atomic<unsigned> last{};
        return ++last;
    }

    Ticket::~Ticket() {
        try {
            Writer request(Request::Forget);
            request(id_);
            Reader::reply(exchange(request.bytes)).finish();
        } catch (const std::exception &) {
            // The worker has stopped, or has never got to know the number.
        }
    }

    Writer::Writer(Request kind) {
        word(kProtocol);
        number(kind);
    }

    void Writer::word(std::uint32_t value) {
        for (int shift = 0; shift < 32; shift += 8)
            bytes.push_back(static_cast<std::uint8_t>(value >> shift));
    }

    void Writer::real(float value) {
        finite = finite && std::isfinite(value);
        word(std::bit_cast<std::uint32_t>(value));
    }

    void Writer::vector(const Vec3 &v) {
        real(v.x);
        real(v.y);
        real(v.z);
    }

    Reader Reader::reply(std::span<const std::uint8_t> bytes) {
        Reader from(bytes);
        if (from.word() != 0)
            throw std::runtime_error("Rattle worker: " + std::string(from.bytes_.begin(), from.bytes_.end()));
        return from;
    }

    std::uint8_t Reader::byte() {
        if (bytes_.empty())
            throw std::runtime_error("Truncated reply from the Rattle worker");
        const auto value = bytes_.front();
        bytes_ = bytes_.subspan(1);
        return value;
    }

    std::uint32_t Reader::word() {
        if (bytes_.size() < 4)
            throw std::runtime_error("Truncated reply from the Rattle worker");
        std::uint32_t value{};
        for (int i = 0; i < 4; ++i)
            value |= std::uint32_t{bytes_[i]} << (8 * i);
        bytes_ = bytes_.subspan(4);
        return value;
    }

    std::uint32_t Reader::below(std::size_t limit) {
        const auto value = word();
        if (value >= limit)
            throw std::runtime_error("Number out of range in a reply from the Rattle worker");
        return value;
    }

    std::size_t Reader::count(std::size_t words) {
        const std::size_t value = word();
        if (value > bytes_.size() / (4 * words))
            throw std::runtime_error("Truncated reply from the Rattle worker");
        return value;
    }

    float Reader::real() {
        const float value = std::bit_cast<float>(word());
        if (!std::isfinite(value))
            throw std::runtime_error("Number out of range in a reply from the Rattle worker");
        return value;
    }

    Vec3 Reader::vector() {
        const float x = real(), y = real(), z = real();
        return {x, y, z};
    }

    void Reader::finish() const {
        if (!bytes_.empty())
            throw std::runtime_error("Extra bytes in a reply from the Rattle worker");
    }
} // namespace rattle
