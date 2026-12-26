#define MA_IMPLEMENTATION
#include "miniaudio.h"

#include "AudioEngine.h"
#include "Models.h"

#include <algorithm>

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() {
    Shutdown();
}

bool AudioEngine::Init() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (initialized_) return true;

    engine_ = new ma_engine();
    ma_engine_config cfg = ma_engine_config_init();
    if (ma_engine_init(&cfg, engine_) != MA_SUCCESS) {
        delete engine_;
        engine_ = nullptr;
        return false;
    }

    ma_engine_set_volume(engine_, volume_);
    initialized_ = true;
    return true;
}

void AudioEngine::Shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    DestroyCurrentSoundLocked();
    if (engine_) {
        ma_engine_uninit(engine_);
        delete engine_;
        engine_ = nullptr;
    }
    initialized_ = false;
}

void AudioEngine::DestroyCurrentSoundLocked() {
    suppressEndedCheck_ = true;
    if (sound_) {
        ma_sound_stop(sound_);
        ma_sound_uninit(sound_);
        delete sound_;
        sound_ = nullptr;
    }
    hasSound_ = false;
    isPlaying_ = false;
    cachedDurationSeconds_ = 0.0;
}

bool AudioEngine::PlayFile(const std::string& utf8Path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || !engine_ || utf8Path.empty()) {
        return false;
    }

    DestroyCurrentSoundLocked();

    const std::wstring widePath = TextUtil::Utf8ToWide(utf8Path);
    if (widePath.empty()) {
        return false;
    }

    auto* newSound = new ma_sound();
    const ma_uint32 flags = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION;
    if (ma_sound_init_from_file_w(engine_, widePath.c_str(), flags, nullptr, nullptr, newSound) != MA_SUCCESS) {
        delete newSound;
        return false;
    }

    ma_sound_set_volume(newSound, 1.0f);

    float lengthSeconds = 0.0f;
    if (ma_sound_get_length_in_seconds(newSound, &lengthSeconds) == MA_SUCCESS && lengthSeconds > 0.0f) {
        cachedDurationSeconds_ = static_cast<double>(lengthSeconds);
    } else {
        cachedDurationSeconds_ = 0.0;
    }

    if (ma_sound_start(newSound) != MA_SUCCESS) {
        ma_sound_uninit(newSound);
        delete newSound;
        return false;
    }

    sound_ = newSound;
    hasSound_ = true;
    isPlaying_ = true;
    suppressEndedCheck_ = false;
    currentFilePath_ = utf8Path;
    return true;
}

bool AudioEngine::RestartCurrent() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || !hasSound_ || !sound_) {
        return false;
    }

    suppressEndedCheck_ = true;
    ma_sound_stop(sound_);
    if (ma_sound_seek_to_pcm_frame(sound_, 0) != MA_SUCCESS) {
        suppressEndedCheck_ = false;
        return false;
    }
    if (ma_sound_start(sound_) != MA_SUCCESS) {
        suppressEndedCheck_ = false;
        return false;
    }

    isPlaying_ = true;
    suppressEndedCheck_ = false;
    return true;
}

void AudioEngine::TogglePlayPause() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hasSound_ || !sound_) return;

    if (isPlaying_) {
        ma_sound_stop(sound_);
        isPlaying_ = false;
    } else {
        if (ma_sound_at_end(sound_)) {
            ma_sound_seek_to_pcm_frame(sound_, 0);
        }
        ma_sound_start(sound_);
        isPlaying_ = true;
        suppressEndedCheck_ = false;
    }
}

void AudioEngine::Pause() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hasSound_ || !sound_ || !isPlaying_) return;
    ma_sound_stop(sound_);
    isPlaying_ = false;
}

void AudioEngine::Resume() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hasSound_ || !sound_ || isPlaying_) return;
    ma_sound_start(sound_);
    isPlaying_ = true;
    suppressEndedCheck_ = false;
}

void AudioEngine::Stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    DestroyCurrentSoundLocked();
    currentFilePath_.clear();
}

void AudioEngine::SeekSeconds(double seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hasSound_ || !sound_) return;

    const double clamped = std::clamp(seconds, 0.0, std::max(0.0, cachedDurationSeconds_));
    ma_uint32 sampleRate = 0;
    if (ma_sound_get_data_format(sound_, nullptr, nullptr, &sampleRate, nullptr, 0) == MA_SUCCESS && sampleRate > 0) {
        const ma_uint64 targetFrame = static_cast<ma_uint64>(clamped * static_cast<double>(sampleRate));
        suppressEndedCheck_ = true;
        ma_sound_seek_to_pcm_frame(sound_, targetFrame);
        suppressEndedCheck_ = false;
    }
}

void AudioEngine::SetVolume(float volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    volume_ = std::clamp(volume, 0.0f, 1.0f);
    if (initialized_ && engine_) {
        ma_engine_set_volume(engine_, volume_);
    }
}

float AudioEngine::GetVolume() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return volume_;
}

bool AudioEngine::IsPlaying() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return isPlaying_;
}

bool AudioEngine::HasActiveSound() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return hasSound_;
}

double AudioEngine::GetCurrentSeconds() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hasSound_ || !sound_) return 0.0;

    float cursorSeconds = 0.0f;
    if (ma_sound_get_cursor_in_seconds(sound_, &cursorSeconds) == MA_SUCCESS) {
        return std::max(0.0, static_cast<double>(cursorSeconds));
    }
    return 0.0;
}

double AudioEngine::GetTotalSeconds() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cachedDurationSeconds_;
}

std::string AudioEngine::GetCurrentFilePath() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return currentFilePath_;
}

bool AudioEngine::ConsumeTrackEnded() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hasSound_ || !sound_ || !isPlaying_ || suppressEndedCheck_) {
        return false;
    }

    if (ma_sound_at_end(sound_)) {
        isPlaying_ = false;
        return true;
    }

    return false;
}

bool AudioEngine::ProbeAudioInfo(const std::string& utf8Path, AudioProbeInfo& outInfo) {
    outInfo = {};
    const std::wstring widePath = TextUtil::Utf8ToWide(utf8Path);
    if (widePath.empty()) return false;

    ma_decoder decoder;
    ma_decoder_config cfg = ma_decoder_config_init_default();
    if (ma_decoder_init_file_w(widePath.c_str(), &cfg, &decoder) != MA_SUCCESS) {
        return false;
    }

    ma_format format = ma_format_unknown;
    ma_uint32 channels = 0;
    ma_uint32 sampleRate = 0;
    if (ma_decoder_get_data_format(&decoder, &format, &channels, &sampleRate, nullptr, 0) == MA_SUCCESS) {
        outInfo.sampleRate = static_cast<int>(sampleRate);
        outInfo.channels = static_cast<int>(channels);
        switch (format) {
            case ma_format_s16: outInfo.bitsPerSample = 16; break;
            case ma_format_s24: outInfo.bitsPerSample = 24; break;
            case ma_format_s32: outInfo.bitsPerSample = 32; break;
            case ma_format_f32: outInfo.bitsPerSample = 32; break;
            case ma_format_u8:  outInfo.bitsPerSample = 8;  break;
            default:            outInfo.bitsPerSample = 0;  break;
        }
    }

    ma_uint64 frameCount = 0;
    if (ma_decoder_get_length_in_pcm_frames(&decoder, &frameCount) == MA_SUCCESS && sampleRate > 0) {
        outInfo.durationSeconds = static_cast<double>(frameCount) / static_cast<double>(sampleRate);
    }

    ma_decoder_uninit(&decoder);
    return true;
}
