
#include <string.h>
#include "common.h"
#include "W7500x_board.h"
#include "ConfigData.h"
#include "wizchip_conf.h"
#include "W7500x_wztoe.h"
#include "socket.h"
#include "segcp.h"
#include "flashHandler.h"
#include "storageHandler.h"
#include "deviceHandler.h"
#include "timerHandler.h"

uint16_t get_firmware_from_network(uint8_t sock, uint8_t * buf);
void reset_fw_update_timer(void);


uint8_t enable_fw_update_timer = SEGCP_DISABLE;
volatile uint16_t fw_update_time = 0;
uint8_t flag_fw_update_timeout = SEGCP_DISABLE;
	
uint8_t enable_fw_from_network_timer = SEGCP_DISABLE;
volatile uint16_t fw_from_network_time = 0;
uint8_t flag_fw_from_network_timeout = SEGCP_DISABLE;

extern uint8_t g_recv_buf[DATA_BUF_SIZE];

/* ------------------------------------------------------------------------------------------------
 * v1.5.0: App Valid Record
 *  - Stored in the last sector of the App area (DEVICE_APP_VALID_REC_ADDR, 0x1FF00).
 *  - Written by the Boot only after a complete upload whose flash contents were read back and
 *    matched the received data. The magic word is written last.
 *  - The Boot jumps to the App only if magic, record CRC, size, vectors and App CRC are all valid.
 *  - The CRC32 detects incomplete or corrupted App images. It is NOT a signature and does not prove
 *    that the image is genuine firmware for this product.
 * ------------------------------------------------------------------------------------------------ */
typedef struct {
	uint32_t magic;		// DEVICE_APP_VALID_MAGIC, written last
	uint32_t app_size;	// App image size in bytes
	uint32_t app_crc;	// CRC32 of the App area [DEVICE_APP_MAIN_ADDR, + app_size)
	uint32_t rec_crc;	// CRC32 of magic, app_size and app_crc
} app_valid_rec_t;

#define APP_VALID_REC_CRC_LEN	(12)

#ifdef __APP_VALID_FAULT_TEST__
	#warning "INTERNAL TEST BUILD: App Valid Record fault injection enabled - never release"
	#define APP_VALID_FAULT(n)	do { if((n) == (__APP_VALID_FAULT_TEST__)) { printf(" > APPVALID:FAULT_TEST:%d - halted, power-cycle now\r\n", (n)); while(1); } } while(0)
#else
	#define APP_VALID_FAULT(n)
#endif

/* CRC-32 (IEEE 802.3, reflected 0xEDB88320, init/xorout 0xFFFFFFFF) - same result as zlib.crc32() */
static const uint32_t app_crc32_tab[256] = {
	0x00000000U, 0x77073096U, 0xEE0E612CU, 0x990951BAU, 0x076DC419U, 0x706AF48FU, 0xE963A535U, 0x9E6495A3U,
	0x0EDB8832U, 0x79DCB8A4U, 0xE0D5E91EU, 0x97D2D988U, 0x09B64C2BU, 0x7EB17CBDU, 0xE7B82D07U, 0x90BF1D91U,
	0x1DB71064U, 0x6AB020F2U, 0xF3B97148U, 0x84BE41DEU, 0x1ADAD47DU, 0x6DDDE4EBU, 0xF4D4B551U, 0x83D385C7U,
	0x136C9856U, 0x646BA8C0U, 0xFD62F97AU, 0x8A65C9ECU, 0x14015C4FU, 0x63066CD9U, 0xFA0F3D63U, 0x8D080DF5U,
	0x3B6E20C8U, 0x4C69105EU, 0xD56041E4U, 0xA2677172U, 0x3C03E4D1U, 0x4B04D447U, 0xD20D85FDU, 0xA50AB56BU,
	0x35B5A8FAU, 0x42B2986CU, 0xDBBBC9D6U, 0xACBCF940U, 0x32D86CE3U, 0x45DF5C75U, 0xDCD60DCFU, 0xABD13D59U,
	0x26D930ACU, 0x51DE003AU, 0xC8D75180U, 0xBFD06116U, 0x21B4F4B5U, 0x56B3C423U, 0xCFBA9599U, 0xB8BDA50FU,
	0x2802B89EU, 0x5F058808U, 0xC60CD9B2U, 0xB10BE924U, 0x2F6F7C87U, 0x58684C11U, 0xC1611DABU, 0xB6662D3DU,
	0x76DC4190U, 0x01DB7106U, 0x98D220BCU, 0xEFD5102AU, 0x71B18589U, 0x06B6B51FU, 0x9FBFE4A5U, 0xE8B8D433U,
	0x7807C9A2U, 0x0F00F934U, 0x9609A88EU, 0xE10E9818U, 0x7F6A0DBBU, 0x086D3D2DU, 0x91646C97U, 0xE6635C01U,
	0x6B6B51F4U, 0x1C6C6162U, 0x856530D8U, 0xF262004EU, 0x6C0695EDU, 0x1B01A57BU, 0x8208F4C1U, 0xF50FC457U,
	0x65B0D9C6U, 0x12B7E950U, 0x8BBEB8EAU, 0xFCB9887CU, 0x62DD1DDFU, 0x15DA2D49U, 0x8CD37CF3U, 0xFBD44C65U,
	0x4DB26158U, 0x3AB551CEU, 0xA3BC0074U, 0xD4BB30E2U, 0x4ADFA541U, 0x3DD895D7U, 0xA4D1C46DU, 0xD3D6F4FBU,
	0x4369E96AU, 0x346ED9FCU, 0xAD678846U, 0xDA60B8D0U, 0x44042D73U, 0x33031DE5U, 0xAA0A4C5FU, 0xDD0D7CC9U,
	0x5005713CU, 0x270241AAU, 0xBE0B1010U, 0xC90C2086U, 0x5768B525U, 0x206F85B3U, 0xB966D409U, 0xCE61E49FU,
	0x5EDEF90EU, 0x29D9C998U, 0xB0D09822U, 0xC7D7A8B4U, 0x59B33D17U, 0x2EB40D81U, 0xB7BD5C3BU, 0xC0BA6CADU,
	0xEDB88320U, 0x9ABFB3B6U, 0x03B6E20CU, 0x74B1D29AU, 0xEAD54739U, 0x9DD277AFU, 0x04DB2615U, 0x73DC1683U,
	0xE3630B12U, 0x94643B84U, 0x0D6D6A3EU, 0x7A6A5AA8U, 0xE40ECF0BU, 0x9309FF9DU, 0x0A00AE27U, 0x7D079EB1U,
	0xF00F9344U, 0x8708A3D2U, 0x1E01F268U, 0x6906C2FEU, 0xF762575DU, 0x806567CBU, 0x196C3671U, 0x6E6B06E7U,
	0xFED41B76U, 0x89D32BE0U, 0x10DA7A5AU, 0x67DD4ACCU, 0xF9B9DF6FU, 0x8EBEEFF9U, 0x17B7BE43U, 0x60B08ED5U,
	0xD6D6A3E8U, 0xA1D1937EU, 0x38D8C2C4U, 0x4FDFF252U, 0xD1BB67F1U, 0xA6BC5767U, 0x3FB506DDU, 0x48B2364BU,
	0xD80D2BDAU, 0xAF0A1B4CU, 0x36034AF6U, 0x41047A60U, 0xDF60EFC3U, 0xA867DF55U, 0x316E8EEFU, 0x4669BE79U,
	0xCB61B38CU, 0xBC66831AU, 0x256FD2A0U, 0x5268E236U, 0xCC0C7795U, 0xBB0B4703U, 0x220216B9U, 0x5505262FU,
	0xC5BA3BBEU, 0xB2BD0B28U, 0x2BB45A92U, 0x5CB36A04U, 0xC2D7FFA7U, 0xB5D0CF31U, 0x2CD99E8BU, 0x5BDEAE1DU,
	0x9B64C2B0U, 0xEC63F226U, 0x756AA39CU, 0x026D930AU, 0x9C0906A9U, 0xEB0E363FU, 0x72076785U, 0x05005713U,
	0x95BF4A82U, 0xE2B87A14U, 0x7BB12BAEU, 0x0CB61B38U, 0x92D28E9BU, 0xE5D5BE0DU, 0x7CDCEFB7U, 0x0BDBDF21U,
	0x86D3D2D4U, 0xF1D4E242U, 0x68DDB3F8U, 0x1FDA836EU, 0x81BE16CDU, 0xF6B9265BU, 0x6FB077E1U, 0x18B74777U,
	0x88085AE6U, 0xFF0F6A70U, 0x66063BCAU, 0x11010B5CU, 0x8F659EFFU, 0xF862AE69U, 0x616BFFD3U, 0x166CCF45U,
	0xA00AE278U, 0xD70DD2EEU, 0x4E048354U, 0x3903B3C2U, 0xA7672661U, 0xD06016F7U, 0x4969474DU, 0x3E6E77DBU,
	0xAED16A4AU, 0xD9D65ADCU, 0x40DF0B66U, 0x37D83BF0U, 0xA9BCAE53U, 0xDEBB9EC5U, 0x47B2CF7FU, 0x30B5FFE9U,
	0xBDBDF21CU, 0xCABAC28AU, 0x53B39330U, 0x24B4A3A6U, 0xBAD03605U, 0xCDD70693U, 0x54DE5729U, 0x23D967BFU,
	0xB3667A2EU, 0xC4614AB8U, 0x5D681B02U, 0x2A6F2B94U, 0xB40BBE37U, 0xC30C8EA1U, 0x5A05DF1BU, 0x2D02EF8DU
};

uint32_t app_crc32_update(uint32_t crc, const uint8_t *data, uint32_t len)
{
	crc = ~crc;
	while(len--) crc = app_crc32_tab[(crc ^ *data++) & 0xFFU] ^ (crc >> 8);
	return ~crc;
}

/* Executability check of the App image in flash: size range, initial SP, Reset handler */
uint8_t app_vector_check(uint32_t app_size)
{
	uint32_t sp  = *(volatile const uint32_t *)(DEVICE_APP_MAIN_ADDR);
	uint32_t rst = *(volatile const uint32_t *)(DEVICE_APP_MAIN_ADDR + 4);
	uint32_t rst_addr = rst & ~1UL;

	if((app_size < DEVICE_APP_MIN_SIZE) || (app_size > DEVICE_FWUP_SIZE)) return APP_VALID_ERR_SIZE;

	// Initial stack pointer: inside SRAM (full-descending stack, so the top address itself is allowed), 8-byte aligned
	if((sp <= DEVICE_SRAM_START) || (sp > DEVICE_SRAM_END) || ((sp & 0x7UL) != 0)) return APP_VALID_ERR_VECTOR;

	// Reset handler: Thumb address inside the App image (a Boot image points below DEVICE_APP_MAIN_ADDR)
	if((rst & 1UL) == 0) return APP_VALID_ERR_VECTOR;
	if((rst_addr < (DEVICE_APP_MAIN_ADDR + 8)) || (rst_addr >= (DEVICE_APP_MAIN_ADDR + app_size))) return APP_VALID_ERR_VECTOR;

	return APP_VALID_OK;
}

uint8_t app_valid_check(void)
{
	const app_valid_rec_t *rec = (const app_valid_rec_t *)DEVICE_APP_VALID_REC_ADDR;
	uint8_t ret;

	if(rec->magic != DEVICE_APP_VALID_MAGIC) return APP_VALID_ERR_MAGIC;
	if(app_crc32_update(0, (const uint8_t *)rec, APP_VALID_REC_CRC_LEN) != rec->rec_crc) return APP_VALID_ERR_RECCRC;

	ret = app_vector_check(rec->app_size);
	if(ret != APP_VALID_OK) return ret;

	if(app_crc32_update(0, (const uint8_t *)DEVICE_APP_MAIN_ADDR, rec->app_size) != rec->app_crc) return APP_VALID_ERR_APPCRC;

	return APP_VALID_OK;
}

void app_valid_record_invalidate(void)
{
	erase_flash_sector(DEVICE_APP_VALID_REC_ADDR);
}

/* Returns 1 when the record was written and read back correctly */
static uint8_t app_valid_record_write(uint32_t app_size, uint32_t app_crc)
{
	app_valid_rec_t rec;

	rec.magic = DEVICE_APP_VALID_MAGIC;
	rec.app_size = app_size;
	rec.app_crc = app_crc;
	rec.rec_crc = app_crc32_update(0, (const uint8_t *)&rec, APP_VALID_REC_CRC_LEN);

	// 1) size, App CRC and record CRC; 2) magic last (the sector was erased at upload start)
	write_flash(DEVICE_APP_VALID_REC_ADDR + 4, (uint8_t *)&rec.app_size, sizeof(rec) - 4);
	APP_VALID_FAULT(APP_VALID_FAULT_BEFORE_MAGIC);
	write_flash(DEVICE_APP_VALID_REC_ADDR, (uint8_t *)&rec.magic, 4);

	if(memcmp((const void *)DEVICE_APP_VALID_REC_ADDR, &rec, sizeof(rec)) != 0) return 0;

#ifdef __APP_VALID_FAULT_TEST__
	{
		const uint32_t *r = (const uint32_t *)DEVICE_APP_VALID_REC_ADDR;
		printf(" > APPVALID:RECORD_READBACK - %08lX %08lX %08lX %08lX\r\n",
			(unsigned long)r[0], (unsigned long)r[1], (unsigned long)r[2], (unsigned long)r[3]);
	}
#endif
	APP_VALID_FAULT(APP_VALID_FAULT_AFTER_MAGIC);

	return 1;
}


void device_set_factory_default(void)
{
	//DevConfig *dev_config = get_DevConfig_pointer();
	
	set_DevConfig_to_factory_value();
	save_DevConfig_to_storage();
	
	//write_storage(STORAGE_CONFIG, &dev_config, sizeof(DevConfig));
}


void device_socket_termination(void)
{
	uint8_t sock_state = getSn_SR(SEGCP_TCP_SOCK);
	if((sock_state == SOCK_ESTABLISHED) || (sock_state == SOCK_CLOSE_WAIT)) disconnect(SEGCP_TCP_SOCK);
	else close(SEGCP_TCP_SOCK);
	
	close(SEGCP_UDP_SOCK);
}


void device_reboot(void)
{
	device_socket_termination();
	
	NVIC_SystemReset();
	while(1);
}



#ifdef __USE_APPBACKUP_AREA__ // 50kB App + 50kB App-backup mode

	// if(stype == STORAGE_APP_BACKUP)	>>> Config tool -> STORAGE_APP_BACKUP (App, network to flash update)
	// if(stype == STORAGE_APP_MAIN) 	>>> STORAGE_APP_BACKUP -> STORAGE_APP_MAIN (Boot, flash to flash update)

uint8_t device_firmware_update(teDATASTORAGE stype)
{
	struct __firmware_update *fwupdate = (struct __firmware_update *)&(get_DevConfig_pointer()->firmware_update);
	struct __serial_info *serial = (struct __serial_info *)&(get_DevConfig_pointer()->serial_info);
	
	uint8_t ret = DEVICE_FWUP_RET_PROGRESS; // No Meaning, [Firmware update process] have to work as blocking function.
	uint16_t len = 0;
	uint16_t recv_len = 0;
	uint16_t write_len = 0;
	static uint32_t write_fw_len;
	
	teDATASTORAGE src_storage;
	uint32_t src_storage_addr, target_storage_addr;
#ifdef _FWUP_DEBUG_
	uint8_t update_cnt = 0;
#endif
	if(fwupdate->fwup_flag == SEGCP_DISABLE)	return DEVICE_FWUP_RET_FAILED;
	if((fwupdate->fwup_size == 0) || (fwupdate->fwup_size > DEVICE_FWUP_SIZE))
	{
		if(serial->serial_debug_en == SEGCP_ENABLE)
		{
			printf(" > SEGCP:FW_UPDATE:FAILED - Invalid firmware size: %d bytes (Firmware size must be within %d bytes)\r\n", fwupdate->fwup_size, DEVICE_FWUP_SIZE);
		}

		return DEVICE_FWUP_RET_FAILED;
	}
	
	// App, FW update from Network (ethernet) to Flash memory (backup area)
	if(stype == NETWORK_APP_BACKUP)
	{
		if(serial->serial_debug_en == SEGCP_ENABLE)
		{
			printf(" > SEGCP:FW_UPDATE:NETWORK - Firmware size: [%d] bytes\r\n", fwupdate->fwup_size);
		}

		write_fw_len = 0;
		erase_storage(STORAGE_APP_BACKUP); // Erase application backup blocks
		
		// init firmware update timer
		enable_fw_update_timer = SEGCP_ENABLE;
		
		do 
		{
/////////////////////////////////////////////////////////////////////////////////////////////////////////
			recv_len = get_firmware_from_network(SOCK_FWUPDATE, g_recv_buf);
			
			if(recv_len > 0)
			{
				write_len = write_storage(STORAGE_APP_BACKUP, (DEVICE_APP_BACKUP_ADDR + write_fw_len), g_recv_buf, recv_len);
				write_fw_len += write_len;
				fw_update_time = 0; // Reset fw update timeout counter
			}
/////////////////////////////////////////////////////////////////////////////////////////////////////////
			
			// Firmware update failed: Timeout occurred
			if(flag_fw_update_timeout == SEGCP_ENABLE)
			{
				if(serial->serial_debug_en == SEGCP_ENABLE) printf(" > SEGCP:FW_UPDATE:FAILED - Firmware update timeout\r\n");
				ret = DEVICE_FWUP_RET_FAILED;
				break;
			}
			
			// Firmware update failed: timeout occurred at get_firmware_from_network() function
			if(flag_fw_from_network_timeout == SEGCP_ENABLE)
			{
				if(serial->serial_debug_en == SEGCP_ENABLE) printf(" > SEGCP:FW_UPDATE:FAILED - Network download timeout\r\n");
				ret = DEVICE_FWUP_RET_FAILED;
				break;
			}
			
		} while(write_fw_len < fwupdate->fwup_size);
	}
	// Boot, FW update from Flash memory (backup area) to Flash memory (main application area)
	// Boot, FW update from Flash memory (main application area) to Flash memory (backup area)
	else if((stype == STORAGE_APP_MAIN) || (stype == STORAGE_APP_BACKUP)) // Run this code in the boot area only, stype means target storage
	{
		// init target / source flash area
		if(stype == STORAGE_APP_MAIN)
		{
			src_storage = STORAGE_APP_BACKUP;
			src_storage_addr = DEVICE_APP_BACKUP_ADDR;
			target_storage_addr = DEVICE_APP_MAIN_ADDR;
		}
		else
		{
			src_storage = STORAGE_APP_MAIN;
			src_storage_addr = DEVICE_APP_MAIN_ADDR;
			target_storage_addr = DEVICE_APP_BACKUP_ADDR;
		}
		
		if(serial->serial_debug_en == SEGCP_ENABLE)
		{
			printf(" > SEGCP:FW_UPDATE:FLASH-to-FLASH - Firmware size: [%d] bytes\r\n", fwupdate->fwup_size);
		}
		write_fw_len = 0; // Variable for calculate Full firmware size
		erase_storage(stype); // Erase targer storage blocks
		len = DATA_BUF_SIZE;
		
		// init firmware update timer
		enable_fw_update_timer = SEGCP_ENABLE;
		
		do 
		{
			// Timeout occurred
			if(flag_fw_update_timeout == SEGCP_ENABLE)
			{
				if(serial->serial_debug_en == SEGCP_ENABLE)
				{
					printf(" > SEGCP:FW_UPDATE:FAILED - Firmware update timeout\r\n");
				}
				ret = DEVICE_FWUP_RET_FAILED;
				break;
			}
/////////////////////////////////////////////////////////////////////////////////////////////////////////
			if((write_fw_len + DATA_BUF_SIZE) > fwupdate->fwup_size) len = fwupdate->fwup_size - write_fw_len;
			
			recv_len = read_storage(src_storage, (src_storage_addr + write_fw_len), g_recv_buf, len);
#ifdef _FWUP_DEBUG_
			printf(" > SEGCP:FW_READ_LEN - %d bytes [start: 0x%x] [end: 0x%x]\r\n",recv_len, (src_storage_addr + write_fw_len), (src_storage_addr + write_fw_len + recv_len - 1));
#endif
			if(recv_len > 0)
			{
				write_len = write_storage(stype, (target_storage_addr + write_fw_len), g_recv_buf, recv_len);
#ifdef _FWUP_DEBUG_
				printf(" > SEGCP:FW_WRITE_LEN - %d bytes [start: 0x%x] [end: 0x%x]\r\n",write_len, (target_storage_addr + write_fw_len), (target_storage_addr + write_fw_len + write_len - 1));
#endif				
				write_fw_len += write_len;
				fw_update_time = 0; // Reset fw update timeout counter
			}
#ifdef _FWUP_DEBUG_
			printf(" > SEGCP:FW_UPDATE:UPDATE[%.2d] - %d / %d bytes\r\n", update_cnt++, write_fw_len, fwupdate->fwup_size);
#endif
/////////////////////////////////////////////////////////////////////////////////////////////////////////
			
			Time_Counter();
		} while(write_fw_len < fwupdate->fwup_size);
#ifdef _FWUP_DEBUG_
		printf(" > SEGCP:FW_UPDATE:FLASH-to-FLASH - UPDATE END | [%d] bytes\r\n", write_fw_len);
#endif
	}
	else
	{
		ret = DEVICE_FWUP_RET_FAILED;
	}
	
	// shared code
	if(write_fw_len == fwupdate->fwup_size)
	{
		if(serial->serial_debug_en == SEGCP_ENABLE)
		{
			printf(" > SEGCP:FW_UPDATE:SUCCESS - %d / %d bytes\r\n", write_fw_len, fwupdate->fwup_size);
		}
		ret = DEVICE_FWUP_RET_SUCCESS;
	}
	
	reset_fw_update_timer();
	
	return ret;
}

#else // 100kB App mode

uint8_t device_firmware_update(teDATASTORAGE stype)
{
	struct __firmware_update *fwupdate = (struct __firmware_update *)&(get_DevConfig_pointer()->firmware_update);
	struct __serial_info *serial = (struct __serial_info *)&(get_DevConfig_pointer()->serial_info);
	
	uint8_t ret = DEVICE_FWUP_RET_PROGRESS; // No Meaning, [Firmware update process] have to work as blocking function.
	//uint16_t len = 0;
	uint16_t recv_len = 0;
	uint16_t write_len = 0;
	static uint32_t write_fw_len;
	uint32_t recv_crc = 0; // v1.5.0: CRC32 of the received data
	uint32_t flash_crc;
	uint8_t vret;
	
	//teDATASTORAGE src_storage;
	//uint32_t src_storage_addr, target_storage_addr;
//#ifdef _FWUP_DEBUG_
	//uint8_t update_cnt = 0;
//#endif
	if(fwupdate->fwup_flag == SEGCP_DISABLE)	return DEVICE_FWUP_RET_FAILED;
	if((fwupdate->fwup_size == 0) || (fwupdate->fwup_size > DEVICE_FWUP_SIZE))
	{
		if(serial->serial_debug_en == SEGCP_ENABLE)
		{
			printf(" > SEGCP:FW_UPDATE:FAILED - Invalid firmware size: %d bytes (Firmware size must be within %d bytes)\r\n", fwupdate->fwup_size, DEVICE_FWUP_SIZE);
		}

		return DEVICE_FWUP_RET_FAILED;
	}
	
	// App, FW update from Network (ethernet) to Flash memory (backup area)
	if(stype == STORAGE_APP_MAIN)
	{
		if(serial->serial_debug_en == SEGCP_ENABLE)
		{
			printf(" > SEGCP:FW_UPDATE:NETWORK - Firmware size: [%d] bytes\r\n", fwupdate->fwup_size);
		}

		write_fw_len = 0;
		
		// init firmware update timer
		enable_fw_update_timer = SEGCP_ENABLE;
		
		do 
		{
/////////////////////////////////////////////////////////////////////////////////////////////////////////
			recv_len = get_firmware_from_network(SOCK_FWUPDATE, g_recv_buf);
			
			if(recv_len > 0)
			{
				write_len = write_storage(STORAGE_APP_MAIN, (DEVICE_APP_MAIN_ADDR + write_fw_len), g_recv_buf, recv_len);
#if defined(__APP_VALID_FAULT_TEST__) && (__APP_VALID_FAULT_TEST__ == APP_VALID_FAULT_CORRUPT_READBACK)
				if(write_fw_len == 0) g_recv_buf[0] ^= 0xFF; // simulate: flash content differs from the received data
#endif
				// v1.5.0: read back and compare with the received data before accepting the chunk
				if((write_len != recv_len) || (memcmp((const void *)(DEVICE_APP_MAIN_ADDR + write_fw_len), g_recv_buf, recv_len) != 0))
				{
					if(serial->serial_debug_en == SEGCP_ENABLE) printf(" > SEGCP:FW_UPDATE:FAILED - Flash verify error at offset %d\r\n", write_fw_len);
					ret = DEVICE_FWUP_RET_FAILED;
					break;
				}
				recv_crc = app_crc32_update(recv_crc, g_recv_buf, recv_len);
				write_fw_len += write_len;
				fw_update_time = 0; // Reset fw update timeout counter
			}
/////////////////////////////////////////////////////////////////////////////////////////////////////////
			
			// Firmware update failed: Timeout occurred
			if(flag_fw_update_timeout == SEGCP_ENABLE)
			{
				if(serial->serial_debug_en == SEGCP_ENABLE) printf(" > SEGCP:FW_UPDATE:FAILED - Firmware update timeout\r\n");
				ret = DEVICE_FWUP_RET_FAILED;
				break;
			}
			
			// Firmware update failed: timeout occurred at get_firmware_from_network() function
			if(flag_fw_from_network_timeout == SEGCP_ENABLE)
			{
				if(serial->serial_debug_en == SEGCP_ENABLE) printf(" > SEGCP:FW_UPDATE:FAILED - Network download timeout\r\n");
				ret = DEVICE_FWUP_RET_FAILED;
				break;
			}
			
			Time_Counter();
			
		} while(write_fw_len < fwupdate->fwup_size);
	}	
	else if(stype == NETWORK_APP_BACKUP) // Run this code in the boot area only
	{
		printf(" > SEGCP:FW_UPDATE:FAILED - Please try to FW Update at APPBOOT mode\r\n");
		
		return DEVICE_FWUP_RET_FAILED;
	}
	else
	{
		ret = DEVICE_FWUP_RET_FAILED;
	}
	
	// shared code
	if((ret != DEVICE_FWUP_RET_FAILED) && (write_fw_len == fwupdate->fwup_size))
	{
		// v1.5.0: the App Valid Record is written only for a complete, verified, executable image
		flash_crc = app_crc32_update(0, (const uint8_t *)DEVICE_APP_MAIN_ADDR, write_fw_len);
		vret = app_vector_check(write_fw_len);

		if(flash_crc != recv_crc)
		{
			if(serial->serial_debug_en == SEGCP_ENABLE) printf(" > SEGCP:FW_UPDATE:FAILED - CRC mismatch (flash %08lX / received %08lX)\r\n", (unsigned long)flash_crc, (unsigned long)recv_crc);
			ret = DEVICE_FWUP_RET_FAILED;
		}
		else if(vret != APP_VALID_OK)
		{
			if(serial->serial_debug_en == SEGCP_ENABLE) printf(" > SEGCP:FW_UPDATE:FAILED - Not an executable App image (reason %d)\r\n", vret);
			ret = DEVICE_FWUP_RET_FAILED;
		}
		else if(app_valid_record_write(write_fw_len, flash_crc) == 0)
		{
			if(serial->serial_debug_en == SEGCP_ENABLE) printf(" > SEGCP:FW_UPDATE:FAILED - App Valid Record write error\r\n");
			ret = DEVICE_FWUP_RET_FAILED;
		}
		else
		{
			if(serial->serial_debug_en == SEGCP_ENABLE)
			{
				printf(" > SEGCP:FW_UPDATE:SUCCESS - %d / %d bytes, CRC32 %08lX\r\n", write_fw_len, fwupdate->fwup_size, (unsigned long)flash_crc);
			}
			ret = DEVICE_FWUP_RET_SUCCESS;
		}
	}
	
	reset_fw_update_timer();
	
	return ret;
}

#endif


uint16_t get_firmware_from_network(uint8_t sock, uint8_t * buf)
{
    int32_t received;
	struct __firmware_update *fwupdate = (struct __firmware_update *)&(get_DevConfig_pointer()->firmware_update);
	uint8_t len_buf[2] = {0, };
	uint16_t len = 0;
	uint8_t state = getSn_SR(sock);
	
	static uint32_t recv_fwsize;
	
	switch(state)
	{
		case SOCK_INIT:
			//listen(sock);
			break;
		
		case SOCK_LISTEN:
			break;
		
		case SOCK_ESTABLISHED:
			if(getSn_IR(sock) & Sn_IR_CON)
			{
				// init network firmware update timer
				enable_fw_from_network_timer = SEGCP_ENABLE;
				
#if defined(__APP_VALID_FAULT_TEST__) && (__APP_VALID_FAULT_TEST__ == APP_VALID_FAULT_MID_APP_ERASE)
				// old record still intact while part of the App is erased. The second block (not the first) is erased so the
				// App's first word stays valid and the App CRC check (not the 'App empty' check) must reject it.
				erase_flash_block(DEVICE_APP_MAIN_ADDR + BLOCK_SIZE);
				APP_VALID_FAULT(APP_VALID_FAULT_MID_APP_ERASE);
#endif
				// v1.5.0: invalidate the App Valid Record first, then erase the whole App area (record sector included)
				app_valid_record_invalidate();
				APP_VALID_FAULT(APP_VALID_FAULT_AFTER_REC_ERASE);
				
				// Erase application blocks
				erase_storage(STORAGE_APP_MAIN);
				setSn_IR(sock, Sn_IR_CON);
			}
			
			// Timeout occurred
			if(flag_fw_from_network_timeout == SEGCP_ENABLE)
			{
#ifdef _FWUP_DEBUG_
				printf(" > SEGCP:FW_UPDATE:NET_TIMEOUT\r\n");
#endif
				disconnect(sock);
				return 0;
			}
			
			// DATA_BUF_SIZE
			if(recv_fwsize >= fwupdate->fwup_size && fwupdate->fwup_size != 0) return 0;
            if((len = getSn_RX_RSR(sock)) > 0)
			{
				if(len > DATA_BUF_SIZE) len = DATA_BUF_SIZE;
				if((recv_fwsize + len) > fwupdate->fwup_size) len = fwupdate->fwup_size - recv_fwsize; // remain
				
				received = recv(sock, buf, len);
                if(received <= 0 || received > len) return 0;
                len = (uint16_t)received;
				recv_fwsize += len;
#ifdef _FWUP_DEBUG_
				printf(" > SEGCP:FW_UPDATE:RECV_LEN - %d bytes | [%d] bytes\r\n", len, recv_fwsize);
#endif
				// Send ACK - receviced length - to configuration tool
				len_buf[0] = (uint8_t)((0xff00 & len) >> 8); // endian-independent code: Datatype translation, byte order regardless
				len_buf[1] = (uint8_t)(0x00ff & len);
				
				send(sock, len_buf, 2);
				
				fw_from_network_time = 0;
				
				if(recv_fwsize >= fwupdate->fwup_size)
				{
#ifdef _FWUP_DEBUG_
					printf(" > SEGCP:FW_UPDATE:NETWORK - UPDATE END | [%d] bytes\r\n", recv_fwsize);
#endif
					// timer disable: network timeout
					fw_update_time = 0;
					enable_fw_from_network_timer = 0;
					
					// socket close
					disconnect(sock);
				}
			}
			break;
			
		case SOCK_CLOSE_WAIT:
			disconnect(sock);
			break;
		
		case SOCK_FIN_WAIT:
		case SOCK_CLOSED:
			if(socket(sock, Sn_MR_TCP, DEVICE_FWUP_PORT, Sn_MR_ND|SOCK_IO_NONBLOCK) == sock)
			{
				recv_fwsize = 0;
				listen(sock);
				
#ifdef _FWUP_DEBUG_
				printf(" > SEGCP:FW_UPDATE:SOCKOPEN\r\n");
#endif
			}
			break;
			
		default:
			break;
	}
	
	return len;
}

// function for timer
void device_timer_msec(void)
{
	if(enable_fw_update_timer == SEGCP_ENABLE)
	{
		if(fw_update_time < 0xFFFF) 	fw_update_time++;
		else							fw_update_time = 0;
		
		if(fw_update_time >= DEVICE_FWUP_TIMEOUT)
		{
			flag_fw_update_timeout = SEGCP_ENABLE;
			fw_update_time = 0;
		}
	}
	
	if(enable_fw_from_network_timer == SEGCP_ENABLE)
	{
		if(fw_from_network_time < 0xFFFF)	fw_from_network_time++;
		else								fw_from_network_time = 0;
		
		if(fw_from_network_time >= DEVICE_FWUP_TIMEOUT)
		{
			flag_fw_from_network_timeout = SEGCP_ENABLE;
			fw_from_network_time = 0;
		}
	}
}

void reset_fw_update_timer(void)
{
	// Enables
	enable_fw_update_timer = SEGCP_DISABLE;
	enable_fw_from_network_timer = SEGCP_DISABLE;
	
	// Counters
	fw_update_time = 0;
	fw_from_network_time = 0;
	
	// Flags
	flag_fw_update_timeout = SEGCP_DISABLE;
	flag_fw_from_network_timeout = SEGCP_DISABLE;
}
