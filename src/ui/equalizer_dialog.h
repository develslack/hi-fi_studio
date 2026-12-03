#ifndef EQUALIZER_DIALOG_H
#define EQUALIZER_DIALOG_H

#include <gtk/gtk.h>
#include "core/audio_engine.h"

typedef struct _EqualizerDialog EqualizerDialog;

EqualizerDialog *equalizer_dialog_create(GtkWindow *parent, AudioEngine *engine);
void             equalizer_dialog_show(EqualizerDialog *eq);
void             equalizer_dialog_free(EqualizerDialog *eq);

#endif /* EQUALIZER_DIALOG_H */
