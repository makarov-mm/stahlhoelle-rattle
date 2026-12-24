#include "audio/Sound.h"
#include "levels/LevelId.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <mmsystem.h> // needs <windows.h>

#pragma comment(lib, "winmm.lib")

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

// The decoder of the music; its code is built from the same file.
#define STB_VORBIS_HEADER_ONLY
#include "third_party/stb_vorbis.c"

namespace {

constexpr int kRate = 44100;      // samples per second, as the music has
constexpr int kBlockFrames = 882; // 20 ms
constexpr int kBlocks = 4;        // queued ahead: 80 ms of latency
constexpr std::size_t kMaxPending = 32, kMaxVoices = 32;
constexpr float kVoiceLife = 1.8f; // seconds; every synthesized effect has died away by then
constexpr double kRecorded = .5;   // volume of a recording at full scale
constexpr double kMusic = .3;      // and of the music
// Menu, then campaign levels. Match the playback level of the original recordings.
struct Piece {
    const char *file;
    float gain;
};
constexpr Piece kPieces[]{{"track02.ogg", .7f},  {"track03.ogg", .9f},  {"track04.ogg", 1.3f}, {"track05.ogg", 1.f},
                          {"track06.ogg", .65f}, {"track07.ogg", 2.3f}, {"track08.ogg", 2.3f}, {"track09.ogg", 1.f},
                          {"track10.ogg", 1.f},  {"track11.ogg", 1.f}};
static_assert(std::size(kPieces) == kLevels + 1);
constexpr double kTau = 2 * std::numbers::pi;
constexpr double kChordSeconds = 12;
// The background drifts through four open fifths with an added ninth.
constexpr double kChords[4][3]{{110, 164.81, 246.94}, {87.31, 130.81, 196}, {98, 146.83, 220}, {82.41, 123.47, 185}};

// A decaying tone mixed with filtered noise.
struct Timbre {
    double hz = 180, decay = 9, rough = .2, volume = .18; // `rough` is the share of noise
};

Timbre timbre(Cue cue, double age) {
    switch (cue) {
    case Cue::Siren:
        // The integral of the pitch sweep is used as phase by the synthesizer below.
        return {.hz = 390 + 130 * age, .decay = 1.6, .rough = .035, .volume = .16};
    case Cue::Breach:
        return {.hz = 1120 + 620 * std::sin(age * 68), .decay = 2.6, .rough = .88, .volume = .52};
    case Cue::Gate:
        return {.hz = 54 + 36 * std::sin(age * 4), .decay = 3.6, .rough = .78};
    case Cue::Trickle:
        return {.hz = 360 + 70 * std::sin(age * 21), .decay = 7, .rough = .94, .volume = .032};
    case Cue::Splash:
        return {.hz = 440 + 160 * std::sin(age * 43), .decay = 5.9, .rough = .87};
    case Cue::MetalStep:
        return {.hz = 410 + 105 * std::sin(age * 76), .decay = 17, .rough = .27, .volume = .12};
    case Cue::WadeStep:
        return {.hz = 520 - 230 * std::sin(age * 13), .decay = 12, .rough = .93, .volume = .17};
    case Cue::Step:
        return {.hz = 56, .decay = 24, .rough = .74, .volume = .09};
    case Cue::Land:
        return {.hz = 74 - 90 * std::min(age, .3), .decay = 17, .rough = .55, .volume = .42};
    case Cue::Heartbeat:
        // Two thuds, the second one softer.
        return {.hz = 47,
                .decay = 0,
                .rough = .12,
                .volume = .5 * std::exp(-24 * age) + (age > .21 ? .34 * std::exp(-24 * (age - .21)) : 0.)};
    case Cue::Hit:
        return {.hz = 1480, .decay = 48, .rough = .2, .volume = .22};
    case Cue::Kill:
        return {.hz = age < .055 ? 988. : 659., .decay = 19, .rough = .1, .volume = .2};
    case Cue::Shot:
    case Cue::Boom:
    case Cue::Attack:
        return {.hz = 95 - 40 * age, .decay = 9, .rough = .9, .volume = .34};
    case Cue::Blast:
        return {.hz = 52 - 14 * age, .decay = 3.2, .rough = .97, .volume = .5};
    case Cue::Lob:
    case Cue::Launch:
        return {.hz = 130 + 190 * age, .decay = 6, .rough = .8, .volume = .22};
    case Cue::Nail:
    case Cue::Arc:
        return {.hz = 240 - 120 * age, .decay = 22, .rough = .6, .volume = .14};
    case Cue::Hurt:
    case Cue::Burn:
    case Cue::Death:
    case Cue::Pain:
    case Cue::Fall:
        return {.hz = 210 - 150 * age, .decay = 8, .rough = .35, .volume = .26};
    default:
        return {.hz = 660 + 500 * age, .decay = 9, .rough = 0, .volume = .14};
    }
}

// The sounds of the interface and of the player's own body are not of the room.
bool inTheRoom(Cue cue) {
    switch (cue) {
    case Cue::MenuMove:
    case Cue::MenuChoose:
    case Cue::Heartbeat:
    case Cue::Hit:
    case Cue::Kill:
        return false;
    default:
        return true;
    }
}

// How far the pitch of a cue strays from one time to the next.
float strays(Cue cue) {
    switch (cue) {
    case Cue::Step:
    case Cue::MetalStep:
    case Cue::WadeStep:
    case Cue::Land:
    case Cue::Bounce:
    case Cue::Ricochet:
        return .07f;
    case Cue::Shot:
    case Cue::Swing:
    case Cue::Boom:
    case Cue::Nail:
    case Cue::Lob:
    case Cue::Launch:
    case Cue::Blast:
    case Cue::Attack:
    case Cue::Pain:
        return .035f;
    default:
        return 0;
    }
}

// Loud moments are rounded off instead of cut.
double limited(double v) {
    constexpr double knee = .6, most = .95;
    const double over = std::abs(v) - knee;
    return over <= 0 ? v : std::copysign(knee + (most - knee) * std::tanh(over / (most - knee)), v);
}

// Which file is which cue; files that share a cue and a variant take turns.
struct Recording {
    Cue cue;
    int variant;
    const char *file; // under the folder of the sounds, without ".wav"
};
// clang-format off
constexpr Recording kRecordings[]{
    // Doors: hydraulic, timber, stone, airlock. Locks and keys: of the machines, and of iron.
    {Cue::Gate, 0, "doors/hydro1"}, {Cue::Gate, 1, "doors/doormv1"}, {Cue::Gate, 2, "doors/stndr1"}, {Cue::Gate, 3, "doors/airdoor1"},
    {Cue::Locked, 0, "doors/basetry"}, {Cue::Locked, 1, "doors/medtry"},
    {Cue::Key, 0, "misc/basekey"}, {Cue::Key, 1, "misc/medkey"},
    {Cue::Shot, 0, "weapons/sgun1"}, {Cue::Boom, 0, "weapons/shotgn2"}, {Cue::Nail, 0, "weapons/spike2"},
    {Cue::Lob, 0, "weapons/grenade"}, {Cue::Launch, 0, "weapons/rocket1i"},
    {Cue::Arc, 0, "weapons/lstart"}, {Cue::Arc, 1, "weapons/lhit"},
    {Cue::Blast, 0, "weapons/r_exp3"}, {Cue::Bounce, 0, "weapons/bounce"},
    {Cue::Ricochet, 0, "weapons/ric1"}, {Cue::Ricochet, 0, "weapons/ric2"}, {Cue::Ricochet, 0, "weapons/ric3"},
    {Cue::Hurt, 0, "player/pain1"}, {Cue::Hurt, 0, "player/pain2"}, {Cue::Hurt, 0, "player/pain3"},
    {Cue::Hurt, 0, "player/pain4"}, {Cue::Hurt, 0, "player/pain5"}, {Cue::Hurt, 0, "player/pain6"},
    {Cue::Burn, 0, "player/lburn1"}, {Cue::Burn, 0, "player/lburn2"},
    {Cue::Death, 0, "player/death1"}, {Cue::Death, 0, "player/death2"}, {Cue::Death, 0, "player/death3"},
    {Cue::Death, 0, "player/death4"}, {Cue::Death, 0, "player/death5"},
    {Cue::Jump, 0, "player/plyrjmp8"},
    {Cue::Health, 0, "items/health1"}, {Cue::Armour, 0, "items/armor1"}, {Cue::Ammo, 0, "weapons/lock4"}, {Cue::Weapon, 0, "weapons/pkup"},
    {Cue::Teleport, 0, "misc/r_tele1"}, {Cue::Teleport, 0, "misc/r_tele2"}, {Cue::Teleport, 0, "misc/r_tele3"},
    {Cue::Teleport, 0, "misc/r_tele4"}, {Cue::Teleport, 0, "misc/r_tele5"},
    {Cue::MenuMove, 0, "misc/menu1"}, {Cue::MenuChoose, 0, "misc/menu2"},
    // Voice variants follow Kind in PopulationTypes.h.
    {Cue::Swing, 0, "weapons/ax1"}, {Cue::Protect, 0, "items/protect"},
    {Cue::Sight, 0, "enforcer/sight1"}, {Cue::Sight, 0, "enforcer/sight2"}, {Cue::Sight, 0, "enforcer/sight3"}, {Cue::Sight, 0, "enforcer/sight4"},
    {Cue::Sight, 1, "dog/dsight"}, {Cue::Sight, 2, "soldier/sight1"}, {Cue::Sight, 3, "knight/ksight"}, {Cue::Sight, 4, "ogre/ogwake"},
    {Cue::Sight, 5, "demon/sight2"}, {Cue::Sight, 6, "hknight/sight1"}, {Cue::Sight, 7, "shambler/ssight"},
    {Cue::Pain, 0, "enforcer/pain1"}, {Cue::Pain, 0, "enforcer/pain2"}, {Cue::Pain, 1, "dog/dpain1"},
    {Cue::Pain, 2, "soldier/pain1"}, {Cue::Pain, 2, "soldier/pain2"}, {Cue::Pain, 3, "knight/khurt"}, {Cue::Pain, 4, "ogre/ogpain1"},
    {Cue::Pain, 5, "demon/dpain1"}, {Cue::Pain, 6, "hknight/pain1"}, {Cue::Pain, 7, "shambler/shurt2"},
    {Cue::Fall, 0, "enforcer/death1"}, {Cue::Fall, 1, "dog/ddeath"}, {Cue::Fall, 2, "soldier/death1"}, {Cue::Fall, 3, "knight/kdeath"},
    {Cue::Fall, 4, "ogre/ogdth"}, {Cue::Fall, 5, "demon/ddeath"}, {Cue::Fall, 6, "hknight/death1"}, {Cue::Fall, 7, "shambler/sdeath"},
    {Cue::Attack, 0, "enforcer/enfire"}, {Cue::Attack, 1, "dog/dattack1"}, {Cue::Attack, 2, "soldier/sattck1"},
    {Cue::Attack, 3, "knight/sword1"}, {Cue::Attack, 3, "knight/sword2"}, {Cue::Attack, 4, "weapons/grenade"},
    {Cue::Attack, 5, "demon/dhit2"}, {Cue::Attack, 6, "hknight/attack1"}, {Cue::Attack, 7, "shambler/sattck1"},
    {Cue::Sight,12,"fish/idle"}, {Cue::Pain,12,"fish/idle"}, {Cue::Attack,12,"fish/bite"}, {Cue::Fall,12,"fish/death"},
    {Cue::Sight,13,"boss1/sight1"}, {Cue::Pain,13,"boss1/pain"}, {Cue::Attack,13,"boss1/throw"}, {Cue::Fall,13,"boss1/death"},
    {Cue::Sight,14,"boss2/sight"}, {Cue::Pain,14,"boss2/idle"}, {Cue::Attack,14,"boss2/pop2"}, {Cue::Fall,14,"boss2/death"},
    {Cue::Sight, 9, "wizard/wsight"}, {Cue::Pain,9,"wizard/wpain"}, {Cue::Attack,9,"wizard/wattack"}, {Cue::Fall,9,"wizard/wdeath"},
    {Cue::Sight,10,"zombie/z_idle"}, {Cue::Pain,10,"zombie/z_pain"}, {Cue::Attack,10,"zombie/z_shot1"}, {Cue::Fall,10,"zombie/z_fall"},
    {Cue::Sight,11,"blob/sight1"}, {Cue::Pain,11,"blob/hit1"}, {Cue::Attack,11,"blob/land1"}, {Cue::Fall,11,"blob/death1"},
    {Cue::Sight, 8, "shalrath/sight"}, {Cue::Pain, 8, "shalrath/pain"},
    {Cue::Fall, 8, "shalrath/death"}, {Cue::Attack, 8, "shalrath/attack"},
    {Cue::Breach, 0, "specimen/pod_breach"},
    {Cue::Sight, 15, "specimen/a07_sight"}, {Cue::Pain, 15, "specimen/a07_pain"},
    {Cue::Fall, 15, "specimen/a07_death"}, {Cue::Attack, 15, "specimen/a07_attack"},
    {Cue::Sight, 16, "specimen/a08_sight"}, {Cue::Pain, 16, "specimen/a08_pain"},
    {Cue::Fall, 16, "specimen/a08_death"}, {Cue::Attack, 16, "specimen/a08_attack"},
};
// clang-format on

std::string readFile(const std::filesystem::path &file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// Reads a WAV file of uncompressed samples, 8 or 16 bits wide; of several channels it keeps the first.
std::optional<std::vector<float>> readWave(const std::filesystem::path &file, float &rate) {
    const std::string bytes = readFile(file);
    const auto number = [&](std::size_t at, int width) {
        std::uint32_t value = 0;
        for (int k = 0; k < width; ++k)
            value |= std::uint32_t{static_cast<std::uint8_t>(bytes[at + static_cast<std::size_t>(k)])} << (8 * k);
        return value;
    };
    if (bytes.size() < 12 || bytes.compare(0, 4, "RIFF") != 0 || bytes.compare(8, 4, "WAVE") != 0)
        return {};
    unsigned channels = 0, bits = 0;
    for (std::size_t at = 12; at + 8 <= bytes.size();) {
        const std::size_t size = number(at + 4, 4), body = at + 8;
        if (body + size > bytes.size())
            break;
        if (bytes.compare(at, 4, "fmt ") == 0 && size >= 16 && number(body, 2) == 1) {
            channels = number(body + 2, 2);
            rate = float(number(body + 4, 4));
            bits = number(body + 14, 2);
        } else if (bytes.compare(at, 4, "data") == 0 && channels && rate > 0 && (bits == 8 || bits == 16)) {
            const std::size_t width = bits / 8, stride = width * channels;
            std::vector<float> samples(size / stride);
            for (std::size_t i = 0; i < samples.size(); ++i)
                samples[i] = width == 1 ? (float(number(body + i * stride, 1)) - 128) / 128
                                        : float(static_cast<std::int16_t>(number(body + i * stride, 2))) / 32768;
            return samples;
        }
        at = body + size + size % 2; // chunks are padded to an even length
    }
    return {};
}

} // namespace

void SceneryAudio::load(const std::filesystem::path &directory) {
    constexpr std::array names{"incubator-a", "incubator-b", "monitor", "observer", "foundry", "scales", "ice",
                               "orbit", "heart", "chains", "reservoir", "archive", "crown"};
    static_assert(names.size() == static_cast<unsigned>(SceneLoop::FirstPortal));
    synthesizePortals();
    for (std::size_t i = 0; i < names.size(); ++i) {
        auto &track = tracks_[i];
        if (auto samples = readWave(directory / (std::string{names[i]} + ".wav"), track.rate))
            track.samples = std::move(*samples);
    }
}

Sound::Sound(bool live, const std::filesystem::path &assets) {
    if (!live)
        return;
    for (const auto &piece : kPieces)
        pieces.push_back(readFile(assets / "music" / piece.file));
    for (const Recording &recording : kRecordings) {
        Clip clip;
        if (auto samples = readWave(assets / "sounds" / (std::string{recording.file} + ".wav"), clip.rate)) {
            clip.samples = std::move(*samples);
            auto &variants = takes[static_cast<std::size_t>(recording.cue)];
            variants.resize(std::max(variants.size(), static_cast<std::size_t>(recording.variant) + 1));
            variants[static_cast<std::size_t>(recording.variant)].push_back(static_cast<int>(clips.size()));
            clips.push_back(std::move(clip));
        }
    }
    scenery_.load(assets / "sounds" / "scenery");
    thread = std::jthread([this](const std::stop_token &stop) { mix(stop); });
}

Sound::~Sound() = default;

void Sound::ambience(int room, const SceneryMix &scenery, const Acoustics &acoustics) {
    const std::scoped_lock lock(mutex);
    sector = room;
    listener_ = scenery;
    acoustics_ = acoustics;
}

void Sound::play(Cue cue, float pan, float gain, int variant, float clarity) {
    if (!thread.joinable())
        return;
    int clip = -1;
    if (const auto &variants = takes[static_cast<std::size_t>(cue)]; !variants.empty()) {
        const auto &turns = variants[std::min(static_cast<std::size_t>(std::max(variant, 0)), variants.size() - 1)];
        if (!turns.empty())
            clip = turns[turn++ % turns.size()];
    }

    gain = std::clamp(gain, 0.f, 1.f);
    Voice voice{.cue = cue, .clip = clip, .time = 0, .pan = std::clamp(pan, -1.f, 1.f), .gain = gain};
    voice.pitch = 1 + strays(cue) * std::uniform_real_distribution(-1.f, 1.f)(chance_);
    if (clarity < .98f) {
        const float highest = 420 * std::pow(42.f, std::max(clarity, 0.f)); // Hz
        voice.open = 1 - std::exp(-2 * std::numbers::pi_v<float> * highest / kRate);
    }
    // What is far away reaches the ear by way of the walls more than directly.
    voice.echo = inTheRoom(cue) && gain > 0 ? 1 / std::sqrt(gain) : 0.f;

    const std::scoped_lock lock(mutex);

    if (pending.size() < kMaxPending)
        pending.push_back(voice);
}

void Sound::mix(std::stop_token stop) {
    constexpr int channels = 2;
    constexpr int bytesPerFrame = channels * sizeof(short);

    std::array<std::array<short, kBlockFrames * channels>, kBlocks> samples{};
    WAVEFORMATEX format{.wFormatTag = WAVE_FORMAT_PCM,
                        .nChannels = channels,
                        .nSamplesPerSec = kRate,
                        .nAvgBytesPerSec = kRate * bytesPerFrame,
                        .nBlockAlign = bytesPerFrame,
                        .wBitsPerSample = 16,
                        .cbSize = 0};

    HWAVEOUT out{};

    if (waveOutOpen(&out, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
        return; // no audio device: the game stays silent

    std::array<WAVEHDR, kBlocks> headers{};
    int ready = 0;

    for (; ready < kBlocks; ++ready) {
        WAVEHDR &h = headers[ready];
        h.lpData = reinterpret_cast<char *>(samples[ready].data());
        h.dwBufferLength = kBlockFrames * bytesPerFrame;

        if (waveOutPrepareHeader(out, &h, sizeof h) != MMSYSERR_NOERROR)
            break;
    }

    // The piece of music being played, and the stretch of it that goes into the current block.
    const auto shut = [](stb_vorbis *decoder) { stb_vorbis_close(decoder); };
    std::unique_ptr<stb_vorbis, decltype(shut)> tune;
    std::array<float, kBlockFrames * channels> bars{};
    std::array<Stereo, kBlockFrames> scenery{};
    int piece = -1;
    float swellIn = 0, loudness = 1;

    std::vector<Voice> voices;
    Reverb reverb(kRate);
    unsigned seed = 27843;
    std::uint64_t frame = 0;
    double lowpass = 0, air = 0, phases[3]{};
    float gain = 0, sfxLevel = sfxVolume_.load(), musicLevel = musicVolume_.load();

    while (ready && !stop.stop_requested()) {
        // Refill every block the device has finished with.
        for (int j = 0; j < ready; j++) {
            WAVEHDR &h = headers[j];
            if (h.dwFlags & WHDR_INQUEUE)
                continue;
            int room;
            SceneryMix listener;
            {
                const std::lock_guard lock(mutex);
                room = sector;
                listener = listener_;
                reverb.enter(acoustics_);
                // Several audio blocks may be requested between two game frames.
                // Advance the estimate until ambience() supplies a fresh animation time.
                listener_.seconds += double(kBlockFrames) / kRate;
                for (const Voice &v : pending)
                    if (voices.size() < kMaxVoices)
                        voices.push_back(v);
                pending.clear();
            }
            // The new block plays after the buffers already queued on the device.
            listener.seconds += double((ready - 1) * kBlockFrames) / kRate;
            scenery_.render(listener, scenery, kRate);
            const bool silent = muted;
            const float targetSfx = sfxVolume_.load();
            const float targetMusic = musicVolume_.load();
            if (const int next = wanted; next != piece) {
                piece = next;
                tune.reset();
                swellIn = 0;
                if (piece >= 0 && static_cast<std::size_t>(piece) < pieces.size()) {
                    const std::string &packed = pieces[static_cast<std::size_t>(piece)];
                    loudness = kPieces[piece].gain;
                    tune.reset(stb_vorbis_open_memory(reinterpret_cast<const unsigned char *>(packed.data()),
                                                      static_cast<int>(packed.size()), nullptr, nullptr));
                    if (tune && stb_vorbis_get_info(tune.get()).sample_rate != kRate)
                        tune.reset();
                }
            }
            bars.fill(0);
            // At its end a piece starts again; one that yields nothing twice running is left alone.
            for (int got = 0, idle = 0; tune && got < kBlockFrames && idle < 2;) {
                const int frames = stb_vorbis_get_samples_float_interleaved(
                    tune.get(), channels, bars.data() + got * channels, (kBlockFrames - got) * channels);
                got += frames;
                idle = frames ? 0 : idle + 1;
                if (!frames)
                    stb_vorbis_seek_start(tune.get());
            }
            for (int i = 0; i < kBlockFrames; i++, frame++) {
                const double t = double(frame) / kRate;
                double l = 0, r = 0;
                sfxLevel += (targetSfx - sfxLevel) * .0005f;
                musicLevel += (targetMusic - musicLevel) * .0005f;
                if (tune) {
                    swellIn += (1 - swellIn) * .0001f;
                    l += bars[2 * i] * kMusic * loudness * swellIn * musicLevel;
                    r += bars[2 * i + 1] * kMusic * loudness * swellIn * musicLevel;
                } else {
                    // Without music: a chord in the background, swelling and fading once per chord.
                    const int chord = int(t / kChordSeconds) % 4;
                    const double swell = std::sin(std::numbers::pi * std::fmod(t, kChordSeconds) / kChordSeconds);
                    const double env = (.24 + .76 * swell * swell) * musicLevel;
                    for (int k = 0; k < 3; k++) {
                        phases[k] = std::fmod(phases[k] + kTau * kChords[chord][k] / kRate, kTau);
                        const double p = phases[k];
                        l += (std::sin(p) + .14 * std::sin(2 * p + .23 * std::sin(t * .19))) * .024 * env;
                        r += (std::sin(p + .27 * std::sin(t * .16 + k)) + .13 * std::sin(2 * p)) * .024 * env;
                    }
                }
                // Noise through two one-pole filters: the air of the room and the body of the effects.
                seed = 1664525u * seed + 1013904223u;
                const double noise = int(seed >> 8) / 8388608. - 1;
                lowpass += .05 * (noise - lowpass);
                air += .0065 * (noise - air);
                l += air * sfxLevel *
                     (room < 2 ? .085 : .035); // the turbine roars on the left in the intake and the bay next to it
                r += air * sfxLevel * .046;
                l += scenery[i].left * sfxLevel;
                r += scenery[i].right * sfxLevel;
                double heard = .4 * (scenery[i].left + scenery[i].right) * sfxLevel;
                for (Voice &v : voices) {
                    const double age = v.time;
                    double s = 0;
                    if (v.clip >= 0) {
                        // A recording is read at its own rate, between two of its samples.
                        const Clip &clip = clips[static_cast<std::size_t>(v.clip)];
                        const double at = age * clip.rate;
                        if (const auto k = static_cast<std::size_t>(at); k + 1 < clip.samples.size())
                            s = v.gain * kRecorded *
                                std::lerp(clip.samples[k], clip.samples[k + 1], float(at - double(k)));
                    } else {
                        const Timbre tone = timbre(v.cue, age);
                        s = v.gain * tone.volume * std::min(1., age * 170) * std::exp(-tone.decay * age) *
                            ((1 - tone.rough) * std::sin(kTau * age * tone.hz) + tone.rough * lowpass * 2.6);
                    }
                    v.muffled += v.open * (float(s) - v.muffled);
                    s = v.muffled * sfxLevel;
                    l += s * (1 - .75 * v.pan);
                    r += s * (1 + .75 * v.pan);
                    heard += s * v.echo;
                    v.time += v.pitch / kRate;
                }
                const Stereo echo = reverb.sample(float(heard));
                l += echo.left;
                r += echo.right;
                gain += (float(!silent) - gain) * .0005f; // muting fades instead of clicking
                samples[j][2 * i] = short(limited(l * gain) * 32767);
                samples[j][2 * i + 1] = short(limited(r * gain) * 32767);
            }
            std::erase_if(voices, [&](const Voice &v) {
                return v.time > (v.clip < 0 ? kVoiceLife
                                            : float(clips[static_cast<std::size_t>(v.clip)].samples.size()) /
                                                  clips[static_cast<std::size_t>(v.clip)].rate);
            });
            waveOutWrite(out, &h, sizeof h);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    waveOutReset(out);

    for (int i = 0; i < ready; i++) {
        waveOutUnprepareHeader(out, &headers[i], sizeof(WAVEHDR));
    }

    waveOutClose(out);
}
