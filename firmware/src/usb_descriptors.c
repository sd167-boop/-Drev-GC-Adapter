// USB descriptors for both modes. The mode is picked once at boot (g_mode)
// and the adapter reboots whenever the mode changes, so the host re-enumerates it.

#include <string.h>
#include "tusb.h"
#include "adapter.h"

//--------------------------------------------------------------------
// Mode 1: GameCube adapter (same USB IDs as the official adapter, so the
// Switch and Dolphin recognise it). Report 0x21 = inputs, 0x11 = rumble, 0x13 = init.
//--------------------------------------------------------------------
static const tusb_desc_device_t desc_device_gc = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0, .bDeviceSubClass = 0, .bDeviceProtocol = 0,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x057E,
    .idProduct = 0x0337,
    .bcdDevice = 0x0100,
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

#define GC_FEATURE_OUT(id, count) \
    0xA1, 0x01, 0x85, id, 0x19, 0x00, 0x2A, 0xFF, 0x00, 0x15, 0x00, 0x26, 0xFF, 0x00, \
    0x75, 0x08, 0x95, count, 0x91, 0x00, 0xC0
#define GC_FEATURE_IN(id, count) \
    0xA1, 0x01, 0x85, id, 0x19, 0x00, 0x2A, 0xFF, 0x00, 0x15, 0x00, 0x26, 0xFF, 0x00, \
    0x75, 0x08, 0x95, count, 0x81, 0x00, 0xC0

static const uint8_t desc_hid_report_gc[] = {
    0x05, 0x05,  // Usage Page (Game Controls)
    0x09, 0x00,  // Usage (Undefined)
    GC_FEATURE_OUT(0x11, 0x05),
    GC_FEATURE_IN(0x21, 0x25),
    GC_FEATURE_OUT(0x12, 0x01),
    GC_FEATURE_IN(0x22, 0x19),
    GC_FEATURE_OUT(0x13, 0x01),
    GC_FEATURE_IN(0x23, 0x02),
    GC_FEATURE_OUT(0x14, 0x01),
    GC_FEATURE_IN(0x24, 0x02),
    GC_FEATURE_OUT(0x15, 0x01),
    GC_FEATURE_IN(0x25, 0x02),
};

#define GC_CFG_LEN (9 + 9 + 9 + 7 + 7)
static const uint8_t desc_cfg_gc[] = {
    // Configuration
    9, TUSB_DESC_CONFIGURATION, U16_TO_U8S_LE(GC_CFG_LEN), 1, 1, 0, 0x80, 250,
    // Interface 0: HID, 2 endpoints
    9, TUSB_DESC_INTERFACE, 0, 0, 2, TUSB_CLASS_HID, 0, 0, 0,
    // HID descriptor
    9, HID_DESC_TYPE_HID, U16_TO_U8S_LE(0x0110), 0, 1, HID_DESC_TYPE_REPORT,
    U16_TO_U8S_LE(sizeof(desc_hid_report_gc)),
    // Endpoint IN 0x81: 37-byte input reports every 1 ms
    7, TUSB_DESC_ENDPOINT, 0x81, TUSB_XFER_INTERRUPT, U16_TO_U8S_LE(37), 1,
    // Endpoint OUT 0x02: rumble / init. 64 so short host writes complete immediately.
    7, TUSB_DESC_ENDPOINT, 0x02, TUSB_XFER_INTERRUPT, U16_TO_U8S_LE(64), 1,
};

static const char *const strings_gc[] = {NULL, "DIY", "GC Adapter (Switch mode)", "000001"};

//--------------------------------------------------------------------
// Mode 2: wired Switch-compatible gamepad (HORI-style IDs). Works on every
// Switch game and shows up on PC as a normal gamepad.
//--------------------------------------------------------------------
static const tusb_desc_device_t desc_device_sw = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0, .bDeviceSubClass = 0, .bDeviceProtocol = 0,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x0F0D,
    .idProduct = 0x0092,
    .bcdDevice = 0x0100,
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

static const uint8_t desc_hid_report_sw[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x05,        // Usage (Game Pad)
    0xA1, 0x01,        // Collection (Application)
    0x15, 0x00, 0x25, 0x01, 0x35, 0x00, 0x45, 0x01,
    0x75, 0x01, 0x95, 0x10,  // 16 x 1 bit
    0x05, 0x09, 0x19, 0x01, 0x29, 0x10,  // Buttons 1..16
    0x81, 0x02,
    0x05, 0x01, 0x25, 0x07, 0x46, 0x3B, 0x01,
    0x75, 0x04, 0x95, 0x01, 0x65, 0x14,
    0x09, 0x39,        // Hat switch
    0x81, 0x42,
    0x65, 0x00, 0x95, 0x01, 0x81, 0x01,  // 4-bit padding
    0x26, 0xFF, 0x00, 0x46, 0xFF, 0x00,
    0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35,  // X, Y, Z, Rz
    0x75, 0x08, 0x95, 0x04, 0x81, 0x02,
    0x06, 0x00, 0xFF, 0x09, 0x20, 0x95, 0x01, 0x81, 0x02,  // vendor byte
    0x0A, 0x21, 0x26, 0x95, 0x08, 0x91, 0x02,              // 8-byte output report
    0xC0,
};

#define SW_CFG_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN)
static const uint8_t desc_cfg_sw[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, SW_CFG_LEN, 0, 500),
    TUD_HID_INOUT_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report_sw), 0x02, 0x81, 64, 1),
};

static const char *const strings_sw[] = {NULL, "DIY", "GC Adapter (PC mode)", "000001"};

//--------------------------------------------------------------------
// Dev mode: USB serial port (CDC) that prints what the controller sends.
//--------------------------------------------------------------------
static const tusb_desc_device_t desc_device_dev = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x2E8A,   // Raspberry Pi
    .idProduct = 0x000A,  // Pico SDK serial port
    .bcdDevice = 0x0100,
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

#define DEV_CFG_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)
static const uint8_t desc_cfg_dev[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, DEV_CFG_LEN, 0, 500),
    TUD_CDC_DESCRIPTOR(0, 4, 0x81, 8, 0x02, 0x82, 64),
};

static const char *const strings_dev[] = {NULL, "DIY", "GC Adapter (dev mode)", "000001", "GC Adapter Serial"};

//--------------------------------------------------------------------
// TinyUSB callbacks
//--------------------------------------------------------------------
uint8_t const *tud_descriptor_device_cb(void) {
    switch (g_mode) {
        case MODE_SWITCH: return (const uint8_t *)&desc_device_gc;
        case MODE_PC:     return (const uint8_t *)&desc_device_sw;
        default:          return (const uint8_t *)&desc_device_dev;
    }
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    switch (g_mode) {
        case MODE_SWITCH: return desc_cfg_gc;
        case MODE_PC:     return desc_cfg_sw;
        default:          return desc_cfg_dev;
    }
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
    (void)instance;
    return g_mode == MODE_SWITCH ? desc_hid_report_gc : desc_hid_report_sw;
}

static uint16_t s_desc_str[33];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    uint8_t count;
    if (index == 0) {
        s_desc_str[1] = 0x0409;  // English
        count = 1;
    } else {
        const char *const *table = g_mode == MODE_SWITCH ? strings_gc
                                 : g_mode == MODE_PC     ? strings_sw
                                                         : strings_dev;
        const uint8_t table_len = g_mode == MODE_DEV ? 5 : 4;
        if (index >= table_len) return NULL;
        const char *str = table[index];
        count = (uint8_t)strlen(str);
        if (count > 32) count = 32;
        for (uint8_t i = 0; i < count; i++) s_desc_str[1 + i] = (uint8_t)str[i];
    }
    s_desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * count + 2));
    return s_desc_str;
}
