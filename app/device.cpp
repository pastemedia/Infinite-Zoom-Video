#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_GENERATION
#define MA_NO_WAV
#define MA_NO_MP3
#define MA_NO_FLAC
#define MA_NO_VORBIS
#define MINIAUDIO_IMPLEMENTATION
#include "device.h"
#include "third_party/miniaudio/miniaudio.h"

namespace oz {
struct Output {
    ma_device device{};
    void *user;
    Mix mix;
};

Output *openOutput(void *user, Mix mix, bool test) {
    auto out = new Output;
    out->user = user;
    out->mix = mix;
    auto config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = 48000;
    config.periodSizeInMilliseconds = 10;
    config.periods = 3;
    config.pUserData = out;
    config.dataCallback = [](ma_device *device, void *buffer, const void *, ma_uint32 frames) {
        auto output = static_cast<Output *>(device->pUserData);
        output->mix(output->user, static_cast<float *>(buffer), frames);
    };
    ma_backend backend = ma_backend_null;
    if (ma_device_init_ex(test ? &backend : nullptr, test ? 1 : 0, nullptr, &config, &out->device) !=
        MA_SUCCESS) {
        delete out;
        return nullptr;
    }
    if ((!test && out->device.pContext->backend == ma_backend_null) ||
        ma_device_start(&out->device) != MA_SUCCESS) {
        ma_device_uninit(&out->device);
        delete out;
        return nullptr;
    }
    return out;
}
void closeOutput(Output *out) {
    if (!out)
        return;
    ma_device_uninit(&out->device);
    delete out;
}
} // namespace oz
