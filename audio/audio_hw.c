/*
 * Copyright (C) 2026 Erica4fr
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Primary audio HAL for the Raspberry Pi: playback only, through tinyalsa,
 * on the ALSA card and device named by audio.pcm.card and audio.pcm.device
 * (read each time the output leaves standby).
 *
 * On the Pi 3 (card 0, bcm2835 ALSA), device 1 is HDMI and device 0 follows
 * the "PCM Playback Route" control. Left on auto, that route picks HDMI
 * whenever a display is connected, so device 0 is pinned to the headphone
 * jack. The vc4-hdmi card only accepts IEC958 subframes, which tinyalsa
 * can't open, so it isn't used.
 *
 * AudioFlinger applies the volume in software. There is no capture here:
 * microphones are USB and go through audio.usb.default.
 */

#define LOG_TAG "audio_hw_rpi"

#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <cutils/properties.h>
#include <hardware/audio.h>
#include <hardware/hardware.h>
#include <log/log.h>
#include <system/audio.h>
#include <tinyalsa/asoundlib.h>

#define OUT_RATE 48000
#define OUT_CHANNEL_MASK AUDIO_CHANNEL_OUT_STEREO
#define OUT_FORMAT AUDIO_FORMAT_PCM_16_BIT
#define OUT_FRAME_SIZE (2 * sizeof(int16_t))
#define OUT_PERIOD_SIZE 1024
#define OUT_PERIOD_COUNT 4

/* Input buffer size reported for other modules, as the AOSP stub HAL does */
#define IN_BUFFER_MS 20

#define ROUTE_CTL "PCM Playback Route"
#define ROUTE_HEADPHONES 1

struct rpi_audio_device {
    struct audio_hw_device device;
    pthread_mutex_t lock;
    bool mic_mute;
    bool output_open;
};

struct rpi_stream_out {
    struct audio_stream_out stream;
    pthread_mutex_t lock;
    struct rpi_audio_device *adev;
    struct pcm *pcm;         /* NULL while in standby */
    uint64_t frames_written; /* since the stream was opened, standby included */
};

/* ---------------------------------------------------------------- pcm */

static void pin_headphone_route(unsigned int card)
{
    struct mixer *mixer = mixer_open(card);
    if (!mixer)
        return;
    struct mixer_ctl *ctl = mixer_get_ctl_by_name(mixer, ROUTE_CTL);
    if (ctl && mixer_ctl_set_value(ctl, 0, ROUTE_HEADPHONES) != 0)
        ALOGW("could not set \"%s\" on card %u", ROUTE_CTL, card);
    mixer_close(mixer);
}

/* Called with out->lock held. */
static int start_output(struct rpi_stream_out *out)
{
    int card = property_get_int32("audio.pcm.card", 0);
    int device = property_get_int32("audio.pcm.device", 0);
    struct pcm_config config = {
        .channels = 2,
        .rate = OUT_RATE,
        .period_size = OUT_PERIOD_SIZE,
        .period_count = OUT_PERIOD_COUNT,
        .format = PCM_FORMAT_S16_LE,
    };

    if (card < 0 || device < 0) {
        ALOGE("invalid audio.pcm.card %d / audio.pcm.device %d", card, device);
        return -EINVAL;
    }
    if (device == 0)
        pin_headphone_route(card);

    out->pcm = pcm_open(card, device, PCM_OUT | PCM_MONOTONIC, &config);
    if (!pcm_is_ready(out->pcm)) {
        ALOGE("pcm_open(card %d, device %d) failed: %s", card, device,
              pcm_get_error(out->pcm));
        pcm_close(out->pcm);
        out->pcm = NULL;
        return -ENODEV;
    }
    ALOGI("playing on card %d, device %d", card, device);
    return 0;
}

/* Called with out->lock held. */
static void stop_output(struct rpi_stream_out *out)
{
    if (out->pcm) {
        pcm_close(out->pcm);
        out->pcm = NULL;
    }
}

/* ------------------------------------------------------- output stream */

static uint32_t out_get_sample_rate(const struct audio_stream *stream)
{
    return OUT_RATE;
}

static int out_set_sample_rate(struct audio_stream *stream, uint32_t rate)
{
    return -ENOSYS;
}

static size_t out_get_buffer_size(const struct audio_stream *stream)
{
    return OUT_PERIOD_SIZE * OUT_FRAME_SIZE;
}

static audio_channel_mask_t out_get_channels(const struct audio_stream *stream)
{
    return OUT_CHANNEL_MASK;
}

static audio_format_t out_get_format(const struct audio_stream *stream)
{
    return OUT_FORMAT;
}

static int out_set_format(struct audio_stream *stream, audio_format_t format)
{
    return -ENOSYS;
}

static int out_standby(struct audio_stream *stream)
{
    struct rpi_stream_out *out = (struct rpi_stream_out *)stream;

    pthread_mutex_lock(&out->lock);
    stop_output(out);
    pthread_mutex_unlock(&out->lock);
    return 0;
}

static int out_dump(const struct audio_stream *stream, int fd)
{
    return 0;
}

static audio_devices_t out_get_device(const struct audio_stream *stream)
{
    return AUDIO_DEVICE_OUT_SPEAKER;
}

static int out_set_device(struct audio_stream *stream, audio_devices_t device)
{
    return 0;
}

static int out_set_parameters(struct audio_stream *stream, const char *kvpairs)
{
    return 0;
}

static char *out_get_parameters(const struct audio_stream *stream, const char *keys)
{
    return strdup("");
}

static int out_add_audio_effect(const struct audio_stream *stream, effect_handle_t effect)
{
    return 0;
}

static int out_remove_audio_effect(const struct audio_stream *stream, effect_handle_t effect)
{
    return 0;
}

static uint32_t out_get_latency(const struct audio_stream_out *stream)
{
    return OUT_PERIOD_SIZE * OUT_PERIOD_COUNT * 1000 / OUT_RATE;
}

static int out_set_volume(struct audio_stream_out *stream, float left, float right)
{
    return -ENOSYS; /* AudioFlinger applies the volume */
}

static ssize_t out_write(struct audio_stream_out *stream, const void *buffer, size_t bytes)
{
    struct rpi_stream_out *out = (struct rpi_stream_out *)stream;
    int ret = 0;

    pthread_mutex_lock(&out->lock);
    if (!out->pcm)
        ret = start_output(out);
    if (ret == 0) {
        ret = pcm_write(out->pcm, buffer, bytes);
        if (ret == 0)
            out->frames_written += bytes / OUT_FRAME_SIZE;
        else {
            ALOGE("pcm_write failed: %s", pcm_get_error(out->pcm));
            stop_output(out); /* reopen on the next write */
        }
    }
    pthread_mutex_unlock(&out->lock);

    if (ret != 0) {
        /* Drop the audio at real-time pace so the mixer thread doesn't spin. */
        usleep((bytes / OUT_FRAME_SIZE) * 1000000ULL / OUT_RATE);
    }
    return bytes;
}

static int out_get_render_position(const struct audio_stream_out *stream, uint32_t *dsp_frames)
{
    return -EINVAL;
}

static int out_get_next_write_timestamp(const struct audio_stream_out *stream, int64_t *timestamp)
{
    return -EINVAL;
}

static int out_get_presentation_position(const struct audio_stream_out *stream,
                                         uint64_t *frames, struct timespec *timestamp)
{
    struct rpi_stream_out *out = (struct rpi_stream_out *)stream;
    unsigned int avail;
    int ret = -ENODATA;

    pthread_mutex_lock(&out->lock);
    if (out->pcm && pcm_get_htimestamp(out->pcm, &avail, timestamp) == 0) {
        int64_t queued = (int64_t)pcm_get_buffer_size(out->pcm) - avail;
        if (queued < 0)
            queued = 0;
        if ((uint64_t)queued <= out->frames_written) {
            *frames = out->frames_written - queued;
            ret = 0;
        }
    }
    pthread_mutex_unlock(&out->lock);
    return ret;
}

/* -------------------------------------------------------------- device */

static int adev_open_output_stream(struct audio_hw_device *dev, audio_io_handle_t handle,
                                   audio_devices_t devices, audio_output_flags_t flags,
                                   struct audio_config *config,
                                   struct audio_stream_out **stream_out, const char *address)
{
    struct rpi_audio_device *adev = (struct rpi_audio_device *)dev;
    struct rpi_stream_out *out;

    *stream_out = NULL;
    if ((config->sample_rate != 0 && config->sample_rate != OUT_RATE) ||
        (config->format != AUDIO_FORMAT_DEFAULT && config->format != OUT_FORMAT) ||
        (config->channel_mask != AUDIO_CHANNEL_NONE && config->channel_mask != OUT_CHANNEL_MASK)) {
        config->sample_rate = OUT_RATE;
        config->format = OUT_FORMAT;
        config->channel_mask = OUT_CHANNEL_MASK;
        return -EINVAL;
    }

    pthread_mutex_lock(&adev->lock);
    if (adev->output_open) {
        pthread_mutex_unlock(&adev->lock);
        return -EBUSY; /* one ALSA device, one output */
    }
    out = calloc(1, sizeof(*out));
    if (!out) {
        pthread_mutex_unlock(&adev->lock);
        return -ENOMEM;
    }
    adev->output_open = true;
    pthread_mutex_unlock(&adev->lock);

    out->stream.common.get_sample_rate = out_get_sample_rate;
    out->stream.common.set_sample_rate = out_set_sample_rate;
    out->stream.common.get_buffer_size = out_get_buffer_size;
    out->stream.common.get_channels = out_get_channels;
    out->stream.common.get_format = out_get_format;
    out->stream.common.set_format = out_set_format;
    out->stream.common.standby = out_standby;
    out->stream.common.dump = out_dump;
    out->stream.common.get_device = out_get_device;
    out->stream.common.set_device = out_set_device;
    out->stream.common.set_parameters = out_set_parameters;
    out->stream.common.get_parameters = out_get_parameters;
    out->stream.common.add_audio_effect = out_add_audio_effect;
    out->stream.common.remove_audio_effect = out_remove_audio_effect;
    out->stream.get_latency = out_get_latency;
    out->stream.set_volume = out_set_volume;
    out->stream.write = out_write;
    out->stream.get_render_position = out_get_render_position;
    out->stream.get_next_write_timestamp = out_get_next_write_timestamp;
    out->stream.get_presentation_position = out_get_presentation_position;
    pthread_mutex_init(&out->lock, NULL);
    out->adev = adev;

    config->sample_rate = OUT_RATE;
    config->format = OUT_FORMAT;
    config->channel_mask = OUT_CHANNEL_MASK;
    *stream_out = &out->stream;
    return 0;
}

static void adev_close_output_stream(struct audio_hw_device *dev, struct audio_stream_out *stream)
{
    struct rpi_audio_device *adev = (struct rpi_audio_device *)dev;
    struct rpi_stream_out *out = (struct rpi_stream_out *)stream;

    pthread_mutex_lock(&out->lock);
    stop_output(out);
    pthread_mutex_unlock(&out->lock);
    pthread_mutex_destroy(&out->lock);
    free(out);

    pthread_mutex_lock(&adev->lock);
    adev->output_open = false;
    pthread_mutex_unlock(&adev->lock);
}

static int adev_open_input_stream(struct audio_hw_device *dev, audio_io_handle_t handle,
                                  audio_devices_t devices, struct audio_config *config,
                                  struct audio_stream_in **stream_in, audio_input_flags_t flags,
                                  const char *address, audio_source_t source)
{
    *stream_in = NULL;
    return -ENOSYS; /* no microphone */
}

static void adev_close_input_stream(struct audio_hw_device *dev, struct audio_stream_in *stream)
{
}

/*
 * AudioFlinger asks the primary HAL for the input buffer size even when the
 * capture goes through another module. On Android 10 a zero answer leaves
 * its result uninitialized, AudioRecord::getMinFrameCount() overflows and
 * the recording app aborts, so answer with 20 ms of the requested format.
 */
static size_t adev_get_input_buffer_size(const struct audio_hw_device *dev,
                                         const struct audio_config *config)
{
    size_t frames = IN_BUFFER_MS * config->sample_rate / 1000;
    size_t channels = audio_channel_count_from_in_mask(config->channel_mask);
    size_t sample = audio_has_proportional_frames(config->format) ?
            audio_bytes_per_sample(config->format) : 4;

    return frames * channels * sample;
}

static int adev_init_check(const struct audio_hw_device *dev)
{
    return 0;
}

static int adev_set_voice_volume(struct audio_hw_device *dev, float volume)
{
    return -ENOSYS;
}

static int adev_set_master_volume(struct audio_hw_device *dev, float volume)
{
    return -ENOSYS;
}

static int adev_get_master_volume(struct audio_hw_device *dev, float *volume)
{
    return -ENOSYS;
}

static int adev_set_mode(struct audio_hw_device *dev, audio_mode_t mode)
{
    return 0;
}

static int adev_set_mic_mute(struct audio_hw_device *dev, bool state)
{
    struct rpi_audio_device *adev = (struct rpi_audio_device *)dev;

    pthread_mutex_lock(&adev->lock);
    adev->mic_mute = state;
    pthread_mutex_unlock(&adev->lock);
    return 0;
}

static int adev_get_mic_mute(const struct audio_hw_device *dev, bool *state)
{
    struct rpi_audio_device *adev = (struct rpi_audio_device *)dev;

    pthread_mutex_lock(&adev->lock);
    *state = adev->mic_mute;
    pthread_mutex_unlock(&adev->lock);
    return 0;
}

static int adev_set_parameters(struct audio_hw_device *dev, const char *kvpairs)
{
    return 0;
}

static char *adev_get_parameters(const struct audio_hw_device *dev, const char *keys)
{
    return strdup("");
}

static int adev_dump(const audio_hw_device_t *dev, int fd)
{
    return 0;
}

static int adev_close(hw_device_t *device)
{
    struct rpi_audio_device *adev = (struct rpi_audio_device *)device;

    pthread_mutex_destroy(&adev->lock);
    free(adev);
    return 0;
}

static int adev_open(const hw_module_t *module, const char *name, hw_device_t **device)
{
    struct rpi_audio_device *adev;

    if (strcmp(name, AUDIO_HARDWARE_INTERFACE) != 0)
        return -EINVAL;

    adev = calloc(1, sizeof(*adev));
    if (!adev)
        return -ENOMEM;
    pthread_mutex_init(&adev->lock, NULL);

    adev->device.common.tag = HARDWARE_DEVICE_TAG;
    adev->device.common.version = AUDIO_DEVICE_API_VERSION_2_0;
    adev->device.common.module = (struct hw_module_t *)module;
    adev->device.common.close = adev_close;

    adev->device.init_check = adev_init_check;
    adev->device.set_voice_volume = adev_set_voice_volume;
    adev->device.set_master_volume = adev_set_master_volume;
    adev->device.get_master_volume = adev_get_master_volume;
    adev->device.set_mode = adev_set_mode;
    adev->device.set_mic_mute = adev_set_mic_mute;
    adev->device.get_mic_mute = adev_get_mic_mute;
    adev->device.set_parameters = adev_set_parameters;
    adev->device.get_parameters = adev_get_parameters;
    adev->device.get_input_buffer_size = adev_get_input_buffer_size;
    adev->device.open_output_stream = adev_open_output_stream;
    adev->device.close_output_stream = adev_close_output_stream;
    adev->device.open_input_stream = adev_open_input_stream;
    adev->device.close_input_stream = adev_close_input_stream;
    adev->device.dump = adev_dump;

    *device = &adev->device.common;
    return 0;
}

static struct hw_module_methods_t hal_module_methods = {
    .open = adev_open,
};

struct audio_module HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = AUDIO_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = AUDIO_HARDWARE_MODULE_ID,
        .name = "Raspberry Pi audio HAL",
        .author = "Erica4fr",
        .methods = &hal_module_methods,
    },
};
