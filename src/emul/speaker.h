#ifndef SPEAKER_H
#define SPEAKER_H

enum { MUSIC_SIZE = 0x320 }; // HIMUS copies this many bytes into MUSSEG.
#ifdef SDL
void SpeakerInit(void);
void SpeakerEnable(int enabled);
void SpeakerTone(unsigned short divisor);
void SpeakerMusic(const unsigned char *segment);
#else
static inline void SpeakerEnable(int enabled) { (void)enabled; }
static inline void SpeakerTone(unsigned short divisor) { (void)divisor; }
static inline void SpeakerMusic(const unsigned char *segment) { (void)segment; }
#endif

#endif
