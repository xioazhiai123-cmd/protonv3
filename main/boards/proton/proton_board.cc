#include "wifi_board.h"
#include "application.h"
#include "config.h"
#include "proton_motor.h"
#include "proton_sensor.h"
#include "proton_battery.h"
#include "proton_display.h"
#include <esp_log.h>
#include <driver/i2c_master.h>
#include "mcp_server.h"
#include "lamp_controller.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <cJSON.h>

#define TAG "ProtonBoard"

class ProtonBoard : public WifiBoard {
private:
    ProtonMotor motor_;
    ProtonSensor sensor_;
    ProtonBattery battery_;
    ProtonDisplay display_wrapper_;
    LampController* lamp_ = nullptr;

    void InitializeI2c() {
        i2c_master_bus_config_t i2c_bus_cfg = {
            .i2c_port = I2C_NUM_0,
            .sda_io_num = DISPLAY_SDA_PIN,
            .scl_io_num = DISPLAY_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_cfg, &i2c_bus_));
    }

    i2c_master_bus_handle_t i2c_bus_ = nullptr;

    // Simple UDP listener that accepts JSON commands and forwards them to MCP handlers/motor.
    static void UdpListenerTask(void* arg) {
        ProtonBoard* self = static_cast<ProtonBoard*>(arg);
        const int port = 9000; // configurable in Kconfig in future
        int sockfd = socket(AF_INET, SOCK_DGRAM, 0);
        if (sockfd < 0) {
            ESP_LOGE(TAG, "UDP socket create failed");
            vTaskDelete(NULL);
            return;
        }
        struct sockaddr_in servaddr;
        memset(&servaddr, 0, sizeof(servaddr));
        servaddr.sin_family = AF_INET;
        servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
        servaddr.sin_port = htons(port);
        if (bind(sockfd, (struct sockaddr*)&servaddr, sizeof(servaddr)) < 0) {
            ESP_LOGE(TAG, "UDP bind failed on port %d", port);
            close(sockfd);
            vTaskDelete(NULL);
            return;
        }
        ESP_LOGI(TAG, "UDP listener started on port %d", port);
        char buf[1024];
        while (true) {
            ssize_t n = recv(sockfd, buf, sizeof(buf)-1, 0);
            if (n <= 0) {
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }
            buf[n] = '\0';
            cJSON* root = cJSON_Parse(buf);
            if (!root) {
                ESP_LOGW(TAG, "Invalid JSON received via UDP");
                continue;
            }
            cJSON* type = cJSON_GetObjectItem(root, "type");
            cJSON* cmd = cJSON_GetObjectItem(root, "cmd");
            if (type && cJSON_IsString(type) && strcmp(type->valuestring, "action") == 0 && cmd && cJSON_IsString(cmd)) {
                const char* action = cmd->valuestring;
                ESP_LOGI(TAG, "UDP action received: %s", action);
                if (strcmp(action, "forward") == 0) self->motor_.Forward();
                else if (strcmp(action, "back") == 0 || strcmp(action, "backward") == 0) self->motor_.Backward();
                else if (strcmp(action, "left") == 0) self->motor_.Left();
                else if (strcmp(action, "right") == 0) self->motor_.Right();
                else if (strcmp(action, "stop") == 0) self->motor_.Stop();
                else if (strcmp(action, "turn_on_light") == 0 && self->lamp_) { self->lamp_->turn_on(); }
                else if (strcmp(action, "turn_off_light") == 0 && self->lamp_) { self->lamp_->turn_off(); }
            }
            cJSON_Delete(root);
        }
        close(sockfd);
        vTaskDelete(NULL);
    }

    void InitializeTools() {
        auto& mcp = McpServer::GetInstance();

        mcp.AddTool("self.proton.move_forward", "Move proton forward", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            motor_.Forward();
            return true;
        });
        mcp.AddTool("self.proton.move_backward", "Move proton backward", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            motor_.Backward();
            return true;
        });
        mcp.AddTool("self.proton.turn_left", "Turn left", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            motor_.Left();
            return true;
        });
        mcp.AddTool("self.proton.turn_right", "Turn right", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            motor_.Right();
            return true;
        });
        mcp.AddTool("self.proton.stop", "Stop motors", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            motor_.Stop();
            return true;
        });
        mcp.AddTool("self.proton.get_battery", "Get battery percentage", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            int pct = battery_.GetPercentage();
            return std::to_string(pct);
        });
        mcp.AddTool("self.proton.get_light_state", "Get current light state", PropertyList(), [this](const PropertyList&) -> ReturnValue {
            auto s = sensor_.GetLightState();
            switch (s) {
                case LightState::LIGHT_NORMAL: return std::string("normal");
                case LightState::DARKNESS_DETECTED: return std::string("darkness_detected");
                case LightState::WAITING_FOR_USER: return std::string("waiting_for_user");
                case LightState::LIGHT_ON: return std::string("light_on");
                case LightState::USER_REJECTED: return std::string("user_rejected");
            }
            return std::string("unknown");
        });

        // LampController (reuses common implementation which registers its own tools)
        if (LIGHT_RELAY_GPIO != GPIO_NUM_NC) {
            lamp_ = new LampController(LIGHT_RELAY_GPIO);
        }

        // Start UDP listener task for fallback commands
        xTaskCreate(UdpListenerTask, "proton_udp", 4096, this, 5, NULL);
    }

public:
    ProtonBoard() {
        ESP_LOGI(TAG, "ProtonBoard constructor");
        InitializeI2c();
        motor_.Init();
        sensor_.Init();
        battery_.Init();
        display_wrapper_.Init();
        InitializeTools();

        // Hook up LDR darkness callback to ask via XiaoZhi when appropriate.
        sensor_.SetDarknessCallback([this]() {
            ESP_LOGI(TAG, "Darkness callback triggered - scheduling user confirmation via Application");
            // Schedule a UI/voice action via Application so the XiaoZhi core can ask the user.
            Application::GetInstance().Schedule([](void*){
                // This lambda runs in the application context — you should implement a proper prompt/confirmation
                // using existing XiaoZhi TTS/MCP APIs. For now, log and set state to WAITING_FOR_USER.
                ESP_LOGI(TAG, "(Placeholder) Should ask user: 'Would you like me to turn on the light?'");
            }, nullptr);
        });
    }

    virtual AudioCodec* GetAudioCodec() override {
        static NoAudioCodecSimplex audio_codec(
            AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK,
            AUDIO_I2S_SPK_GPIO_DOUT, AUDIO_I2S_MIC_GPIO_SCK,
            AUDIO_I2S_MIC_GPIO_WS, AUDIO_I2S_MIC_GPIO_DIN);
        return &audio_codec;
    }

    virtual Display* GetDisplay() override {
        return WifiBoard::GetDisplay();
    }

    virtual void StartNetwork() override {
        WifiBoard::StartNetwork();
    }

    virtual NetworkInterface* GetNetwork() override {
        return WifiBoard::GetNetwork();
    }

    virtual std::string GetBoardType() override { return "proton"; }

    virtual std::string GetBoardJson() override { return "{\"board\":\"proton\"}"; }

    virtual std::string GetDeviceStatusJson() override { return "{}"; }

    virtual void SetPowerSaveLevel(PowerSaveLevel level) override { WifiBoard::SetPowerSaveLevel(level); }
};

DECLARE_BOARD(ProtonBoard);
