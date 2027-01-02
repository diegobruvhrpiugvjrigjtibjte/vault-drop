/* The door between the core and the three interfaces. Plain C, so that Swift, C++ and Java can all use it. */
#ifndef VAULT_DROP_H
#define VAULT_DROP_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct VaultDrop VaultDrop;

/* Events arrive as JSON, on a thread of the core: take them to the main thread. */
typedef void (*vd_event)(const char* json, void* context);
/* Writes the text in the NFC form in a new block of memory made with malloc. May be NULL. */
typedef char* (*vd_normalize)(const char* text);

/* setup: JSON with data, cache, downloads, kind, server, origin, canChooseFolder */
VaultDrop* vd_start(const char* setup, vd_event event, void* context, vd_normalize normalize);
void vd_stop(VaultDrop*);
void vd_send(VaultDrop*, const char* command);

/* One picture of the sea. Returns the drawing orders; they are valid until the next call. */
const float* vd_frame(VaultDrop*, float width, float height, float bottom, int dark, int calm, size_t* count);
const char* vd_frame_text(VaultDrop*, int index);
/* The device under a point: its number, "me", or an empty text. Valid until the next call. */
const char* vd_at(VaultDrop*, float x, float y);
void vd_hover(VaultDrop*, const char* id);
/* Files held over the sea. Returns the device they would go to, or an empty text. */
const char* vd_hold(VaultDrop*, int on, float x, float y, int files);

/* An icon as drawing orders, in a square of the given size. */
const float* vd_icon(const char* name, float size, float r, float g, float b, size_t* count);
/* A short sound as a WAV file. */
const uint8_t* vd_sound(const char* kind, size_t* count);
#ifdef __cplusplus
}
#endif
#endif
