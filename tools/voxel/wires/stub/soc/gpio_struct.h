#pragma once
#include <stdint.h>
// Setting a pin is a write to one of these: each 1 in it does something, a 0
// nothing. They gather up here until look_at_pins() in idf.cpp has seen them.
struct GpioRegister {
    volatile uint32_t bits;
    struct Pointer {
        GpioRegister* r;
        GpioRegister& operator*() const { return *r; }
        operator volatile uint32_t*() const { return &r->bits; }
    };
    Pointer operator&() { return {this}; }
    void operator=(uint32_t more) { bits |= more; }
};
struct gpio_dev_t {
    GpioRegister out_w1ts, out_w1tc;
    struct { GpioRegister val; } out1_w1ts, out1_w1tc;
};
extern gpio_dev_t GPIO;
#define GPIO_OUT_W1TS_REG  (&GPIO.out_w1ts)
#define GPIO_OUT_W1TC_REG  (&GPIO.out_w1tc)
#define GPIO_OUT1_W1TS_REG (&GPIO.out1_w1ts.val)
#define GPIO_OUT1_W1TC_REG (&GPIO.out1_w1tc.val)
