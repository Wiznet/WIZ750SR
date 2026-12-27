#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "util.h"


uint8_t is_ipaddr(uint8_t *ipaddr, uint8_t *ret_ip)
{
    uint8_t octets[4];
    uint8_t count = 0, digits = 0;
    uint16_t value = 0;
    const uint8_t *p = ipaddr;

    if(ipaddr == NULL || ret_ip == NULL) return 0;
    for(;; p++)
    {
        if(*p >= '0' && *p <= '9')
        {
            if(digits == 3) return 0;
            value = (uint16_t)(value * 10 + *p - '0');
            if(value > 255) return 0;
            digits++;
        }
        else
        {
            if(digits == 0 || count >= sizeof(octets)) return 0;
            octets[count++] = (uint8_t)value;
            if(*p == 0) break;
            if(*p != '.' || count == sizeof(octets)) return 0;
            value = 0;
            digits = 0;
        }
    }
    if(count != sizeof(octets)) return 0;
    memcpy(ret_ip, octets, sizeof(octets));
    return 1;
}

uint8_t parse_u32(const uint8_t *text, uint32_t maximum, uint32_t *result)
{
    uint32_t value = 0;
    uint8_t digit;
    if(text == NULL || result == NULL || *text == 0) return 0;
    while(*text != 0)
    {
        if(*text < '0' || *text > '9') return 0;
        digit = (uint8_t)(*text++ - '0');
        if(digit > maximum || value > (maximum - digit) / 10) return 0;
        value = value * 10 + digit;
    }
    *result = value;
    return 1;
}


uint8_t is_hexstr(uint8_t * hexstr)
{
	uint8_t i = 0;
	
	for(i=0; i < strlen((char *)hexstr); i++)
	{
		if(!isxdigit(hexstr[i])) return 0;
	}
	return 1; 
}


uint8_t is_hex(uint8_t hex)
{
    if(hex >= '0' && hex <= '9') return (uint8_t)(hex - '0');
    if(hex >= 'a' && hex <= 'f') return (uint8_t)(hex - 'a' + 10);
    if(hex >= 'A' && hex <= 'F') return (uint8_t)(hex - 'A' + 10);
    return 0xFF;
}

uint8_t is_macaddr(uint8_t * macstr, uint8_t * digitstr, uint8_t * mac)
{
	uint8_t tmp_mac[6];
	uint8_t tmp_hexstr[4];
	uint8_t i = 0;
	uint8_t len = strlen((char *)macstr);

	if(macstr[0] == 0 || len != 17) return 0;
	
	for( i = 0; i < 6; i++)
	{
		memcpy(tmp_hexstr, macstr+i*3, 3);
		if(tmp_hexstr[2] == 0 || strchr((char *)digitstr, tmp_hexstr[2]))
		{
			tmp_hexstr[2] = 0;
			if(is_hexstr(tmp_hexstr))
			{
				//sscanf(tmp_hexstr,"%x", &tmp_mac[i]);
				str_to_hex(tmp_hexstr, &tmp_mac[i]);
			}
			else
				return 0;
		}
		else
			return 0;
	}
	memcpy(mac, tmp_mac, sizeof(tmp_mac));
	return 1;
}


uint8_t str_to_hex(uint8_t * str, uint8_t * hex)
{
	uint8_t i;
	uint8_t hexcnt = 0;
	uint8_t hn, ln;
	uint8_t str_tmp[2];
	uint8_t len = strlen((char *)str);
	
	if((len & 0x01)  || (len > 16) || (*str == 0)) return 0;
	
	for(i = 0; i < len; i+=2)
	{
		//Convert each character to uppercase
		str_tmp[0] = (uint8_t)toupper(str[i]);
		str_tmp[1] = (uint8_t)toupper(str[i+1]);

		hn = str_tmp[0] > '9' ? (str_tmp[0] - 'A' + 10) : (str_tmp[0] - '0');
		ln = str_tmp[1] > '9' ? (str_tmp[1] - 'A' + 10) : (str_tmp[1] - '0');

		hex[hexcnt++] = (hn << 4) | ln;
	}
	
	return 1;
}
