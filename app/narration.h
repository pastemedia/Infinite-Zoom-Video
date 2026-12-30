#pragma once
#include "core/studio.h"
#include "device.h"
#include <QtEndian>
#include <atomic>
#include <bit>

namespace oz {
// Immutable after construction. The device thread only reads bounded PCM data.
struct Narration {
    static constexpr int rate = 48000, bins = 4096;
    QByteArray data;
    WaveFormat wav;
    qint64 length, start, trim, fade;
    double gain;
    std::array<float, bins> peaks{};
    float maximum = 0;
    std::unique_ptr<Narration> second;

    float value(qint64 frame, int channel) const {
        if (frame < 0 || frame >= wav.frames)
            return 0;
        const auto *p = reinterpret_cast<const uchar *>(data.constData()) + wav.offset +
                        frame * wav.stride + (wav.channels == 2 ? channel * wav.bits / 8 : 0);
        if (wav.type == 3) {
            auto v = std::bit_cast<float>(qFromLittleEndian<quint32>(p));
            return std::isfinite(v) ? qBound(-16.f, v, 16.f) : 0;
        }
        switch (wav.bits) {
        case 8:
            return (p[0] - 128) / 128.f;
        case 16:
            return qFromLittleEndian<qint16>(p) / 32768.f;
        case 24:
            return (p[0] + (p[1] << 8) + int(qint8(p[2])) * 65536) / 8388608.f;
        default:
            return qFromLittleEndian<qint32>(p) / 2147483648.f;
        }
    }
    double level(qint64 t) const {
        if (t < start || t >= length)
            return 0;
        if (!fade)
            return gain;
        return gain * double(std::min({fade, t - start, length - t})) / fade;
    }
    Narration(const Audio &a, int seconds) : data(readFile(a.file, 128 << 20)) {
        check(seconds > 0 && seconds <= 3600, "Invalid timeline length");
        check(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() == a.hash,
              "Narration changed. Choose the WAV again.");
        QBuffer input(&data);
        input.open(QIODevice::ReadOnly);
        wav = waveFormat(input);
        length = qint64(seconds) * rate;
        start = qRound64(a.delay * 1000) * 48;
        trim = qRound64(a.trim * wav.rate);
        fade = qRound64(a.fade * rate);
        gain = std::pow(10., a.gain / 20.);
        check(trim < wav.frames, "Trim starts after the WAV ends.");
        for (qint64 i = trim; i < wav.frames; ++i) {
            auto t = start + (i - trim) * rate / wav.rate;
            if (t >= length)
                break;
            auto v = std::abs(value(i, 0));
            if (wav.channels == 2)
                v = qMax(v, std::abs(value(i, 1)));
            v *= level(t);
            auto &bin = peaks[t * bins / length];
            bin = qMax(bin, v);
            maximum = qMax(maximum, v);
        }
    }
    Narration(const Audio &a, const Audio &b, int seconds) : Narration(a, seconds) {
        if (b.file.isEmpty())
            return;
        second = std::make_unique<Narration>(b, seconds);
        maximum = 0;
        // Bin sums bound the possible peak without scanning the entire silent timeline.
        for (int i = 0; i < bins; ++i) {
            peaks[i] += second->peaks[i];
            maximum = qMax(maximum, peaks[i]);
        }
    }
    double sample(qint64 t, int ch) const {
        if (t < start || t >= length)
            return 0;
        auto offset = (t - start) * wav.rate;
        auto source = trim + offset / rate;
        double fraction = double(offset % rate) / rate;
        return (value(source, ch) * (1 - fraction) + value(source + 1, ch) * fraction) * level(t);
    }
    // Resolve positions from the absolute sample clock so seeks never accumulate drift.
    void render(float *out, unsigned frames, qint64 cursor, bool loop, float volume) const {
        for (unsigned i = 0; i < frames; i++) {
            auto t = loop ? (cursor + i) % length : cursor + i;
            for (int ch = 0; ch < 2; ++ch) {
                double v = sample(t, ch);
                if (second)
                    v += second->sample(t, ch);
                *out++ = float(qBound(-1., v * volume, 1.));
            }
        }
    }
};

class Monitor {
    Output *device = nullptr;
    std::shared_ptr<const Narration> clip;
    qint64 next = 0;
    bool loop = false;
    static void callback(void *self, float *data, unsigned count) {
        auto &m = *static_cast<Monitor *>(self);
        m.clip->render(data, count, m.next, m.loop, m.volume.load());
        m.position.store(m.next);
        m.next += count;
    }

  public:
    std::atomic<float> volume{1};
    std::atomic<qint64> position{0};
    Monitor() = default;
    Monitor(const Monitor &) = delete;
    ~Monitor() { stop(); }
    bool playing() const { return device != nullptr; }
    void stop() {
        closeOutput(device);
        device = nullptr;
        clip.reset();
    }
    bool play(std::shared_ptr<const Narration> sound, qint64 from, bool repeat, bool test = false) {
        stop();
        if (!sound)
            return false;
        clip = std::move(sound);
        next = from;
        position.store(next);
        loop = repeat;
        device = openOutput(this, callback, test);
        if (!device)
            clip.reset();
        return playing();
    }
};
} // namespace oz
