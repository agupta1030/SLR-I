# ICM-42688-P STM32 HAL API Reference

## Overview

The ICM-42688-P is a six-axis Inertial Measurement
Unit (IMU) manufactured by TDK InvenSense.

It contains:

- A three-axis gyroscope.
- A three-axis accelerometer.
- A temperature sensor.

The STM32 communicates with the IMU through SPI.

The driver handles sensor initialization, register
communication, and raw sensor data retrieval.

---

## Requirements

- STM32F722 microcontroller.
- STM32F7 HAL library.
- Configured SPI1 peripheral.
- Configured chip-select GPIO pin.

### Required Files

| File        | Location  |
| ----------- | --------- |
| icm42688p.h | Core/Inc/ |
| icm42688p.c | Core/Src/ |

### Include

```c
#include "icm42688p.h"
```

---

## Hardware Configuration

| Parameter          | Value             |
| ------------------ | ----------------- |
| Communication      | SPI               |
| SPI peripheral     | SPI1              |
| SPI handle         | hspi1             |
| Chip-select port   | GYRO_CS_GPIO_Port |
| Chip-select pin    | GYRO_CS_Pin       |
| Expected device ID | 0x47              |

The SPI peripheral must be initialized before
calling the IMU driver.

```c
MX_GPIO_Init();
MX_SPI1_Init();
```

The modified driver does not initialize SPI itself.
SPI configuration is managed by STM32CubeMX.

---

## icm42688p_sample_t

Structure containing a single set of raw sensor
measurements.

### Syntax

```c
typedef struct {
    int16_t ax, ay, az;
    int16_t gx, gy, gz;
    int16_t temp;
} icm42688p_sample_t;
```

### Members

| Member | Type    | Description              |
| ------ | ------- | ------------------------ |
| ax     | int16_t | X-axis acceleration.     |
| ay     | int16_t | Y-axis acceleration.     |
| az     | int16_t | Z-axis acceleration.     |
| gx     | int16_t | X-axis angular velocity. |
| gy     | int16_t | Y-axis angular velocity. |
| gz     | int16_t | Z-axis angular velocity. |
| temp   | int16_t | Raw sensor temperature.  |

### Remarks

- All values are raw signed 16-bit measurements.
- Values range from -32768 to 32767.
- Raw measurements must be converted into physical
  units before use.
- Gyroscope measurements represent angular velocity,
  not absolute angles.

### Example

```c
icm42688p_sample_t sample;
```

---

## icm42688p_status_t

Enumeration representing the result of a driver
operation.

### Syntax

```c
typedef enum {
    ICM42688P_OK           =  0,
    ICM42688P_ERR_IO       = -1,
    ICM42688P_ERR_WHO_AM_I = -2,
    ICM42688P_ERR_SPI_CFG  = -3
} icm42688p_status_t;
```

### Values

| Value                  | Meaning                   |
| ---------------------- | ------------------------- |
| ICM42688P_OK           | Operation succeeded.      |
| ICM42688P_ERR_IO       | SPI communication failed. |
| ICM42688P_ERR_WHO_AM_I | Sensor ID is incorrect.   |
| ICM42688P_ERR_SPI_CFG  | SPI configuration failed. |

### Remarks

ICM42688P_OK equals 0.

Do not treat the return value as a Boolean.

ERR_SPI_CFG is retained for compatibility with the
original driver but is no longer returned by the
modified initialization function.

### Example

```c
if (icm42688p_init() != ICM42688P_OK) {
    Error_Handler();
}
```

---

## icm42688p_init()

Initializes the ICM-42688-P sensor.

### Syntax

```c
icm42688p_status_t icm42688p_init(void);
```

### Parameters

None.

### Return Value

Returns ICM42688P_OK on success, or an error code
on failure.

### Remarks

The function performs the following operations:

1. Sets chip select HIGH.
2. Performs a sensor soft reset.
3. Reads the WHO_AM_I register.
4. Verifies the expected device ID.
5. Enables the gyroscope and accelerometer.
6. Waits for sensor startup.
7. Configures measurement ranges and sample rates.
8. Configures the sensor's internal filter bandwidth.

Call this function once after initializing SPI1.

### Default Sensor Configuration

| Setting                        | Value             |
| ------------------------------ | ----------------- |
| Gyroscope range                | +/-2000 degrees/s |
| Accelerometer range            | +/-4 g            |
| Gyroscope output data rate     | 1000 Hz           |
| Accelerometer output data rate | 1000 Hz           |
| UI filter bandwidth            | 100 Hz            |
| Sensor power mode              | Low-noise mode    |

Output data rate refers to how frequently the sensor
produces measurements internally. It does not
determine how frequently main.c reads them.

### Example

```c
MX_GPIO_Init();
MX_SPI1_Init();

icm42688p_status_t status = icm42688p_init();

if (status != ICM42688P_OK) {
    Error_Handler();
}
```

---

## icm42688p_read_sample()

Retrieves the current gyroscope, accelerometer,
and temperature measurements.

### Syntax

```c
icm42688p_status_t icm42688p_read_sample(
    icm42688p_sample_t *out
);
```

### Parameters

| Parameter | Type                 | Description                                     |
| --------- | -------------------- | ----------------------------------------------- |
| out       | icm42688p_sample_t\* | Pointer to the structure receiving sensor data. |

### Return Value

- ICM42688P_OK: Reading succeeded.
- ICM42688P_ERR_IO: SPI communication failed.

### Remarks

- The sensor must be initialized first.
- The function reads 14 consecutive register bytes.
- All measurements are retrieved in one SPI transaction.
- The received bytes are assembled into signed
  16-bit integer values.
- The function is blocking and uses polling.
- It does not wait for a data-ready interrupt.
- Repeated calls may retrieve the same measurement.
- The output pointer must not be NULL.

Only use the output measurements if the function
returns ICM42688P_OK.

### Example

```c
icm42688p_sample_t sample;

if (icm42688p_read_sample(&sample) == ICM42688P_OK) {
    int16_t gx_raw = sample.gx;
    int16_t gy_raw = sample.gy;
    int16_t gz_raw = sample.gz;
}
```

---

## icm42688p_get_who_am_i()

Returns the sensor identification value cached
during initialization.

### Syntax

```c
uint8_t icm42688p_get_who_am_i(void);
```

### Parameters

None.

### Return Value

The cached eight-bit device identification value.

Expected ICM-42688-P value: 0x47.

### Remarks

- Call after icm42688p_init().
- Does not perform a new SPI transaction.
- Useful for verifying sensor identification.
- A matching ID alone does not guarantee that
  every subsequent configuration write succeeded.

### Example

```c
uint8_t id = icm42688p_get_who_am_i();

if (id == ICM42688P_WHO_AM_I_EXPECTED) {
    // Correct device identified.
}
```

---

## Sensor Data Conversion

The IMU returns raw integer counts rather than
physical measurements.

The conversion depends on the configured full-scale
measurement range.

### Gyroscope

Configured range: +/-2000 degrees/s.

Conversion factor:

```text
32768 / 2000 = 16.384 counts per degree/s
```

Formula:

```text
angular_velocity = raw_value / 16.384
```

### Example

```c
float gx = sample.gx / 16.384f;
float gy = sample.gy / 16.384f;
float gz = sample.gz / 16.384f;
```

Output unit: degrees per second (dps).

### Gyroscope Reference Table

| Raw Value |            Angular Velocity |
| --------: | --------------------------: |
|         0 |                 0 degrees/s |
|      1638 | Approximately 100 degrees/s |
|      8192 |               500 degrees/s |
|     16384 |              1000 degrees/s |
|     -8192 |              -500 degrees/s |

### Degrees per Second to Radians per Second

```text
rad/s = deg/s * pi / 180
```

```c
float gx_rad = gx * 0.01745329252f;
```

---

### Accelerometer

Configured range: +/-4 g.

Conversion factor:

```text
32768 / 4 = 8192 counts per g
```

Formula:

```text
acceleration_g = raw_value / 8192
```

### Example

```c
float ax = sample.ax / 8192.0f;
float ay = sample.ay / 8192.0f;
float az = sample.az / 8192.0f;
```

Output unit: g.

### Convert g to m/s^2

```c
float ax_ms2 = ax * 9.80665f;
```

### Reference Table

| Raw Value | Acceleration |
| --------: | -----------: |
|         0 |          0 g |
|      4096 |        0.5 g |
|      8192 |          1 g |
|     16384 |          2 g |
|     -8192 |         -1 g |

A stationary accelerometer normally measures
approximately 1 g in total magnitude because
of gravity.

---

### Temperature

Formula:

```text
temperature_C = raw_value / 132.48 + 25
```

### Example

```c
float temperature = sample.temp / 132.48f + 25.0f;
```

Output unit: degrees Celsius.

This represents sensor die temperature, not
necessarily ambient air temperature.

---

## Internal Driver Functions

These functions are private to icm42688p.c.

They are declared static and should not be called
directly from main.c.

| Function         | Description                   |
| ---------------- | ----------------------------- |
| cs_low()         | Selects the IMU.              |
| cs_high()        | Deselects the IMU.            |
| spi_xfer()       | Sends and receives SPI bytes. |
| reg_write()      | Writes to a sensor register.  |
| reg_read()       | Reads one sensor register.    |
| reg_read_burst() | Reads consecutive registers.  |

### SPI Communication

A typical transaction follows this sequence:

1. Set chip select LOW.
2. Transmit a register address.
3. Send or receive register data.
4. Set chip select HIGH.

The highest bit of the transmitted register
address indicates a read or write operation.

```text
Read:  address OR 0x80
Write: address AND 0x7F
```

The driver implements these operations internally.

---

## Register Reference

| Register           | Address | Purpose                              |
| ------------------ | ------- | ------------------------------------ |
| DEVICE_CONFIG      | 0x11    | Device reset and configuration.      |
| PWR_MGMT0          | 0x4E    | Sensor power management.             |
| GYRO_CONFIG0       | 0x4F    | Gyroscope range and sample rate.     |
| ACCEL_CONFIG0      | 0x50    | Accelerometer range and sample rate. |
| GYRO_ACCEL_CONFIG0 | 0x52    | Internal filter bandwidth.           |
| TEMP_DATA1         | 0x1D    | Beginning of sensor data registers.  |
| WHO_AM_I           | 0x75    | Device identification.               |

The addresses are defined by the manufacturer
in the ICM-42688-P datasheet.

---

## Debug Variables

The driver exposes several global variables that
can be inspected using a debugger.

| Variable           | Description                        |
| ------------------ | ---------------------------------- |
| g_icm_init_status  | Initialization result.             |
| g_icm_stage        | Current initialization stage.      |
| g_icm_who_am_i     | Cached device ID.                  |
| g_icm_ax, ay, az   | Raw acceleration measurements.     |
| g_icm_gx, gy, gz   | Raw angular velocity measurements. |
| g_icm_temp         | Raw temperature.                   |
| g_icm_sample_count | Number of successful sample reads. |

---

## Basic Testing Procedure

1. Initialize GPIO and SPI1.
2. Initialize the IMU.
3. Verify initialization returned ICM42688P_OK.
4. Verify WHO_AM_I equals 0x47.
5. Read sensor measurements.
6. Convert raw measurements into physical units.
7. Inspect the values through a debugger or serial output.

Keep actuators and propulsion hardware disconnected
during standalone IMU testing.

---

## Limitations

- No automatic gyroscope bias calibration.
- No automatic accelerometer calibration.
- No sensor fusion or absolute orientation estimation.
- No FIFO support.
- No data-ready interrupt integration.
- No NULL pointer validation in read_sample().
- Blocking SPI communication.

The driver retrieves measurements in the sensor's
native coordinate system.

---

## References

- TDK ICM-42688-P Datasheet:
  https://invensense.tdk.com/wp-content/uploads/2022/12/DS-000347-ICM-42688-P-v1.7.pdf

- Original HTL calibration-board project:
  https://github.com/htl-stp-ecer/calibration-board

- Original driver directory:
  https://github.com/htl-stp-ecer/calibration-board/tree/main/Firmware/drivers/icm42688p

- STM32F7 HAL:
  https://github.com/STMicroelectronics/stm32f7xx-hal-driver
