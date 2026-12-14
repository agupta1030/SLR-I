# PCA9685 STM32 HAL API Reference

## pca9685_handle_t

Structure containing the configuration of a PCA9685 device.

### Syntax

```c
typedef struct {
    I2C_HandleTypeDef *i2c_handle;
    uint16_t device_address;
    bool inverted;
} pca9685_handle_t;
```

### Members

| Member | Type | Description |
|---|---|---|
| i2c_handle | I2C_HandleTypeDef* | Pointer to the STM32 I2C peripheral handle. |
| device_address | uint16_t | I2C address in STM32 HAL format. Default: 0x40 << 1 (0x80). |
| inverted | bool | Reverses the PWM signal's HIGH and LOW states when true. |

### Example

```c
pca9685_handle_t pca = {
    .i2c_handle = &hi2c1,
    .device_address = 0x40 << 1,
    .inverted = false
};
```

---

## pca9685_init()

Initializes a PCA9685 device.

### Syntax

```c
bool pca9685_init(
    pca9685_handle_t *handle
);
```

### Parameters

| Parameter | Description |
|---|---|
| handle | Pointer to the PCA9685 device configuration. |

### Return Value

- true: Initialization succeeded.
- false: Initialization failed.

### Remarks

- Initialize the STM32 I2C peripheral before calling.
- Configures the PCA9685 registers.
- Initially disables all PWM channels.
- Sets the initial frequency to 1000 Hz.
- Wakes up the device.
- The original library uses open-drain outputs.
  Configure push-pull outputs for typical servo use.

### Example

```c
MX_I2C1_Init();

if (!pca9685_init(&pca)) {
    Error_Handler();
}
```

---

## pca9685_set_pwm_frequency()

Sets the PWM repetition frequency for all 16 channels.

### Syntax

```c
bool pca9685_set_pwm_frequency(
    pca9685_handle_t *handle,
    float frequency
);
```

### Parameters

| Parameter | Description |
|---|---|
| handle | Pointer to the PCA9685 device configuration. |
| frequency | Desired PWM frequency in Hertz. |

### Return Value

- true: Operation succeeded.
- false: Operation failed.

### Remarks

- Documented frequency range: 24–1526 Hz.
- All channels share the same frequency.
- Typical positional servos use 50 Hz.
- Actual frequency depends on the internal oscillator
  and prescaler rounding.

### Example

```c
pca9685_set_pwm_frequency(&pca, 50);
```

At 50 Hz, a complete PWM period lasts 20,000 us.

---

## pca9685_set_channel_pwm_times()

Configures the PWM transition times for a specific channel.

### Syntax

```c
bool pca9685_set_channel_pwm_times(
    pca9685_handle_t *handle,
    unsigned channel,
    unsigned on_time,
    unsigned off_time
);
```

### Parameters

| Parameter | Range | Description |
|---|---|---|
| handle | N/A | Pointer to the PCA9685 configuration. |
| channel | 0–15 | PWM output channel. |
| on_time | 0–4096 | Counter value at which PWM becomes active. |
| off_time | 0–4096 | Counter value at which PWM becomes inactive. |

### Return Value

- true: Register write succeeded.
- false: Register write failed.

### Remarks

- Timing arguments represent counter ticks,
  NOT milliseconds or microseconds.
- Each PWM period contains 4096 ticks.
- Ordinary counter values range from 0 to 4095.
- With inverted=false, active means HIGH.
- The PCA9685 continuously generates PWM after
  receiving the command.
- No repeated function calls are required to
  maintain the same PWM signal.
- Invalid arguments may trigger assertions.

### Special Values

| on_time | off_time | Behavior |
|---|---|---|
| 0 | 4096 | Always inactive (full OFF). |
| 4096 | 0 | Always active (full ON). |

### Example

```c
pca9685_set_channel_pwm_times(&pca, 0, 0, 307);
```

At 50 Hz, this produces approximately a 1500 us
HIGH pulse on channel 0 when inverted=false.

---

## PWM Timing Calculations

### Period (microseconds)

period_us = 1000000 / frequency

### Duration of one tick (microseconds)

tick_us = period_us / 4096

### Convert microseconds to ticks

ticks = round(pulse_us * frequency * 4096 / 1000000)

### Convert ticks to microseconds

pulse_us = ticks * 1000000 / (frequency * 4096)

### Example: 1500 us at 50 Hz

period_us = 1000000 / 50 = 20000

tick_us = 20000 / 4096 = 4.8828125

ticks = round(1500 / 4.8828125) = 307

### Reference Table (50 Hz)

| Pulse Width (us) | Ticks |
|---:|---:|
| 1000 | 205 |
| 1200 | 246 |
| 1400 | 287 |
| 1472 | 301 |
| 1500 | 307 |
| 1600 | 328 |
| 1800 | 369 |
| 2000 | 410 |

These values assume an exact 50 Hz PWM frequency.

### Conversion Helper

```c
#include <math.h>

uint16_t usToTicks(uint16_t us, float frequency)
{
    return (uint16_t)roundf(
        us * frequency * 4096 / 1000000.0f
    );
}
```

Use only valid frequencies and pulse widths
supported by the connected servo.

### Example Usage

```c
pca9685_set_channel_pwm_times(
    &pca,
    0,
    0,
    usToTicks(1500, 50)
);
```

---

## References

- https://github.com/henriheimann/stm32-hal-pca9685
- https://github.com/henriheimann/stm32-hal-pca9685/blob/master/pca9685.h
- https://github.com/henriheimann/stm32-hal-pca9685/blob/master/pca9685.c
- https://www.nxp.com/docs/en/data-sheet/PCA9685.pdf