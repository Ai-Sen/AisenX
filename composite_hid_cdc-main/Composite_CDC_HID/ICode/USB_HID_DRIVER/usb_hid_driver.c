#include "usb_hid_driver.h"
#include "usbd_cdc_if.h"
#include <string.h>
#include <stdlib.h>

extern USBD_HandleTypeDef hUsbDeviceFS;
extern uint8_t USBD_CUSTOM_HID_SendReport(USBD_HandleTypeDef *pdev, uint8_t *report, uint16_t len);

#define CMD_QUEUE_SIZE 32
#define CMD_MAX_LEN 64

static char cmd_queue[CMD_QUEUE_SIZE][CMD_MAX_LEN];
static volatile uint8_t cmd_queue_head = 0;
static volatile uint8_t cmd_queue_tail = 0;

static uint8_t g_kb_modifier = 0;
static uint8_t g_kb_keys[6] = {0, 0, 0, 0, 0, 0};
static uint8_t g_ms_buttons = 0;

static void Send_HID_Report(uint8_t *buff, uint8_t size)
{
    USBD_CUSTOM_HID_SendReport(&hUsbDeviceFS, buff, size);
}

static void Send_KeyboardReport(void)
{
    uint8_t report[9] = {0x01,
                         g_kb_modifier, 0,
                         g_kb_keys[0], g_kb_keys[1], g_kb_keys[2],
                         g_kb_keys[3], g_kb_keys[4], g_kb_keys[5]};
    Send_HID_Report(report, 9);
}

static void Send_MouseReport(int8_t x, int8_t y, int8_t wheel)
{
    uint8_t report[5] = {0x03,
                         g_ms_buttons,
                         (uint8_t)x, (uint8_t)y, (uint8_t)wheel};
    Send_HID_Report(report, 5);
}

static uint8_t VK_to_HID(uint16_t vk)
{
    if (vk >= 'A' && vk <= 'Z') {
        uint8_t map[26] = {0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,0x10,
                           0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,0x1C,0x1D};
        return map[(uint8_t)(vk - 'A')];
    }
    if (vk >= '0' && vk <= '9')
        return (vk == '0') ? 0x27 : (uint8_t)(0x1E + (vk - '1'));
    if (vk >= 0x70 && vk <= 0x87) {
        uint8_t fn = (uint8_t)(vk - 0x70 + 1);
        if (fn <= 12) {
            uint8_t fk[12] = {0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,0x40,0x41,0x42,0x43,0x44,0x45};
            return fk[(fn-1)%12];
        }
        if (fn <= 24) {
            uint8_t fk[12] = {0x68,0x69,0x6A,0x6B,0x6C,0x6D,0x6E,0x6F,0x70,0x71,0x72,0x73};
            return fk[(fn-13)%12];
        }
        return 0;
    }
    switch (vk) {
        case 0x09: return 0x2B;
        case 0x20: return 0x2C;
        case 0x0D: return 0x28;
        case 0x08: return 0x2A;
        case 0x1B: return 0x29;
        case 0x26: return 0x52;
        case 0x28: return 0x51;
        case 0x25: return 0x50;
        case 0x27: return 0x4F;
        case 0x10: return 0xE1;
        case 0x11: return 0xE0;
        case 0x12: return 0xE2;
        case 0x2E: return 0x4C;
        case 0x2D: return 0x49;
        case 0x24: return 0x4A;
        case 0x23: return 0x4D;
        case 0x21: return 0x4B;
        case 0x22: return 0x4E;
        case 0x14: return 0x39;
        case 0x90: return 0x53;
        case 0x91: return 0x47;
        case 0x2C: return 0x46;
        case 0x13: return 0x48;
        case 0xBA: return 0x33;
        case 0xBB: return 0x2E;
        case 0xBC: return 0x36;
        case 0xBD: return 0x2D;
        case 0xBE: return 0x37;
        case 0xBF: return 0x38;
        case 0xC0: return 0x35;
        case 0xDB: return 0x2F;
        case 0xDC: return 0x31;
        case 0xDD: return 0x30;
        case 0xDE: return 0x34;
        case 0x60: case 0x61: case 0x62: case 0x63: case 0x64:
        case 0x65: case 0x66: case 0x67: case 0x68: case 0x69:
        {
            static const uint8_t np[10] = {0x62,0x59,0x5A,0x5B,0x5C,0x5D,0x5E,0x5F,0x60,0x61};
            return np[vk - 0x60];
        }
        case 0x6A: return 0x55;
        case 0x6B: return 0x57;
        case 0x6D: return 0x56;
        case 0x6E: return 0x63;
        case 0x6F: return 0x54;
        case 0x5B: return 0xE3;
        case 0x5C: return 0xE7;
        case 0x5D: return 0x65;
        default:   return 0;
    }
}

static uint8_t HID_key_from_scan(unsigned int sc)
{
    if (sc >= 0x02 && sc <= 0x0B) return (sc == 0x0B) ? 0x27 : (uint8_t)(0x1E + (sc - 0x02));

    if (sc >= 0x10 && sc <= 0x19) {
        static const uint8_t qwerty_row1[10] = {0x14,0x1A,0x08,0x15,0x17,0x1C,0x18,0x0C,0x12,0x13};
        return qwerty_row1[sc - 0x10];
    }

    if (sc >= 0x1E && sc <= 0x27) {
        static const uint8_t qwerty_row2[10] = {0x04,0x16,0x07,0x09,0x0A,0x0B,0x0D,0x0E,0x0F,0x33};
        return qwerty_row2[sc - 0x1E];
    }

    if (sc >= 0x2C && sc <= 0x32) {
        static const uint8_t qwerty_row3[7] = {0x1D,0x1B,0x06,0x19,0x05,0x11,0x10};
        return qwerty_row3[sc - 0x2C];
    }

    if (sc == 0x01) return 0x29;
    if (sc == 0x0C) return 0x2D;
    if (sc == 0x0D) return 0x2E;
    if (sc == 0x0E) return 0x2A;
    if (sc == 0x0F) return 0x2B;
    if (sc == 0x1A) return 0x2F;
    if (sc == 0x1B) return 0x30;
    if (sc == 0x1C) return 0x28;
    if (sc == 0x28) return 0x34;
    if (sc == 0x29) return 0x35;
    if (sc == 0x2B) return 0x31;
    if (sc == 0x33) return 0x36;
    if (sc == 0x34) return 0x37;
    if (sc == 0x35) return 0x38;
    if (sc == 0x39) return 0x2C;
    if (sc == 0x3A) return 0x39;

    return (uint8_t)sc;
}

static void KeyboardDown(uint8_t hid_key)
{
    int i;
    if (hid_key == 0) return;
    if (hid_key >= 0xE0 && hid_key <= 0xE7) {
        g_kb_modifier |= (1 << (hid_key - 0xE0));
        Send_KeyboardReport();
        return;
    }
    for (i = 0; i < 6; i++) if (g_kb_keys[i] == hid_key) return;
    for (i = 0; i < 6; i++) {
        if (g_kb_keys[i] == 0) { g_kb_keys[i] = hid_key; break; }
    }
    Send_KeyboardReport();
}

static void KeyboardUp(uint8_t hid_key)
{
    int i, j;
    if (hid_key >= 0xE0 && hid_key <= 0xE7) {
        g_kb_modifier &= ~(1 << (hid_key - 0xE0));
        Send_KeyboardReport();
        return;
    }
    for (i = 0; i < 6; i++) {
        if (g_kb_keys[i] == hid_key) {
            for (j = i; j < 5; j++) g_kb_keys[j] = g_kb_keys[j + 1];
            g_kb_keys[5] = 0;
            break;
        }
    }
    Send_KeyboardReport();
}

static void KeyboardReleaseAll(void)
{
    int i;
    g_kb_modifier = 0;
    for (i = 0; i < 6; i++) g_kb_keys[i] = 0;
    Send_KeyboardReport();
}

static void MouseDown(uint8_t button)
{
    g_ms_buttons |= button;
    Send_MouseReport(0, 0, 0);
}

static void MouseUp(uint8_t button)
{
    g_ms_buttons &= ~button;
    Send_MouseReport(0, 0, 0);
}

static void MouseMove(int8_t x, int8_t y)
{
    Send_MouseReport(x, y, 0);
}

static void MouseWheel(int8_t wheel)
{
    Send_MouseReport(0, 0, wheel);
}

static void MouseReleaseAll(void)
{
    g_ms_buttons = 0;
    Send_MouseReport(0, 0, 0);
}

static void JumpToSystemBootloader(void)
{
    volatile uint32_t* sysMemAddr = (volatile uint32_t*)0x1FFFF000;
    USB_printf("BOOT\r\n");
    HAL_Delay(20);
    __disable_irq();
    HAL_DeInit();
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL = 0;
    __set_MSP(*sysMemAddr);
    void (*SysMemBoot)(void) = (void(*)(void))sysMemAddr[1];
    SysMemBoot();
    while(1);
}

static void cmd_execute(const char *cmd)
{
    unsigned int val;
    int x, y;

    if (strncmp(cmd, "KD,S:", 5) == 0) {
        val = (unsigned int)strtoul(cmd+5, NULL, 16);
        KeyboardDown(HID_key_from_scan(val));
        return;
    }
    if (strncmp(cmd, "KU,S:", 5) == 0) {
        val = (unsigned int)strtoul(cmd+5, NULL, 16);
        KeyboardUp(HID_key_from_scan(val));
        return;
    }
    if (strncmp(cmd, "KD:", 3) == 0) {
        val = (unsigned int)strtoul(cmd+3, NULL, 16);
        if (val == 0x10)      KeyboardDown(0xE1);
        else if (val == 0x11) KeyboardDown(0xE0);
        else if (val == 0x12) KeyboardDown(0xE2);
        else KeyboardDown(VK_to_HID((uint16_t)val));
        return;
    }
    if (strncmp(cmd, "KU:", 3) == 0) {
        val = (unsigned int)strtoul(cmd+3, NULL, 16);
        if (val == 0x10)      KeyboardUp(0xE1);
        else if (val == 0x11) KeyboardUp(0xE0);
        else if (val == 0x12) KeyboardUp(0xE2);
        else KeyboardUp(VK_to_HID((uint16_t)val));
        return;
    }
    if (strcmp(cmd, "RST") == 0) {
        KeyboardReleaseAll();
        HAL_Delay(5);
        MouseReleaseAll();
        return;
    }
    if (strncmp(cmd, "DLY:", 4) == 0) {
        val = (unsigned int)strtoul(cmd+4, NULL, 10);
        HAL_Delay(val);
        return;
    }
    if (strncmp(cmd, "DELAY:", 6) == 0) {
        val = (unsigned int)strtoul(cmd+6, NULL, 10);
        HAL_Delay(val);
        return;
    }
    if (strncmp(cmd, "MD:", 3) == 0) {
        val = (unsigned int)strtoul(cmd+3, NULL, 16);
        MouseDown((uint8_t)val);
        return;
    }
    if (strncmp(cmd, "MU:", 3) == 0) {
        val = (unsigned int)strtoul(cmd+3, NULL, 16);
        MouseUp((uint8_t)val);
        return;
    }
    if (strncmp(cmd, "MM:", 3) == 0) {
        if (sscanf(cmd+3, "%d,%d", &x, &y) == 2) {
            MouseMove((int8_t)x, (int8_t)y);
        }
        return;
    }
    if (strncmp(cmd, "MW:", 3) == 0) {
        val = (unsigned int)strtoul(cmd+3, NULL, 10);
        MouseWheel((int8_t)(int)val);
        return;
    }
    if (strcmp(cmd, "IAP") == 0) {
        JumpToSystemBootloader();
        return;
    }
}

void USBinterpret(uint8_t *p)
{
    uint8_t next = (cmd_queue_head + 1) % CMD_QUEUE_SIZE;
    if (next != cmd_queue_tail) {
        strncpy(cmd_queue[cmd_queue_head], (char *)p, CMD_MAX_LEN - 1);
        cmd_queue[cmd_queue_head][CMD_MAX_LEN - 1] = 0;
        cmd_queue_head = next;
    }
}

void ProcessCommands(void)
{
    while (cmd_queue_tail != cmd_queue_head) {
        cmd_execute(cmd_queue[cmd_queue_tail]);
        cmd_queue_tail = (cmd_queue_tail + 1) % CMD_QUEUE_SIZE;
    }
}
