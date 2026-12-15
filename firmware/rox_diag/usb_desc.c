/* Deskryptory USB: port szeregowy CDC "ROX WEDM".
 * VID/PID 0xCAFE/0x4011 - testowe z przykladow TinyUSB, celowo inne niz
 * fabryczne, zeby system nie mylil naszego programu z dyskiem MSC. */
#include <string.h>
#include "tusb.h"
#include "nrf.h"

static const tusb_desc_device_t dev = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC, .bDeviceSubClass = MISC_SUBCLASS_COMMON, .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE, .idVendor = 0xCAFE, .idProduct = 0x4011, .bcdDevice = 0x0100,
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3, .bNumConfigurations = 1};
const uint8_t *tud_descriptor_device_cb(void) { return (const uint8_t *)&dev; }

enum { ITF_CDC = 0, ITF_CDC_DATA, ITF_TOTAL };
#define CFG_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)
static const uint8_t cfg[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CFG_LEN, 0x00, 100),
    TUD_CDC_DESCRIPTOR(ITF_CDC, 4, 0x81, 8, 0x02, 0x82, 64),
};
const uint8_t *tud_descriptor_configuration_cb(uint8_t index) { (void)index; return cfg; }

static uint16_t sbuf[32];
const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    char ser[17];
    const char *s;
    if (index == 0) { sbuf[1] = 0x0409; sbuf[0] = (TUSB_DESC_STRING << 8) | 4; return sbuf; }
    switch (index) {
    case 1: s = "WEDM"; break;
    case 2: s = "ROX WEDM"; break;
    case 3: {
        static const char hx[] = "0123456789ABCDEF";
        uint32_t a = NRF_FICR->DEVICEID[1], b = NRF_FICR->DEVICEID[0];
        for (int i = 0; i < 8; i++) { ser[i] = hx[(a >> (28 - 4 * i)) & 15]; ser[8 + i] = hx[(b >> (28 - 4 * i)) & 15]; }
        ser[16] = 0; s = ser; break; }
    case 4: s = "ROX konsola"; break;
    default: return NULL;
    }
    int n = (int)strlen(s);
    if (n > 31) n = 31;
    for (int i = 0; i < n; i++) sbuf[1 + i] = (uint8_t)s[i];
    sbuf[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return sbuf;
}
