#pragma once

#include <string>

namespace Services {

enum class SoundEffect {
    TaskSuccess,
    TaskError,
    NodeSpawn,
    WireConnect,
    WireCut,
    ButtonClick,
    Capture
};

class AudioService {
public:
    static AudioService& instance();

    void playSound(SoundEffect effect);
    void setMuted(bool muted) { m_muted = muted; }
    bool isMuted() const { return m_muted; }

    void setVolume(int volume) { m_volume = volume; }
    int getVolume() const { return m_volume; }

private:
    AudioService() = default;
    ~AudioService() = default;

    bool m_muted{false};
    int m_volume{80};
};

} // namespace Services
