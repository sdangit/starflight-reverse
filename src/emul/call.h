#ifndef CALL_H
#define CALL_H

enum RETURNCODE {OK, ERROR, EXIT, INPUT, WAIT_RETRACE, SYSTEM_VIEW, INTERSTELLAR_VIEW, SURFACE_VIEW};
int KeyboardPending(void);
void Sf1Millisecond(void);
int Sf1FluxActive(void);
unsigned Sf1PlanetWords(void);

enum RETURNCODE Call(unsigned short addr, unsigned short bx);
enum RETURNCODE Step();
int InitEmulator(void);
extern unsigned char STARA[256000], STARB[362496];
extern int (*Sf1SaveComplete)(const unsigned char *, const unsigned char *);
void SaveSTARFLT();
void EnableDebug();
void EnableToolNames(void);
void PrintCStack();

void FillKeyboardBufferString(char *str);
void FillKeyboardBufferKey(unsigned short key);

#endif
