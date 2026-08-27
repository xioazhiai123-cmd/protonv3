#include "proton_motor.h"
#include "config.h"
#include <esp_log.h>

static const char* TAG = "ProtonMotor";

ProtonMotor::ProtonMotor() {}
ProtonMotor::~ProtonMotor() {}

void ProtonMotor::Init() {
    // Configure LEDC timer
    ledc_timer_config_t ledc_timer = {};
    ledc_timer.speed_mode = kTimerMode;
    ledc_timer.timer_num = kTimer;
    ledc_timer.duty_resolution = kTimerResolution;
    ledc_timer.freq_hz = kFreqHz;
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer));

    // Configure channels (map to GPIO placeholders)
    ledc_channel_config_t ch = {};

    ch.gpio_num = MOTOR_A_IN1;
    ch.speed_mode = kTimerMode;
    ch.channel = kChA1;
    ch.intr_type = LEDC_INTR_DISABLE;
    ch.timer_sel = kTimer;
    ch.duty = 0;
    ESP_ERROR_CHECK(ledc_channel_config(&ch));

    ch.gpio_num = MOTOR_A_IN2;
    ch.channel = kChA2;
    ESP_ERROR_CHECK(ledc_channel_config(&ch));

    ch.gpio_num = MOTOR_B_IN1;
    ch.channel = kChB1;
    ESP_ERROR_CHECK(ledc_channel_config(&ch));

    ch.gpio_num = MOTOR_B_IN2;
    ch.channel = kChB2;
    ESP_ERROR_CHECK(ledc_channel_config(&ch));

    // Ensure initial stop state
    Stop();
    ESP_LOGI(TAG, "Motor PWM (LEDC) initialized on placeholder pins");
}

void ProtonMotor::setMotorPins(bool a1, bool a2, bool b1, bool b2, int duty) {
    // duty: 0-100 mapped to LEDC duty
    if (duty < 0) duty = 0;
    if (duty > 100) duty = 100;
    uint32_t max = (1 << kTimerResolution) - 1;
    uint32_t ledc_duty = (uint32_t)((duty * max) / 100);

    // set A1
    if (a1) {
        ESP_ERROR_CHECK(ledc_set_duty(kTimerMode, kChA1, ledc_duty));
        ESP_ERROR_CHECK(ledc_update_duty(kTimerMode, kChA1));
    } else {
        ESP_ERROR_CHECK(ledc_set_duty(kTimerMode, kChA1, 0));
        ESP_ERROR_CHECK(ledc_update_duty(kTimerMode, kChA1));
    }
    // set A2
    if (a2) {
        ESP_ERROR_CHECK(ledc_set_duty(kTimerMode, kChA2, ledc_duty));
        ESP_ERROR_CHECK(ledc_update_duty(kTimerMode, kChA2));
    } else {
        ESP_ERROR_CHECK(ledc_set_duty(kTimerMode, kChA2, 0));
        ESP_ERROR_CHECK(ledc_update_duty(kTimerMode, kChA2));
    }
    // set B1
    if (b1) {
        ESP_ERROR_CHECK(ledc_set_duty(kTimerMode, kChB1, ledc_duty));
        ESP_ERROR_CHECK(ledc_update_duty(kTimerMode, kChB1));
    } else {
        ESP_ERROR_CHECK(ledc_set_duty(kTimerMode, kChB1, 0));
        ESP_ERROR_CHECK(ledc_update_duty(kTimerMode, kChB1));
    }
    // set B2
    if (b2) {
        ESP_ERROR_CHECK(ledc_set_duty(kTimerMode, kChB2, ledc_duty));
        ESP_ERROR_CHECK(ledc_update_duty(kTimerMode, kChB2));
    } else {
        ESP_ERROR_CHECK(ledc_set_duty(kTimerMode, kChB2, 0));
        ESP_ERROR_CHECK(ledc_update_duty(kTimerMode, kChB2));
    }

    last_duty_ = duty;
}

void ProtonMotor::Forward(int speed) {
    std::lock_guard<std::mutex> g(lock_);
    // For DRV8833, forward: A forward, B forward
    setMotorPins(true, false, true, false, speed);
}

void ProtonMotor::Backward(int speed) {
    std::lock_guard<std::mutex> g(lock_);
    setMotorPins(false, true, false, true, speed);
}

void ProtonMotor::Left(int speed) {
    std::lock_guard<std::mutex> g(lock_);
    // left turn by spinning B forward, A backward (differential)
    setMotorPins(false, true, true, false, speed);
}

void ProtonMotor::Right(int speed) {
    std::lock_guard<std::mutex> g(lock_);
    setMotorPins(true, false, false, true, speed);
}

void ProtonMotor::Stop() {
    std::lock_guard<std::mutex> g(lock_);
    setMotorPins(false, false, false, false, 0);
}
