#pragma once

#include <cstdint>
#include <mutex>
#include <string>

struct ma_engine;
struct ma_sound;

struct AudioProbeInfo {
    double durationSeconds = 0.0;
    int sampleRate = 0;
    int bitsPerSample = 0;
    int channels = 0;
};

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool Init();
    void Shutdown();

    bool PlayFile(const std::string& utf8Path);
    bool RestartCurrent();
    void TogglePlayPause();
    void Pause();
    void Resume();
    void Stop();
    void SeekSeconds(double seconds);

    void SetVolume(float volume);
    float GetVolume() const;

    bool IsPlaying() const;
    bool HasActiveSound() const;
    double GetCurrentSeconds() const;
    double GetTotalSeconds() const;
    std::string GetCurrentFilePath() const;

    // Returns true once when a track reaches natural EOF (not triggered on manual Stop).
    bool ConsumeTrackEnded();

    // Lightweight metadata probe via miniaudio decoder (supports Unicode/Cyrillic paths).
    static bool ProbeAudioInfo(const std::string& utf8Path, AudioProbeInfo& outInfo);

private:
    void DestroyCurrentSoundLocked();

    mutable std::mutex mutex_;
    ma_engine* engine_ = nullptr;
    ma_sound* sound_ = nullptr;
    bool initialized_ = false;
    bool hasSound_ = false;
    bool isPlaying_ = false;
    bool suppressEndedCheck_ = false;
    float volume_ = 0.75f;
    double cachedDurationSeconds_ = 0.0;
    std::string currentFilePath_;
};
