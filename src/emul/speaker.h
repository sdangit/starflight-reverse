#ifndef SPEAKER_H
#define SPEAKER_H

#include "guest_audio.h"
void SpeakerPosition(unsigned index, unsigned budget);
#ifdef SDL
void SpeakerInit(unsigned frames);
void SpeakerMillisecond(void);
void SpeakerEnable(int enabled);
void SpeakerTone(unsigned short divisor);
void SpeakerMusic(const unsigned char *segment);
#else
static inline void SpeakerEnable(int enabled) { (void)enabled; }
static inline void SpeakerTone(unsigned short divisor) { (void)divisor; }
static inline void SpeakerMusic(const unsigned char *segment) { (void)segment; }
#endif

#endif
