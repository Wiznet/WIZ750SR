#ifndef DEVICEHANDLER_H_
#define DEVICEHANDLER_H_

#include <stdint.h>
#include "storageHandler.h"

/* Debug message enable */
//#define _FWUP_DEBUG_

/* Application Port */
#define DEVICE_SEGCP_PORT			50001	// Search Port (UDP Broadcast / TCP unicast)
#define DEVICE_FWUP_PORT			50002	// Firmware Update Port
#define DEVICE_DDNS_PORT			3030	// Not used

/* REMOTE Firmware update */
// HTTP Request: DEVICE_FWUP_DOMAIN + DEVICE_FWUP_BINPATH
// FWUP Domain array size / binpath array size depends on FWUP_DOMAIN_SIZE / FWUP_BINPATH_SIZE (ConfigData.h)
#define FWUP_SERVER_PORT			80
#define FWUP_SERVER_DOMAIN			"device.wizwiki.net"
#define FWUP_SERVER_BINPATH			"/wiz750sr/fw/W7500x_S2E_App.bin"

// HTTP Response: Status code
#define STATUS_HTTP_OK				200

/* W7500S2E Application flash memory map */
#define DEVICE_BOOT_SIZE					(28*1024)
#ifdef __USE_APPBACKUP_AREA__
	#define DEVICE_APP_SIZE						(50*1024)
#else
	#define DEVICE_APP_SIZE						(100*1024)
#endif

#define DEVICE_BOOT_ADDR					(FLASH_START_ADDR) // Boot: 28kB (Actually, 28kB - 256Byte(for interrupt vector copy))
#define	DEVICE_BOOT_BLOCKS					(7)  // not used

//#define DEVICE_APP_MAIN_ADDR				(DEVICE_BOOT_ADDR + (BLOCK_SIZE * DEVICE_BOOT_BLOCKS)) // App main: 50kB
// #define DEVICE_APP_MAIN_ADDR				(0x7000)
#define DEVICE_APP_MAIN_ADDR				(DEVICE_BOOT_ADDR + DEVICE_BOOT_SIZE)
#define	DEVICE_APP_MAIN_BLOCKS				(12) // not used
#define	DEVICE_APP_MAIN_REMAIN_SECTORS		(8)  // not used

//#define DEVICE_APP_BACKUP_ADDR				(DEVICE_APP_MAIN_ADDR + (BLOCK_SIZE * DEVICE_APP_MAIN_BLOCKS) + (SECT_SIZE * DEVICE_APP_MAIN_REMAIN_SECTORS)) // App backup: 50kB
// #define DEVICE_APP_BACKUP_ADDR			(0x13800)
#define DEVICE_APP_BACKUP_ADDR				(DEVICE_APP_MAIN_ADDR + DEVICE_APP_SIZE)
#define	DEVICE_APP_BACKUP_BLOCKS			(12) // not used
#define	DEVICE_APP_BACKUP_REMAIN_SECTORS	(8)  // not used

#define DEVICE_MAC_ADDR						(DAT0_START_ADDR)
#define DEVICE_CONFIG_ADDR					(DAT1_START_ADDR)


/* v1.5.0: App Valid Record
 * The last sector of the App area holds a record that the Boot writes only after a complete,
 * verified App upload. The Boot jumps to the App only when the record and the App image are valid.
 * The record sector is reserved, so the maximum App image size is DEVICE_APP_SIZE - 256 bytes.
 * Keep these values identical in S2E_App deviceHandler.h, the App linker setting and
 * tools/make_production_image.py. */
#ifdef __USE_APPBACKUP_AREA__
	#error "v1.5.0 App Valid Record supports the 100kB App layout only (__USE_APPBACKUP_AREA__ not supported)"
#endif
#define DEVICE_APP_VALID_REC_SIZE	(0x100)    												// 256 bytes
#define DEVICE_APP_VALID_REC_ADDR	(DEVICE_APP_MAIN_ADDR + DEVICE_APP_SIZE - DEVICE_APP_VALID_REC_SIZE)	// 0x1FF00
#define DEVICE_APP_VALID_MAGIC		(0x31565041UL)	// "APV1" (little-endian bytes 'A','P','V','1')
#define DEVICE_APP_MIN_SIZE			(0xE00)			// vector table + interrupt trampolines at App offset 0xD00 (0x7D00)
#define DEVICE_SRAM_START			(0x20000000UL)	// W7500x SRAM 16kB: valid initial stack pointer range
#define DEVICE_SRAM_END				(0x20004000UL)

/* Defines for firmware update */
#define DEVICE_FWUP_SIZE			(DEVICE_APP_SIZE - DEVICE_APP_VALID_REC_SIZE) // v1.5.0: 0x18F00 (99.75kB) MAX
#define DEVICE_FWUP_TIMEOUT			5000 // 5 secs.

#define DEVICE_FWUP_RET_SUCCESS		0x80
#define DEVICE_FWUP_RET_FAILED		0x40
#define DEVICE_FWUP_RET_PROGRESS	0x20
#define DEVICE_FWUP_RET_NONE		0x00

/* v1.5.0: App Valid Record check result (0 = valid) */
#define APP_VALID_OK				0
#define APP_VALID_ERR_MAGIC			1
#define APP_VALID_ERR_RECCRC		2
#define APP_VALID_ERR_SIZE			3
#define APP_VALID_ERR_VECTOR		4
#define APP_VALID_ERR_APPCRC		5

/* v1.5.0: fault injection points for internal power-loss tests only.
 * Build with __APP_VALID_FAULT_TEST__ = N to stop the Boot at point N (never in release builds). */
#define APP_VALID_FAULT_AFTER_REC_ERASE		1	// record sector erased, App not yet erased
#define APP_VALID_FAULT_MID_APP_ERASE		2	// part of the App area erased
#define APP_VALID_FAULT_BEFORE_MAGIC		3	// record fields written, magic not written
#define APP_VALID_FAULT_AFTER_MAGIC			4	// record complete
#define APP_VALID_FAULT_CORRUPT_READBACK	5	// simulate a flash write mismatch on the first chunk


void device_set_factory_default(void);
void device_socket_termination(void);
void device_reboot(void);

uint8_t device_firmware_update(teDATASTORAGE stype);

/* v1.5.0: App Valid Record */
uint32_t app_crc32_update(uint32_t crc, const uint8_t *data, uint32_t len);
uint8_t app_vector_check(uint32_t app_size);
uint8_t app_valid_check(void);
void app_valid_record_invalidate(void);

// function for timer
void device_timer_msec(void);

#endif /* DEVICEHANDLER_H_ */
