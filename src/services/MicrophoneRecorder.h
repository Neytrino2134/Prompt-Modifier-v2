#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <QByteArray>
#include <array>
namespace Services {
class MicrophoneRecorder {
    HWAVEIN device{};std::array<WAVEHDR,4> headers{};std::array<std::array<char,8000>,4> buffers{};QByteArray pcm;size_t next{};
public:
    ~MicrophoneRecorder(){stop();}
    bool active() const {return device!=nullptr;}
    bool start() {
        stop();pcm.clear();next=0;WAVEFORMATEX format{};format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=1;format.nSamplesPerSec=16000;format.wBitsPerSample=16;format.nBlockAlign=2;format.nAvgBytesPerSec=32000;
        if(waveInOpen(&device,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){device=nullptr;return false;}
        for(size_t i=0;i<headers.size();++i){headers[i]={};headers[i].lpData=buffers[i].data();headers[i].dwBufferLength=8000;if(waveInPrepareHeader(device,&headers[i],sizeof(WAVEHDR))!=MMSYSERR_NOERROR || waveInAddBuffer(device,&headers[i],sizeof(WAVEHDR))!=MMSYSERR_NOERROR){stop();return false;}}
        if(waveInStart(device)!=MMSYSERR_NOERROR){stop();return false;}return true;
    }
    void collect() {
        if(!device)return;
        for(size_t count=0;count<headers.size();++count) {
            auto& header=headers[next];if(!(header.dwFlags&WHDR_DONE))break;
            append(header);header.dwBytesRecorded=0;
            waveInAddBuffer(device,&header,sizeof(WAVEHDR));next=(next+1)%headers.size();
        }
    }
    QByteArray stop() {
        if(device){waveInStop(device);waveInReset(device);
            for(size_t i=0;i<headers.size();++i){auto& header=headers[(next+i)%headers.size()];if(header.dwFlags&WHDR_DONE)append(header);if(header.dwFlags&WHDR_PREPARED)waveInUnprepareHeader(device,&header,sizeof(WAVEHDR));}
            waveInClose(device);device=nullptr;
        }return pcm;
    }
private:
    void append(const WAVEHDR& header){const int available=3840000-int(pcm.size());if(available>0)pcm.append(header.lpData,qMin(available,int(header.dwBytesRecorded)));}
};
}
