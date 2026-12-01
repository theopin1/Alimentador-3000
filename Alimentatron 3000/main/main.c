#include <stdio.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_smartconfig.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_sntp.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "rom/ets_sys.h"
#include "driver/ledc.h"
#include "cJSON.h"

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
#define WIFI_RESET_GPIO GPIO_NUM_0 /* botão BOOT: segure 3 s (placa ligada) p/ apagar o Wi-Fi salvo */
#define WIFI_RESET_HOLD_MS 3000
#define WIFI_MAX_RETRY 10 /* tentativas antes de voltar ao modo de configuração */
#define SMARTCONFIG_WINDOW_MS (3 * 60 * 1000)

static volatile bool g_time_synced = false;

#define TRIG_PIN GPIO_NUM_4
#define ECHO_PIN GPIO_NUM_22
#define TIMEOUT_US 30000 /* igual ao pulseIn(..., 30000) do Arduino */

#define DHT_PIN GPIO_NUM_32

/* Endereço do back (Laravel). Mude só aqui.
 * Local:     "http://192.168.18.9:8000/api/v1/ingest"
 * Hospedado: "https://api.seudominio.com.br/api/v1/ingest"  (HTTPS já suportado) */
#define API_BASE "https://polar-deepskyblue-shrew-97.hostingersite.com/api/v1/ingest"
#define SCHEDULE_API_URL API_BASE "/schedules"
#define API_URL API_BASE "/telemetry"
#define COMMANDS_API_URL API_BASE "/commands"
#define COMMAND_POLL_MS 5000 /* de quanto em quanto tempo busca o botão de play */
#define TOKEN "PchoXrvdWCQSbdAw3Hnn6lkQ8H6rtxQWigqWMmR2s77sJsyicfQlMxQlBkCZPGkT"

#define RESERVOIR_HEIGHT_CM 30.0f

/* Motor DC via ponte H + LED indicador */
#define MOTOR_IN1_GPIO GPIO_NUM_26 /* IN1 (A-1A) da ponte H */
#define MOTOR_IN2_GPIO GPIO_NUM_27 /* IN2 (A-1B) da ponte H */
#define LED_GPIO GPIO_NUM_25       /* acende enquanto despeja */
#define FEED_DURATION_MS 3000      /* tempo que o motor fica ligado */
#define TRIGGER_TOLERANCE_S 30
#define CHECK_INTERVAL_MS (5 * 60 * 1000)      /* busca os agendamentos a cada 5 min */
#define TELEMETRY_INTERVAL_MS (5 * 60 * 1000)  /* envia temperatura/umidade/nível a cada 5 min */
#define SENSOR_RETRY_MS 10000                   /* se o ultrassônico falhar, tenta de novo em 10 s */

typedef struct
{
    int hour;
    int minute;
    int days_of_week[7];
    int days_count;
    bool is_active;
} Schedule;

#define MAX_SCHEDULES 10
static Schedule g_schedules[MAX_SCHEDULES];
static int g_schedule_count = 0;

static const char *TAG = "ALIMENTATRON";
static EventGroupHandle_t wifi_event_group;
const int CONNECTED_BIT = BIT0;
static const int ESPTOUCH_DONE_BIT = BIT1;

static int s_retry = 0;
static volatile bool s_provisioning = false;

/* ---------- Wi-Fi ---------- */

static bool wifi_has_saved_credentials(void)
{
    wifi_config_t cfg = {0};
    if (esp_wifi_get_config(WIFI_IF_STA, &cfg) != ESP_OK)
        return false;
    return cfg.sta.ssid[0] != '\0';
}

/* Modo de configuração: espera o app ESP-Touch enviar SSID/senha.
 * Se ninguém configurar dentro da janela e já houver uma rede salva,
 * volta a tentar a rede salva (ex.: o roteador só estava desligado). */
static void smartconfig_task(void *arg)
{
    while (1)
    {
        ESP_LOGW(TAG, "Modo de configuracao Wi-Fi: abra o app ESP-Touch no celular");
        xEventGroupClearBits(wifi_event_group, ESPTOUCH_DONE_BIT);
        ESP_ERROR_CHECK(esp_smartconfig_set_type(SC_TYPE_ESPTOUCH));
        smartconfig_start_config_t sc_cfg = SMARTCONFIG_START_CONFIG_DEFAULT();
        ESP_ERROR_CHECK(esp_smartconfig_start(&sc_cfg));

        EventBits_t bits = xEventGroupWaitBits(wifi_event_group, ESPTOUCH_DONE_BIT,
                                               true, false, pdMS_TO_TICKS(SMARTCONFIG_WINDOW_MS));
        esp_smartconfig_stop();

        if (bits & ESPTOUCH_DONE_BIT)
        {
            ESP_LOGI(TAG, "Wi-Fi configurado e salvo.");
            break;
        }
        if (wifi_has_saved_credentials())
        {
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

static void start_provisioning(void)
{
    if (s_provisioning)
        return;
    s_provisioning = true;
    xTaskCreate(smartconfig_task, "smartconfig", 4096, NULL, 3, NULL);
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
    {
        if (wifi_has_saved_credentials())
            esp_wifi_connect();
        else
            start_provisioning();
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        xEventGroupClearBits(wifi_event_group, CONNECTED_BIT);
        if (s_provisioning)
            return; /* SmartConfig cuida da conexão */
        if (WIFI_DEV_MODE)
        { /* modo teste: só reconecta */
            ESP_LOGW(TAG, "Wi-Fi (teste) caiu, reconectando...");
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_wifi_connect();
            return;
        }
        if (++s_retry <= WIFI_MAX_RETRY)
        {
            ESP_LOGW(TAG, "Wi-Fi caiu, tentando de novo (%d/%d)", s_retry, WIFI_MAX_RETRY);
            esp_wifi_connect();
        }
        else
        {
            ESP_LOGE(TAG, "Nao foi possivel conectar na rede salva.");
            start_provisioning();
        }
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP)
    {
        s_retry = 0;
        xEventGroupSetBits(wifi_event_group, CONNECTED_BIT);
    }
    else if (event_base == SC_EVENT && event_id == SC_EVENT_GOT_SSID_PSWD)
    {
        smartconfig_event_got_ssid_pswd_t *evt = (smartconfig_event_got_ssid_pswd_t *)event_data;
        wifi_config_t cfg = {0};
        memcpy(cfg.sta.ssid, evt->ssid, sizeof(cfg.sta.ssid));
        memcpy(cfg.sta.password, evt->password, sizeof(cfg.sta.password));
        cfg.sta.bssid_set = evt->bssid_set;
        if (cfg.sta.bssid_set)
            memcpy(cfg.sta.bssid, evt->bssid, sizeof(cfg.sta.bssid));

        ESP_LOGI(TAG, "Recebido do app: rede \"%s\"", (char *)cfg.sta.ssid);
        esp_wifi_disconnect();
        /* WIFI_STORAGE_FLASH (padrão) grava na NVS: sobrevive a reinícios */
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
        s_retry = 0;
        esp_wifi_connect();
    }
    else if (event_base == SC_EVENT && event_id == SC_EVENT_SEND_ACK_DONE)
    {
        xEventGroupSetBits(wifi_event_group, ESPTOUCH_DONE_BIT);
    }
}

#if !WIFI_DEV_MODE
/* Segurar o botão BOOT (GPIO0) por 3 s com a placa ligada apaga a rede salva
 * e reinicia em modo de configuração. (Segurar no momento de ligar não serve:
 * GPIO0 em nível baixo no reset entra no modo de gravação do ESP32.) */
static void wifi_reset_button_task(void *arg)
{
    gpio_config_t btn = {
        .pin_bit_mask = (1ULL << WIFI_RESET_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&btn);

    int held = 0;
    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (gpio_get_level(WIFI_RESET_GPIO) == 0)
        {
            held += 100;
            if (held >= WIFI_RESET_HOLD_MS)
            {
                ESP_LOGW(TAG, "Botao BOOT segurado: apagando Wi-Fi salvo e reiniciando");
                esp_wifi_restore();
                vTaskDelay(pdMS_TO_TICKS(200));
                esp_restart();
            }
        }
        else
        {
            held = 0;
        }
    }
}
#endif

void wifi_init_sta(void)
{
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
        .sta = {.ssid = WIFI_DEV_SSID, .password = WIFI_DEV_PASS},
    };
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &dev_cfg));
    ESP_LOGW(TAG, "MODO TESTE: usando Wi-Fi fixo do wifi_dev.h");
#endif

    ESP_ERROR_CHECK(esp_wifi_start());
#if !WIFI_DEV_MODE
    xTaskCreate(wifi_reset_button_task, "wifi_reset_btn", 2048, NULL, 2, NULL);
#endif

    if (wifi_has_saved_credentials())
    {
        wifi_config_t saved = {0};
        esp_wifi_get_config(WIFI_IF_STA, &saved);
        ESP_LOGI(TAG, "Conectando a rede salva \"%s\"...", (char *)saved.sta.ssid);
    }
}

/* ---------- NTP ---------- */

static void sync_time(void)
{
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();

    int retry = 0;
    while (sntp_get_sync_status() == SNTP_SYNC_STATUS_RESET && retry++ < 20)
    {
        ESP_LOGI(TAG, "Aguardando NTP... (%d/20)", retry);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    setenv("TZ", "BRT3", 1);
    tzset();
    ESP_LOGI(TAG, "Tempo sincronizado.");
}

/* ---------- HC-SR04 ---------- */

void hcsr04_init(void)
{
    gpio_config_t trig = {
        .pin_bit_mask = (1ULL << TRIG_PIN),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&trig);

    gpio_config_t echo = {
        .pin_bit_mask = (1ULL << ECHO_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,  /* pino solto le 0, nao "flutua" */
    };
    gpio_config(&echo);
}

float hcsr04_read_cm(void)
{
    if (gpio_get_level(ECHO_PIN) == 1)
    {
        ESP_LOGW(TAG, "HC-SR04: Echo ja esta ALTO antes do pulso (fio do Echo no 5V/VCC ou Trig/Echo trocados?)");
    }
    gpio_set_level(TRIG_PIN, 0);
    ets_delay_us(2);
    gpio_set_level(TRIG_PIN, 1);
    ets_delay_us(10);
    gpio_set_level(TRIG_PIN, 0);

    int64_t start = esp_timer_get_time();
    while (gpio_get_level(ECHO_PIN) == 0)
    {
        if ((esp_timer_get_time() - start) > TIMEOUT_US)
        {
            ESP_LOGW(TAG, "HC-SR04: Echo nunca subiu (sensor sem energia ou fio do Echo/Trig solto)");
            return -1;
        }
    }

    int64_t echo_start = esp_timer_get_time();
    while (gpio_get_level(ECHO_PIN) == 1)
    {
        if ((esp_timer_get_time() - echo_start) > TIMEOUT_US)
        {
            ESP_LOGW(TAG, "HC-SR04: Echo nao desceu (nada na frente do sensor ou muito longe)");
            return -1;
        }
    }
    int64_t echo_end = esp_timer_get_time();

    return ((echo_end - echo_start) * 0.0343f) / 2.0f;
}

/* ---------- DHT11 ---------- */

esp_err_t dht11_read(float *temperature, float *humidity)
{
    uint8_t data[5] = {0};

    gpio_set_direction(DHT_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(DHT_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(DHT_PIN, 1);
    ets_delay_us(30);
    gpio_set_direction(DHT_PIN, GPIO_MODE_INPUT);

    int timeout = 0;
    while (gpio_get_level(DHT_PIN) == 1)
    {
        ets_delay_us(1);
        if (++timeout > 100)
            return ESP_FAIL;
    }
    while (gpio_get_level(DHT_PIN) == 0)
    {
        ets_delay_us(1);
        if (++timeout > 100)
            return ESP_FAIL;
    }
    while (gpio_get_level(DHT_PIN) == 1)
    {
        ets_delay_us(1);
        if (++timeout > 100)
            return ESP_FAIL;
    }

    for (int i = 0; i < 40; i++)
    {
        timeout = 0;
        while (gpio_get_level(DHT_PIN) == 0)
        {
            ets_delay_us(1);
            if (++timeout > 100)
                return ESP_FAIL;
        }

        ets_delay_us(35);
        data[i / 8] <<= 1;
        if (gpio_get_level(DHT_PIN) == 1)
        {
            data[i / 8] |= 1;
            while (gpio_get_level(DHT_PIN) == 1)
            {
                ets_delay_us(1);
                if (++timeout > 100)
                    return ESP_FAIL;
            }
        }
    }

    if (data[4] != ((data[0] + data[1] + data[2] + data[3]) & 0xFF))
        return ESP_FAIL;

    *humidity = data[0];
    *temperature = data[2];

    return ESP_OK;
}

/* ---------- Motor (ponte H) ---------- */

void motor_off(void)
{
    gpio_set_level(MOTOR_IN1_GPIO, 0);
    gpio_set_level(MOTOR_IN2_GPIO, 0);
    gpio_set_level(LED_GPIO, 0);
}

void motor_on(void)
{
    gpio_set_level(LED_GPIO, 1);
    gpio_set_level(MOTOR_IN1_GPIO, 0);
    gpio_set_level(MOTOR_IN2_GPIO, 1);
}

void motor_init(void)
{
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << MOTOR_IN1_GPIO) | (1ULL << MOTOR_IN2_GPIO) | (1ULL << LED_GPIO),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&out);
    motor_off();
}

static void fetch_schedules(void)
{
    esp_http_client_config_t config = {
        .url = SCHEDULE_API_URL,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 10000,
        .keep_alive_enable = false,
        .crt_bundle_attach = esp_crt_bundle_attach, /* HTTPS */
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "X-Device-Token", TOKEN);
    esp_http_client_set_header(client, "Connection", "close");

    static char response[4096]; /* cabe ~20 agendamentos */
    memset(response, 0, sizeof(response));
    int response_len = 0;

    esp_err_t err = esp_http_client_open(client, 0);
    if (err == ESP_OK)
    {
        esp_http_client_fetch_headers(client);
        response_len = esp_http_client_read_response(client, response, sizeof(response) - 1);
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (response_len <= 0)
    {
        ESP_LOGW(TAG, "Falha ao buscar schedules");
        return;
    }

    // Parse JSON
    cJSON *root = cJSON_Parse(response);
    if (!root)
    {
        ESP_LOGE(TAG, "JSON inválido (%d bytes): %.120s", response_len, response);
        return;
    }

    cJSON *schedules_arr = cJSON_GetObjectItem(root, "schedules");
    if (!cJSON_IsArray(schedules_arr))
    {
        cJSON_Delete(root);
        return;
    }

    g_schedule_count = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, schedules_arr)
    {
        if (g_schedule_count >= MAX_SCHEDULES)
            break;

        cJSON *active = cJSON_GetObjectItem(item, "is_active");
        if (!cJSON_IsTrue(active))
            continue; // ignora inativos

        cJSON *time_str = cJSON_GetObjectItem(item, "scheduled_time");
        if (!cJSON_IsString(time_str))
            continue;

        Schedule *s = &g_schedules[g_schedule_count];

        // Parse "08:00:00"
        sscanf(time_str->valuestring, "%d:%d", &s->hour, &s->minute);
        s->is_active = true;
        s->days_count = 0;

        cJSON *days = cJSON_GetObjectItem(item, "days_of_week");
        cJSON *day;
        cJSON_ArrayForEach(day, days)
        {
            if (s->days_count < 7)
                s->days_of_week[s->days_count++] = day->valueint;
        }

        ESP_LOGI(TAG, "Schedule carregado: %02d:%02d (%d dias)",
                 s->hour, s->minute, s->days_count);
        g_schedule_count++;
    }

    cJSON_Delete(root);
    ESP_LOGI(TAG, "Total schedules ativos: %d", g_schedule_count);
}

static bool should_feed_now(void)
{
    time_t now;
    struct tm t;
    time(&now);
    localtime_r(&now, &t);

    // tm_wday: 0=dom, 1=seg ... 6=sab
    // API usa:  1=seg ... 7=dom
    int api_day = (t.tm_wday == 0) ? 7 : t.tm_wday;

    int current_minutes = t.tm_hour * 60 + t.tm_min;
    int current_seconds = current_minutes * 60 + t.tm_sec;

    for (int i = 0; i < g_schedule_count; i++)
    {
        Schedule *s = &g_schedules[i];

        // Checa dia da semana
        bool day_match = false;
        for (int d = 0; d < s->days_count; d++)
        {
            if (s->days_of_week[d] == api_day)
            {
                day_match = true;
                break;
            }
        }
        if (!day_match)
            continue;

        // Checa horário com tolerância
        int sched_seconds = s->hour * 3600 + s->minute * 60;
        int diff = abs(current_seconds - sched_seconds);
        if (diff <= TRIGGER_TOLERANCE_S)
            return true;
    }

    return false;
}

/* ---------- HTTP ---------- */

static void send_telemetry(float reservoir_cm, float bowl_cm,
                           float temperature, float humidity)
{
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
        .url = API_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 10000,
        .buffer_size = 1024,
        .buffer_size_tx = 1024,
        .disable_auto_redirect = true,
        .keep_alive_enable = false,
        .crt_bundle_attach = esp_crt_bundle_attach, /* HTTPS */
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

/* ---------- Feeder Task ---------- */

/* ---------- Alimentação (agendada e manual) ---------- */

static SemaphoreHandle_t g_motor_mutex;

/* Liga o motor por FEED_DURATION_MS. O mutex evita que o agendamento e o
 * botão de play acionem o motor ao mesmo tempo. */
static void feed_once(const char *origem)
{
    xSemaphoreTake(g_motor_mutex, portMAX_DELAY);
    ESP_LOGI(TAG, "Alimentando (%s)...", origem);
    motor_on();
    vTaskDelay(pdMS_TO_TICKS(FEED_DURATION_MS));
    motor_off();
    ESP_LOGI(TAG, "Alimentacao (%s) concluida.", origem);
    xSemaphoreGive(g_motor_mutex);
}

/* Avisa o back que o comando manual foi executado */
static void ack_command(int id, bool ok)
{
    char url[128];
    snprintf(url, sizeof(url), COMMANDS_API_URL "/%d/ack", id);
    const char *body = ok ? "{\"status\":\"success\"}" : "{\"status\":\"failed\"}";

    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 10000,
        .keep_alive_enable = false,
        .crt_bundle_attach = esp_crt_bundle_attach, /* HTTPS */
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Accept", "application/json");
    esp_http_client_set_header(client, "X-Device-Token", TOKEN);
    esp_http_client_set_header(client, "Connection", "close");
    esp_http_client_set_post_field(client, body, strlen(body));

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK)
        ESP_LOGI(TAG, "Comando %d confirmado (HTTP %d)", id, esp_http_client_get_status_code(client));
    else
        ESP_LOGE(TAG, "Falha ao confirmar comando %d: %s", id, esp_err_to_name(err));
    esp_http_client_cleanup(client);
}

/* Busca comandos pendentes (botão de play do app) e executa */
static void poll_commands(void)
{
    esp_http_client_config_t config = {
        .url = COMMANDS_API_URL,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 5000,
        .keep_alive_enable = false,
        .crt_bundle_attach = esp_crt_bundle_attach, /* HTTPS */
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Accept", "application/json");
    esp_http_client_set_header(client, "X-Device-Token", TOKEN);
    esp_http_client_set_header(client, "Connection", "close");

    char response[512] = {0};
    int len = 0;
    if (esp_http_client_open(client, 0) == ESP_OK)
    {
        esp_http_client_fetch_headers(client);
        len = esp_http_client_read_response(client, response, sizeof(response) - 1);
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    if (len <= 0)
        return; /* servidor fora do ar: tenta de novo no próximo ciclo */

    cJSON *root = cJSON_Parse(response);
    if (!root)
        return;

    int ids[5];
    int count = 0;
    cJSON *cmds = cJSON_GetObjectItem(root, "commands");
    cJSON *item;
    cJSON_ArrayForEach(item, cmds)
    {
        cJSON *id = cJSON_GetObjectItem(item, "id");
        if (cJSON_IsNumber(id) && count < 5)
            ids[count++] = id->valueint;
    }
    cJSON_Delete(root);

    for (int i = 0; i < count; i++)
    {
        ESP_LOGI(TAG, "Comando manual recebido (id %d)", ids[i]);
        feed_once("manual");
        ack_command(ids[i], true);
    }
}

void command_task(void *pvParameter)
{
    xEventGroupWaitBits(wifi_event_group, CONNECTED_BIT, false, true, portMAX_DELAY);
    ESP_LOGI(TAG, "Aguardando comandos do app (a cada %d ms).", COMMAND_POLL_MS);
    while (1)
    {
        poll_commands();
        vTaskDelay(pdMS_TO_TICKS(COMMAND_POLL_MS));
    }
}

void feeder_task(void *pvParameter)
{

    // Espera Wi-Fi antes de buscar schedules
    xEventGroupWaitBits(wifi_event_group, CONNECTED_BIT, false, true, portMAX_DELAY);

    while (!g_time_synced)
    {
        ESP_LOGI(TAG, "Feeder aguardando NTP...");
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    ESP_LOGI(TAG, "Feeder pronto.");
    bool feeding_done = false;

    while (1)
    {
        // Atualiza schedules da API periodicamente
        fetch_schedules();

        if (g_schedule_count == 0)
        {
            ESP_LOGI(TAG, "Nenhum agendamento ativo.");
        }

        // Loop de checagem a cada 30s
        for (int i = 0; i < (CHECK_INTERVAL_MS / 5000); i++)
        {
            vTaskDelay(pdMS_TO_TICKS(5000)); // checa a cada 5s

            if (should_feed_now())
            {
                if (!feeding_done)
                {
                    ESP_LOGI(TAG, "Horário bateu!");
                    feed_once("agendamento");
                    feeding_done = true;
                }
            }
            else
            {
                feeding_done = false; // reseta fora da janela
            }
        }
    }
}

/* ---------- Task principal ---------- */

void telemetry_task(void *pvParameter)
{
    hcsr04_init();

    xEventGroupWaitBits(wifi_event_group, CONNECTED_BIT, false, true, portMAX_DELAY);
    ESP_LOGI(TAG, "Wi-Fi ok, sincronizando tempo...");
    sync_time();
    g_time_synced = true;

    while (1)
    {
        // HC-SR04
        float dist_raw = hcsr04_read_cm();
        if (dist_raw < 0 || dist_raw > RESERVOIR_HEIGHT_CM)
        {
            ESP_LOGW(TAG, "HC-SR04: leitura fora do range (%.1f cm) — tentando de novo em 10 s", dist_raw);
            vTaskDelay(pdMS_TO_TICKS(SENSOR_RETRY_MS));
            continue;
        }
        ESP_LOGI(TAG, "HC-SR04: distância bruta = %.1f cm", dist_raw);
        float reservoir_cm = RESERVOIR_HEIGHT_CM - dist_raw;

        // DHT11
        float temperature = 0, humidity = 0;
        esp_err_t dht_status = dht11_read(&temperature, &humidity);
        if (dht_status != ESP_OK)
        {
            ESP_LOGW(TAG, "DHT11: falha na leitura");
        }
        else
        {
            ESP_LOGI(TAG, "DHT11: temp=%.1f°C | hum=%.1f%%", temperature, humidity);
        }

        ESP_LOGI(TAG, "reservoir=%.1f cm | temp=%.1f | hum=%.1f",
                 reservoir_cm,
                 dht_status == ESP_OK ? temperature : 0,
                 dht_status == ESP_OK ? humidity : 0);

        send_telemetry(
            reservoir_cm,
            0.0f,
            dht_status == ESP_OK ? temperature : 0,
            dht_status == ESP_OK ? humidity : 0);

        vTaskDelay(pdMS_TO_TICKS(TELEMETRY_INTERVAL_MS));
    }
}

void app_main(void)
{
    printf("\nESP-IDF version: %s\n", IDF_VER);

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    motor_init();
    g_motor_mutex = xSemaphoreCreateMutex();

    wifi_init_sta();
    xTaskCreate(&telemetry_task, "telemetry_task", 8192, NULL, 5, NULL);
    xTaskCreate(&feeder_task, "feeder_task", 8192, NULL, 5, NULL);
    xTaskCreate(&command_task, "command_task", 6144, NULL, 5, NULL);
}