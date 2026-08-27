#pragma once

#ifndef PROTON_MOTOR_H_
#define PROTON_MOTOR_H_

#include <mutex>
#include <driver/gpio.h>
#include <driver/ledc.h>

// Simple DRV8833 motor abstraction using LEDC (PWM) for speed control.
// NOTE: GPIO pin assignments are PLACEHOLDERS and must be configured in Kconfig/config.h

class ProtonMotor {
public:
    ProtonMotor();
    ~ProtonMotor();

    void Init();

    // speed: 0-100
    void Forward(int speed = 60);
    void Backward(int speed = 60);
    void Left(int speed = 60);
    void Right(int speed = 60);
    void Stop();

private:
    std::mutex lock_;
    void setMotorPins(bool a1, bool a2, bool b1, bool b2, int duty);

    // LEDC channel/timer configuration used for PWM outputs
    static constexpr ledc_timer_bit_t kTimerResolution = LEDC_TIMER_8_BIT;
    static constexpr ledc_mode_t kTimerMode = LEDC_HIGH_SPEED_MODE;
    static constexpr ledc_timer_t kTimer = LEDC_TIMER_0;
    static constexpr int kFreqHz = 20000; // 20kHz PWM

    static constexpr ledc_channel_t kChA1 = LEDC_CHANNEL_0;
    static constexpr ledc_channel_t kChA2 = LEDC_CHANNEL_1;
    static constexpr ledc_channel_t kChB1 = LEDC_CHANNEL_2;
    static constexpr ledc_channel_t kChB2 = LEDC_CHANNEL_3;

    int last_duty_ = 0; // 0-255 (8-bit)
};

#endif // PROTON_MOTOR_H_
