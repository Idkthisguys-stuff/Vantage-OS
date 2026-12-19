// Documentation is at docs/SD.md

#include <vantage/drivers/sd.h>

enum {
    BLOCK = 0x04,
    ARG = 0x08,
    CMD = 0x0C,
    RESPONSE = 0x10,
    DATA = 0x20,
    STATE = 0x24,
    HOST = 0x28,
    CLK = 0x2C,
    INTRP = 0x30,
    STAT_EN = 0x34,
    SIGN_EN = 0x38,
    VERSION = 0xFC
};

#define BIT(n) (1U << (n)) // Bit Shifter

// Status

#define CMD_BUSY BIT(0);
