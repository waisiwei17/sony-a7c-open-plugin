/* Relative virtual addresses for the original ILCE-7C FW 2.00.
 * Thumb function pointers include bit 0. Shared by C and assembly. */
#ifndef GALLERY_FIRMWARE_H
#define GALLERY_FIRMWARE_H

/* The native view table on 2.00 lacks the Privacy Notice entry.
 * Earlier IDs, including index and movie, stay at their original values. */
#define GT_PHOTO_ID           0xb8
#define GT_ZOOM_ID            0xdb
#define GT_VOLUME_ID          0xd2
#define GT_RATING_ID          0x8e
#define GT_ROTATE_ID          0xa0
#define GT_PROTECT_ID         0x8c
#define GT_PROTECT_GRID_ID    0x8a
#define GT_BASE_FIRST_ID      0x9b
#define GT_BASE_LAST_ID       0x9f
#define GT_BASE_EXTRA_ID      0xbe

/* libObj.so */
#define GT_DISPATCH           0x061cdb4
#define GT_QUEUE_GET          0x061cb1c
#define GT_CALIBRATED         0x08bb3b4
#define GT_MOUSE_HANDLERS     0x13adfd8
#define GT_QUEUE_DEPTH        0x1453830
#define GT_WIDGET_SYSTEM      0x1453858
#define GT_VIEW_MANAGER       0x1488fdc
#define GT_EVENT_MANAGER      0x1488ea0
#define GT_WIDGET_RETURN      0x089f462
#define GT_WAKE               0x089b359
#define GT_ALLOC_ARM          0x01084d4
#define GT_EVENT_NEW          0x0898b11
#define GT_EVENT_PUSH         0x089a0bd
#define GT_LOOKUP             0x040c705
#define GT_SET_DISP           0x0433f45
#define GT_CLOCK              0x0677269

/* viewUnified2.so */
#define GT_PB_FLAGS           0x0d2ea28
#define GT_MOVIE_FLAG         0x0d2e9d0
#define GT_SPECIAL_FLAG       0x0d2e9e8
#define GT_PHOTO_VT           0x0b14698
#define GT_PHOTO_ACTIVE       0x0300809
#define GT_PHOTO_POSTER       0x03000f1
#define GT_PHOTO_EMPTY        0x02feba9
#define GT_PHOTO_CHILD        0x0301c01
#define GT_ZOOM_VT            0x0b81658
#define GT_ZOOM_HANDLER       0x08637fd
#define GT_ZOOM_SECONDARY     0x0b817e8
#define GT_GET_FOCUS          0x049a31d
#define GT_SET_FOCUS          0x049a303
#define GT_INDEX_CAST         0x07f27a9
#define GT_INDEX_ROWS         0x07f2bf1
#define GT_INDEX_COLS         0x07f2c01
#define GT_SLOT_TO_FOCUS      0x07f2f41
#define GT_FOCUS_TO_SLOT      0x07f2e99
#define GT_FOOTER_CAST        0x07df335
#define GT_TOUCH_SETTING      0x05568e1
#define GT_TOUCH_POS_VT       0x0b727a8
#define GT_TOUCH_POSITION     0x08056c5

/* viewUnified3.so */
#define GT_VIEW3_METHOD       0x00282db
#define GT_EMPTY_VT           0x00ddd68
#define GT_EMPTY_HANDLER      0x005920d
#define GT_EMPTY_SECONDARY    0x00ddef8
#define GT_ROTATE_VT          0x00dc468
#define GT_ROTATE_HANDLER     0x00420e1
#define GT_ROTATE_SECONDARY   0x00dc5f8
#define GT_MOVIE_VT           0x00dd688
#define GT_MOVIE_TRANSPORT    0x00510ad
#define GT_MOVIE_CONTROLS     0x0052799
#define GT_MOVIE_SECONDARY    0x00dd818
#define GT_VOLUME_VT          0x00df148
#define GT_VOLUME_HANDLER     0x006c719
#define GT_VOLUME_SECONDARY   0x00df2d8
#define GT_INDEX_VT           0x00dc900
#define GT_FOLDER_VT          0x00dbf10
#define GT_INDEX_HANDLER      0x00482e1
#define GT_FOLDER_HANDLER     0x003c945
#define GT_INDEX_SECONDARY    0x00dca90
#define GT_FOLDER_SECONDARY   0x00dc0a0
#define GT_INDEX_REFRESH      0x004cbe5
#define GT_EMPTY_DOWN         0x005ac31
#define GT_EMPTY_UP           0x005ab7d
#define GT_FOLDER_DOWN        0x003ffc1
#define GT_FOLDER_UP          0x0040255
#define GT_TRANSPORT_RIGHT    0x00578e5
#define GT_TRANSPORT_LEFT     0x00579e1

/* viewUnified5.so */
#define GT_VIEW5_METHOD       0x001bd8b
#define GT_RATING_VT          0x00b78a8
#define GT_RATING_HANDLER     0x005ad05
#define GT_RATING_EDIT        0x005b1e5
#define GT_RATING_SECONDARY   0x00b7a38
#define GT_PROTECT_GRID_VT    0x00b65c0
#define GT_PROTECT_VT         0x00b6fc8
#define GT_MARK_GRID          0x00452e9
#define GT_MARK_PHOTO         0x0052421
#define GT_GRID_SECONDARY     0x00b6750
#define GT_MARK_SECONDARY     0x00b7158
#define GT_PROTECT_REFRESH    0x004d37d
#define GT_PROTECT_UPDATE     0x004b8fd

/* RLC1 reference bases only. The v1.0 SD loader rebases these five words
 * and each guarded hook on scan. See reference_layout_200.txt. */
#define GT_REF_OBJ  0x20000000
#define GT_REF_VIEW 0x155e6000

#endif
