/* ILCE-7C FW 2.00 playback view IDs and library-relative offsets.
 * Adapted from @reproducepark's Gallery Touch at fd9ccbf242cd (PR #20).
 * Thumb function pointers include bit 0. */
#ifndef PLAYBACK_AF_FIRMWARE_H
#define PLAYBACK_AF_FIRMWARE_H
#define PA_PHOTO_ID            0xb8
#define PA_MOVIE_REC_ID        0x78
#define PA_BASE_FIRST_ID       0x9b
#define PA_BASE_LAST_ID        0x9f
#define PA_BASE_EXTRA_ID       0xbe

/* libObj.so */
#define PA_VIEW_MANAGER        0x1488fdc

/* viewUnified2.so */
#define PA_PB_FLAGS            0x0d2ea28
#define PA_MOVIE_FLAG          0x0d2e9d0
#define PA_MOVIE_MODE_BIT      0x800u
#define PA_EV_DIAL_BIT         0x8000u
#define PA_MR_LOAD_BITS        0x07000000u
#define PA_MOVIE_REC_VT        0x0b0a548
#define PA_MOVIE_REC_PB        0x019dfe5
#define PA_MOVIE_REC_SECONDARY 0x0b0a6fc
#define PA_PHOTO_VT            0x0b14698
#define PA_PHOTO_ACTIVE        0x0300809
#define PA_PHOTO_POSTER        0x03000f1
/* The still view records the quarter-turn sent to the playback model.
 * viewUnified2 + 0x3057c8 / 0x30584c store it, 0x305952 compares it. */
#define PA_PHOTO_TURN          0x16c

#endif
