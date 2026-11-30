#include <stdio.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_smartconfig.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_netif.h"
#include "esp_http_client.h"
#include "esp_sntp.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "rom/ets_sys.h"
#include "driver/ledc.h"
#include "cJSON.h"
#include "sdkconfig.h"
#include "schedule.h"
#include "command.h"
#include "feed_report.h"

/* Wi-Fi: credenciais recebidas pelo app ESP-Touch (SmartConfig) e salvas na NVS */
/* Modo de teste: se existir main/wifi_dev.h (veja wifi_dev.h.example),
 * usa SSID/senha fixos e ignora o SmartConfig. */
#if __has_include("wifi_dev.h")
#include "wifi_dev.h"
#endif
#if defined(WIFI_DEV_SSID) && defined(WIFI_DEV_PASS)
#define WIFI_DEV_MODE 1
#else
#define WIFI_DEV_MODE 0
#endif
#define WIFI_RESET_GPIO     GPIO_NUM_0   /* botão BOOT: segure 3 s (placa ligada) p/ apagar o Wi-Fi salvo */
#define WIFI_RESET_HOLD_MS  3000
#define WIFI_MAX_RETRY      10           /* tentativas antes de voltar ao modo de configuração */
#define SMARTCONFIG_WINDOW_MS (3 * 60 * 1000)

static volatile bool g_time_synced = false;

#define TRIG_PIN GPIO_NUM_26
#define ECHO_PIN GPIO_NUM_27
#define TIMEOUT_US 3000

#define DHT_PIN GPIO_NUM_32

/* URL e token vêm do sdkconfig (idf.py menuconfig → "Alimentador 3000"), que não é versionado. */
#define SCHEDULE_API_URL CONFIG_ALIMENTADOR_API_BASE_URL "/api/v1/ingest/schedules"
#define API_URL          CONFIG_ALIMENTADOR_API_BASE_URL "/api/v1/ingest/telemetry"
#define COMMANDS_API_URL CONFIG_ALIMENTADOR_API_BASE_URL "/api/v1/ingest/commands"
#define EVENTS_API_URL   CONFIG_ALIMENTADOR_API_BASE_URL "/api/v1/ingest/events"
#define TOKEN            CONFIG_ALIMENTADOR_DEVICE_TOKEN

#define RESERVOIR_HEIGHT_CM 30.0f

#define SERVO_GPIO       GPIO_NUM_25
#define SERVO_FREQ_HZ    50
#define SERVO_MIN_US     500
#define SERVO_MAX_US     2400
#define SERVO_OPEN_MS    3000
#define CHECK_INTERVAL_MS 30000

/* Agendamentos e estado de disparo: lógica em components/schedule (spec 007).
 * Só a feeder_task acessa estas variáveis. */
static schedule_list_t g_schedules;
static feeder_state_t  g_feeder_state;

static const char *TAG = "ALIMENTATRON";
static EventGroupHandle_t wifi_event_group;
const int CONNECTED_BIT = BIT0;
static const int ESPTOUCH_DONE_BIT = BIT1;

static int           s_retry = 0;
static volatile bool s_provisioning = false;

/* ---------- Wi-Fi ---------- */

static bool wifi_has_saved_credentials(void) {
    wifi_config_t cfg = {0};
    if (esp_wifi_get_config(WIFI_IF_STA, &cfg) != ESP_OK) return false;
    return cfg.sta.ssid[0] != '\0';
}

/* Modo de configuração: espera o app ESP-Touch enviar SSID/senha.
 * Se ninguém configurar dentro da janela e já houver uma rede salva,
 * volta a tentar a rede salva (ex.: o roteador só estava desligado). */
static void smartconfig_task(void *arg) {
    while (1) {
        ESP_LOGW(TAG, "Modo de configuracao Wi-Fi: abra o app ESP-Touch no celular");
        xEventGroupClearBits(wifi_event_group, ESPTOUCH_DONE_BIT);
        ESP_ERROR_CHECK(esp_smartconfig_set_type(SC_TYPE_ESPTOUCH));
        smartconfig_start_config_t sc_cfg = SMARTCONFIG_START_CONFIG_DEFAULT();
        ESP_ERROR_CHECK(esp_smartconfig_start(&sc_cfg));

        EventBits_t bits = xEventGroupWaitBits(wifi_event_group, ESPTOUCH_DONE_BIT,
                                               true, false, pdMS_TO_TICKS(SMARTCONFIG_WINDOW_MS));
        esp_smartconfig_stop();

        if (bits & ESPTOUCH_DONE_BIT) {
            ESP_LOGI(TAG, "Wi-Fi configurado e salvo.");
            break;
        }
        if (wifi_has_saved_credentials()) {
            ESP_LOGI(TAG, "Sem configuracao nova, tentando a rede salva de novo...");
            s_retry = 0;
            s_provisioning = false;
            esp_wifi_connect();
            break;
        }
    }
    s_provisioning = false;
    vTaskDelete(NULL);
}

static void start_provisioning(void) {
    if (s_provisioning) return;
    s_provisioning = true;
    xTaskCreate(smartconfig_task, "smartconfig", 4096, NULL, 3, NULL);
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        if (wifi_has_saved_credentials()) esp_wifi_connect();
        else start_provisioning();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_event_group, CONNECTED_BIT);
        if (s_provisioning) return;  /* SmartConfig cuida da conexão */
        if (WIFI_DEV_MODE) {          /* modo teste: só reconecta */
            ESP_LOGW(TAG, "Wi-Fi (teste) caiu, reconectando...");
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_wifi_connect();
            return;
        }
        if (++s_retry <= WIFI_MAX_RETRY) {
            ESP_LOGW(TAG, "Wi-Fi caiu, tentando de novo (%d/%d)", s_retry, WIFI_MAX_RETRY);
            esp_wifi_connect();
        } else {
            ESP_LOGE(TAG, "Nao foi possivel conectar na rede salva.");
            start_provisioning();
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        s_retry = 0;
        xEventGroupSetBits(wifi_event_group, CONNECTED_BIT);
    } else if (event_base == SC_EVENT && event_id == SC_EVENT_GOT_SSID_PSWD) {
        smartconfig_event_got_ssid_pswd_t *evt = (smartconfig_event_got_ssid_pswd_t *)event_data;
        wifi_config_t cfg = {0};
        memcpy(cfg.sta.ssid, evt->ssid, sizeof(cfg.sta.ssid));
        memcpy(cfg.sta.password, evt->password, sizeof(cfg.sta.password));
        cfg.sta.bssid_set = evt->bssid_set;
        if (cfg.sta.bssid_set) memcpy(cfg.sta.bssid, evt->bssid, sizeof(cfg.sta.bssid));

        ESP_LOGI(TAG, "Recebido do app: rede \"%s\"", (char *)cfg.sta.ssid);
        esp_wifi_disconnect();
        /* WIFI_STORAGE_FLASH (padrão) grava na NVS: sobrevive a reinícios */
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
        s_retry = 0;
        esp_wifi_connect();
    } else if (event_base == SC_EVENT && event_id == SC_EVENT_SEND_ACK_DONE) {
        xEventGroupSetBits(wifi_event_group, ESPTOUCH_DONE_BIT);
    }
}

/* Segurar o botão BOOT (GPIO0) por 3 s com a placa ligada apaga a rede salva
 * e reinicia em modo de configuração. (Segurar no momento de ligar não serve:
 * GPIO0 em nível baixo no reset entra no modo de gravação do ESP32.) */
static void wifi_reset_button_task(void *arg) {
    gpio_config_t btn = {
        .pin_bit_mask = (1ULL << WIFI_RESET_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&btn);

    int held = 0;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (gpio_get_level(WIFI_RESET_GPIO) == 0) {
            held += 100;
            if (held >= WIFI_RESET_HOLD_MS) {
                ESP_LOGW(TAG, "Botao BOOT segurado: apagando Wi-Fi salvo e reiniciando");
                esp_wifi_restore();
                vTaskDelay(pdMS_TO_TICKS(200));
                esp_restart();
            }
        } else {
            held = 0;
        }
    }
}

void wifi_init_sta(void) {
    esp_netif_init();
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_event_group = xEventGroupCreate();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(SC_EVENT, ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler, NULL, NULL));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

#if WIFI_DEV_MODE
    /* RAM: não sobrescreve a rede salva pelo app na flash */
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    wifi_config_t dev_cfg = {
        .sta = { .ssid = WIFI_DEV_SSID, .password = WIFI_DEV_PASS },
    };
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &dev_cfg));
    ESP_LOGW(TAG, "MODO TESTE: usando Wi-Fi fixo do wifi_dev.h");
#endif

    ESP_ERROR_CHECK(esp_wifi_start());
#if !WIFI_DEV_MODE
    xTaskCreate(wifi_reset_button_task, "wifi_reset_btn", 2048, NULL, 2, NULL);
#endif

    if (wifi_has_saved_credentials()) {
        wifi_config_t saved = {0};
        esp_wifi_get_config(WIFI_IF_STA, &saved);
        ESP_LOGI(TAG, "Conectando a rede salva \"%s\"...", (char *)saved.sta.ssid);
    }
}

/* ---------- NTP ---------- */

/* Chamado pelo SNTP a cada sincronização bem-sucedida. */
static void on_time_synced(struct timeval *tv) {
    (void)tv;
    if (!g_time_synced) {
        ESP_LOGI(TAG, "Tempo sincronizado.");
    }
    g_time_synced = true;
}

/* REQ-FWS-01 e REQ-FWS-09: inicia o SNTP em segundo plano. Os agendamentos só
 * são avaliados depois da primeira sincronização real (g_time_synced). */
static void sync_time(void) {
    setenv("TZ", CONFIG_ALIMENTADOR_TZ, 1);
    tzset();

    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    sntp_set_time_sync_notification_cb(on_time_synced);
    esp_sntp_init();

    int retry = 0;
    while (!g_time_synced && retry++ < 20) {
        ESP_LOGI(TAG, "Aguardando NTP... (%d/20)", retry);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    if (!g_time_synced) {
        ESP_LOGW(TAG, "NTP ainda sem resposta; agendamentos pausados até sincronizar.");
    }
}

/* ---------- HC-SR04 ---------- */

void hcsr04_init(void) {
    gpio_config_t trig = {
        .pin_bit_mask = (1ULL << TRIG_PIN),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&trig);

    gpio_config_t echo = {
        .pin_bit_mask = (1ULL << ECHO_PIN),
        .mode = GPIO_MODE_INPUT,
    };
    gpio_config(&echo);
}

float hcsr04_read_cm(void) {
    gpio_set_level(TRIG_PIN, 0);
    ets_delay_us(2);
    gpio_set_level(TRIG_PIN, 1);
    ets_delay_us(10);
    gpio_set_level(TRIG_PIN, 0);

    int64_t start = esp_timer_get_time();
    while (gpio_get_level(ECHO_PIN) == 0) {
        if ((esp_timer_get_time() - start) > TIMEOUT_US) return -1;
    }

    int64_t echo_start = esp_timer_get_time();
    while (gpio_get_level(ECHO_PIN) == 1) {
        if ((esp_timer_get_time() - echo_start) > TIMEOUT_US) return -1;
    }
    int64_t echo_end = esp_timer_get_time();

    return ((echo_end - echo_start) * 0.0343f) / 2.0f;
}

/* ---------- DHT11 ---------- */

esp_err_t dht11_read(float *temperature, float *humidity) {
    uint8_t data[5] = {0};

    gpio_set_direction(DHT_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(DHT_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(DHT_PIN, 1);
    ets_delay_us(30);
    gpio_set_direction(DHT_PIN, GPIO_MODE_INPUT);

    int timeout = 0;
    while (gpio_get_level(DHT_PIN) == 1) { ets_delay_us(1); if (++timeout > 100) return ESP_FAIL; }
    while (gpio_get_level(DHT_PIN) == 0) { ets_delay_us(1); if (++timeout > 100) return ESP_FAIL; }
    while (gpio_get_level(DHT_PIN) == 1) { ets_delay_us(1); if (++timeout > 100) return ESP_FAIL; }

    for (int i = 0; i < 40; i++) {
        timeout = 0;
        while (gpio_get_level(DHT_PIN) == 0) { ets_delay_us(1); if (++timeout > 100) return ESP_FAIL; }

        ets_delay_us(35);
        data[i / 8] <<= 1;
        if (gpio_get_level(DHT_PIN) == 1) {
            data[i / 8] |= 1;
            while (gpio_get_level(DHT_PIN) == 1) { ets_delay_us(1); if (++timeout > 100) return ESP_FAIL; }
        }
    }

    if (data[4] != ((data[0] + data[1] + data[2] + data[3]) & 0xFF))
        return ESP_FAIL;

    *humidity    = data[0];
    *temperature = data[2];

    return ESP_OK;
}

/* ---------- Servo ---------- */

static uint32_t servo_angle_to_duty(uint8_t angle) {
    uint32_t max_duty = (1 << 14) - 1;
    uint32_t pulse_us = SERVO_MIN_US + ((SERVO_MAX_US - SERVO_MIN_US) * angle / 180);
    return (pulse_us * max_duty) / (1000000 / SERVO_FREQ_HZ);
}

void servo_init(void) {
    ledc_timer_config_t timer = {
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .timer_num       = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_14_BIT,
        .freq_hz         = SERVO_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&timer);

    ledc_channel_config_t channel = {
        .gpio_num   = SERVO_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel    = LEDC_CHANNEL_0,
        .timer_sel  = LEDC_TIMER_0,
        .duty       = servo_angle_to_duty(0),
        .hpoint     = 0,
    };
    ledc_channel_config(&channel);
}

void servo_set_angle(uint8_t angle) {
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, servo_angle_to_duty(angle));
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

/* GET com o token do dispositivo. Retorna o status HTTP (0 se não conectou)
 * e grava em buf, terminado em '\0', até cap - 1 bytes. */
static int http_get(const char *url, char *buf, size_t cap, int *len) {
    esp_http_client_config_t config = {
        .url        = url,
        .method     = HTTP_METHOD_GET,
        .timeout_ms = 10000,
        .keep_alive_enable = false,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "X-Device-Token", TOKEN);
    esp_http_client_set_header(client, "Connection", "close");

    int status = 0;
    *len = 0;
    if (esp_http_client_open(client, 0) == ESP_OK) {
        esp_http_client_fetch_headers(client);
        status = esp_http_client_get_status_code(client);
        *len = esp_http_client_read_response(client, buf, (int)cap - 1);
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    buf[*len > 0 ? *len : 0] = '\0';
    return status;
}

/* POST de um JSON com o token do dispositivo. Retorna o status HTTP (0 se falhou). */
static int http_post_json(const char *url, const char *body) {
    esp_http_client_config_t config = {
        .url                   = url,
        .method                = HTTP_METHOD_POST,
        .timeout_ms            = 10000,
        .disable_auto_redirect = true,
        .keep_alive_enable     = false,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Accept", "application/json");
    esp_http_client_set_header(client, "X-Device-Token", TOKEN);
    esp_http_client_set_header(client, "Connection", "close");
    esp_http_client_set_post_field(client, body, (int)strlen(body));

    int status = 0;
    if (esp_http_client_perform(client) == ESP_OK) {
        status = esp_http_client_get_status_code(client);
    }
    esp_http_client_cleanup(client);
    return status;
}

static void fetch_schedules(void) {
    static char response[SCHEDULE_RESPONSE_MAX];
    int response_len = 0;
    int status = http_get(SCHEDULE_API_URL, response, sizeof(response), &response_len);

    /* REQ-FWS-06: em qualquer falha, mantém a última lista válida. */
    if (status != 200 || response_len <= 0) {
        ESP_LOGW(TAG, "Falha ao buscar schedules (HTTP %d, %d bytes)", status, response_len);
        return;
    }

    if (!schedule_parse_json(response, (size_t)response_len, &g_schedules)) {
        ESP_LOGE(TAG, "JSON inválido");
        return;
    }

    for (size_t i = 0; i < g_schedules.count; i++) {
        ESP_LOGI(TAG, "Schedule carregado: %02d:%02d (dias 0x%02x)",
                 g_schedules.items[i].hour, g_schedules.items[i].minute,
                 g_schedules.items[i].days_mask);
    }
    ESP_LOGI(TAG, "Total schedules ativos: %d", (int)g_schedules.count);
}

/* REQ-FWS-10: o estado dos disparos do dia sobrevive a reinícios. */
#define FEEDER_NVS_NAMESPACE "feeder"
#define FEEDER_NVS_KEY       "state"

static void feeder_state_load(void) {
    nvs_handle_t h;
    feeder_state_t blob;
    size_t len = sizeof(blob);

    if (nvs_open(FEEDER_NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
        feeder_state_restore(NULL, 0, &g_feeder_state);   /* primeira vez: estado zerado */
        return;
    }
    esp_err_t err = nvs_get_blob(h, FEEDER_NVS_KEY, &blob, &len);
    nvs_close(h);

    if (err != ESP_OK || !feeder_state_restore(&blob, len, &g_feeder_state)) {
        ESP_LOGW(TAG, "Estado de disparos ausente ou inválido na NVS; começando do zero.");
    }
}

static void feeder_state_save(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(FEEDER_NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, FEEDER_NVS_KEY, &g_feeder_state, sizeof(g_feeder_state));
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao gravar estado na NVS: %s", esp_err_to_name(err));
    }
}

/* Se um agendamento deve disparar agora, retorna true e o agendamento em *fired. */
static bool should_feed_now(schedule_t *fired) {
    time_t now;
    struct tm t;
    time(&now);
    localtime_r(&now, &t);

    int32_t fired_id = 0;
    bool fire = feeder_should_fire(&g_schedules, &t, g_time_synced, &g_feeder_state, &fired_id);
    if (fire) {
        ESP_LOGI(TAG, "Agendamento %ld disparado", (long)fired_id);
        feeder_state_save();
        *fired = (schedule_t){ .id = fired_id, .portion_grams = SCHEDULE_DEFAULT_PORTION_GRAMS };
        for (size_t i = 0; i < g_schedules.count; i++) {
            if (g_schedules.items[i].id == fired_id) {
                *fired = g_schedules.items[i];
                break;
            }
        }
    }
    return fire;
}

/* ---------- HTTP ---------- */

static void send_telemetry(float reservoir_cm, float bowl_cm,
                           float temperature, float humidity) {
    char read_at[20];
    time_t now;
    struct tm timeinfo;
    time(&now);
    localtime_r(&now, &timeinfo);
    strftime(read_at, sizeof(read_at), "%Y-%m-%d %H:%M:%S", &timeinfo);

    char payload[256];
    snprintf(payload, sizeof(payload),
        "{"
        "\"reservoir_level_cm\":%.1f,"
        "\"bowl_level_cm\":%.1f,"
        "\"temperature\":%.1f,"
        "\"humidity\":%.1f,"
        "\"battery_voltage\":0.0,"
        "\"read_at\":\"%s\""
        "}",
        reservoir_cm, bowl_cm, temperature, humidity, read_at);

    ESP_LOGI(TAG, "Payload: %s", payload);

    esp_http_client_config_t config = {
        .url                   = API_URL,
        .method                = HTTP_METHOD_POST,
        .timeout_ms            = 10000,
        .buffer_size           = 1024,
        .buffer_size_tx        = 1024,
        .disable_auto_redirect = true,
        .keep_alive_enable     = false,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "X-Device-Token", TOKEN);
    esp_http_client_set_header(client, "Connection", "close");
    esp_http_client_set_post_field(client, payload, strlen(payload));

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK)
        ESP_LOGI(TAG, "HTTP %d", esp_http_client_get_status_code(client));
    else
        ESP_LOGE(TAG, "Erro HTTP: %s", esp_err_to_name(err));

    esp_http_client_cleanup(client);
}

/* ---------- Alimentação ---------- */

static void dispense(void) {
    servo_set_angle(90);
    vTaskDelay(pdMS_TO_TICKS(SERVO_OPEN_MS));
    servo_set_angle(0);
}

/* Spec 004: busca um comando manual, executa uma única vez e confirma.
 * Se a confirmação falhar, o comando volta na próxima consulta e é só
 * reconfirmado, sem acionar o servo de novo (REQ-FEED-09). */
static command_history_t g_command_history;

static void check_manual_command(void) {
    static char response[COMMAND_RESPONSE_MAX];
    int len = 0;
    if (http_get(COMMANDS_API_URL, response, sizeof(response), &len) != 200 || len <= 0) {
        return;
    }

    feed_command_t cmd;
    if (!command_parse_json(response, (size_t)len, &cmd)) {
        return;
    }

    if (command_already_done(&g_command_history, cmd.id)) {
        ESP_LOGW(TAG, "Comando %ld já executado; reenviando confirmação", (long)cmd.id);
    } else {
        ESP_LOGI(TAG, "Comando manual %ld: alimentando...", (long)cmd.id);
        dispense();
        command_mark_done(&g_command_history, cmd.id);
    }

    char url[sizeof(COMMANDS_API_URL) + 32];
    snprintf(url, sizeof(url), COMMANDS_API_URL "/%ld/result", (long)cmd.id);
    int status = http_post_json(url, "{\"status\":\"success\"}");
    /* 409: a API já considera o comando encerrado; não há o que reenviar. */
    if (status != 200 && status != 409) {
        ESP_LOGW(TAG, "Falha ao confirmar comando %ld (HTTP %d); tento de novo", (long)cmd.id, status);
    }
}

/* Spec 009: refeições agendadas ainda não registradas na API (só RAM, Q1). */
static feed_report_queue_t g_feed_reports;

/* Envia o registro mais antigo da fila. Só remove depois de a API confirmar
 * (201 novo, 200 repetido) ou recusar de vez (422: inválido, não adianta reenviar). */
static void send_pending_feed_report(void) {
    feed_report_t report;
    if (!feed_report_peek(&g_feed_reports, &report)) {
        return;
    }

    char body[FEED_REPORT_JSON_MAX];
    if (feed_report_json(&report, body, sizeof(body)) == 0) {
        ESP_LOGE(TAG, "Registro de refeição não coube no buffer; descartado");
        feed_report_pop(&g_feed_reports);
        return;
    }

    int status = http_post_json(EVENTS_API_URL, body);
    if (status == 200 || status == 201 || status == 422) {
        if (status == 422) {
            ESP_LOGW(TAG, "API recusou o registro de refeição: %s", body);
        }
        feed_report_pop(&g_feed_reports);
    } else {
        ESP_LOGW(TAG, "Falha ao registrar refeição (HTTP %d); %u na fila",
                 status, (unsigned)g_feed_reports.count);
    }
}

/* ---------- Feeder Task ---------- */

void feeder_task(void *pvParameter) {
    servo_init();
    servo_set_angle(0);
    feeder_state_load();

    // Espera Wi-Fi antes de buscar schedules
    xEventGroupWaitBits(wifi_event_group, CONNECTED_BIT, false, true, portMAX_DELAY);

    /* Não espera o NTP: comandos manuais não dependem do relógio (REQ-FEED-10).
     * Os agendamentos só disparam com relógio válido (REQ-FWS-01). */
    ESP_LOGI(TAG, "Feeder pronto.");

    while (1) {
        // Atualiza schedules da API periodicamente
        fetch_schedules();

        if (g_schedules.count == 0) {
            ESP_LOGI(TAG, "Nenhum agendamento ativo.");
        }

        // Loop de checagem a cada 30s
        for (int i = 0; i < (CHECK_INTERVAL_MS / 5000); i++) {
            vTaskDelay(pdMS_TO_TICKS(5000)); // checa a cada 5s

            check_manual_command();   /* REQ-FEED-08 */

            schedule_t fired;
            if (should_feed_now(&fired)) {
                ESP_LOGI(TAG, "Horário bateu! Alimentando...");
                dispense();
                feed_report_t report = {
                    .schedule_id   = fired.id,
                    .portion_grams = fired.portion_grams,
                    .executed_at   = time(NULL),
                };
                feed_report_push(&g_feed_reports, &report);   /* REQ-HIST-01 */
            }

            send_pending_feed_report();   /* REQ-HIST-02: um por ciclo */
        }
    }
}


/* ---------- Task principal ---------- */

void telemetry_task(void *pvParameter) {
    hcsr04_init();

    xEventGroupWaitBits(wifi_event_group, CONNECTED_BIT, false, true, portMAX_DELAY);
    ESP_LOGI(TAG, "Wi-Fi ok, sincronizando tempo...");
    sync_time();

    while (1) {
        // HC-SR04
        float dist_raw = hcsr04_read_cm();
        if (dist_raw < 0 || dist_raw > RESERVOIR_HEIGHT_CM) {
            ESP_LOGW(TAG, "HC-SR04: leitura fora do range (%.1f cm) — pulando", dist_raw);
            vTaskDelay(pdMS_TO_TICKS(3000));
            continue;
        }
        ESP_LOGI(TAG, "HC-SR04: distância bruta = %.1f cm", dist_raw);
        float reservoir_cm = RESERVOIR_HEIGHT_CM - dist_raw;

        // DHT11
        float temperature = 0, humidity = 0;
        esp_err_t dht_status = dht11_read(&temperature, &humidity);
        if (dht_status != ESP_OK) {
            ESP_LOGW(TAG, "DHT11: falha na leitura");
        } else {
            ESP_LOGI(TAG, "DHT11: temp=%.1f°C | hum=%.1f%%", temperature, humidity);
        }

        ESP_LOGI(TAG, "reservoir=%.1f cm | temp=%.1f | hum=%.1f",
                 reservoir_cm,
                 dht_status == ESP_OK ? temperature : 0,
                 dht_status == ESP_OK ? humidity    : 0);

        send_telemetry(
            reservoir_cm,
            0.0f,
            dht_status == ESP_OK ? temperature : 0,
            dht_status == ESP_OK ? humidity    : 0
        );

        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

void app_main(void) {
    printf("\nESP-IDF version: %s\n", IDF_VER);

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    if (strlen(TOKEN) == 0) {
        ESP_LOGE(TAG, "Token do dispositivo vazio: configure em idf.py menuconfig -> Alimentador 3000");
    }

    wifi_init_sta();
    xTaskCreate(&telemetry_task, "telemetry_task", 8192, NULL, 5, NULL);
    xTaskCreate(&feeder_task,    "feeder_task",    8192, NULL, 5, NULL);
}