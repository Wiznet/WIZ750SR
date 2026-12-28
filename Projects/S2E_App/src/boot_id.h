/*
 * boot_id.h
 *
 * Boot identification block.
 * Boot images with the App CRC check keep this block in their read-only data.
 * App scans the Boot area (0x0000 - 0x6FFF) for the magic to tell
 * whether it runs on a Boot with the App CRC check. Older Boot images do not contain the magic.
 *
 * (A fixed address with __at was tried first; it breaks the automatic
 *  placement of the Boot image, so the block is located by search instead.)
 *
 * Shared by S2E_App and S2E_Boot (both have ..\S2E_App\src in the include path).
 */

#ifndef __BOOT_ID_H__
#define __BOOT_ID_H__

#include <stdint.h>

#define BOOT_ID_MAGIC       "WIZ750SR_BOOTID_"  /* 16 bytes, no NUL stored */
#define BOOT_ID_MAGIC_LEN   16
#define BOOT_ID_SCAN_START  0x00000100          /* after the vector table sector */
#define BOOT_ID_SCAN_END    0x00007000          /* end of the 28 KB Boot area */

typedef struct
{
    char    magic[BOOT_ID_MAGIC_LEN];
    uint8_t ver[3];                             /* major, minor, maintenance */
    uint8_t reserved[1];
} boot_id_t;

#endif /* __BOOT_ID_H__ */
