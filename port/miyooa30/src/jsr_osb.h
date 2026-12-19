#ifndef JSR_OSB_H
#define JSR_OSB_H
#include <stdint.h>
#include <stddef.h>

/* Read-only SOSB/SOSP one-shot banks (original Sega layout).
 * Format reference: psp_jgr_portable/psp/src/osb.c. */
typedef struct {
    const unsigned char *samples;
    uint32_t offset, length, loop_start, step;
    uint16_t control, pitch;
} OsbProgram;

typedef struct {
    OsbProgram program;
    uint32_t position, fraction;
    int active, sample, next, quant, loop_quant, loop_sample, loop_saved;
} OsbVoice;

int jsr_osb_program(const void *image, size_t size, unsigned index,
                    OsbProgram *out);
uint32_t jsr_osb_pitch_step(unsigned pitch);
int jsr_osb_adpcm(unsigned nibble, int previous, int *quant);
void jsr_osb_start(OsbVoice *v, const OsbProgram *p);
int jsr_osb_next(OsbVoice *v);

#endif
