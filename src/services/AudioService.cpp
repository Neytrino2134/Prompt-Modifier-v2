#include "AudioService.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace Services {

AudioService& AudioService::instance() {
    static AudioService s_instance;
    return s_instance;
}

void AudioService::playSound(SoundEffect effect) {
    if (m_muted) return;

#ifdef _WIN32
    switch (effect) {
        case SoundEffect::TaskSuccess:
            PlaySoundW(L"SystemNotification", NULL, SND_ALIAS | SND_ASYNC | SND_NODEFAULT);
            break;
        case SoundEffect::TaskError:
            PlaySoundW(L"SystemHand", NULL, SND_ALIAS | SND_ASYNC | SND_NODEFAULT);
            break;
        case SoundEffect::NodeSpawn:
            PlaySoundW(L"SystemAsterisk", NULL, SND_ALIAS | SND_ASYNC | SND_NODEFAULT);
            break;
        case SoundEffect::WireConnect:
            MessageBeep(MB_OK);
            break;
        case SoundEffect::WireCut:
            MessageBeep(MB_ICONEXCLAMATION);
            break;
        case SoundEffect::ButtonClick:
        case SoundEffect::Capture:
            PlaySoundW(L"CCSelect", NULL, SND_ALIAS | SND_ASYNC | SND_NODEFAULT);
            break;
        default:
            break;
    }
#endif
}

} // namespace Services
