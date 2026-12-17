/*
 * RW007 SPI Wi-Fi station driver for the RT-Spark STM32F407.
 *
 * Ported from the verified Project 1 RW007 path. The module exposes raw
 * Ethernet frames over SPI2; lwIP runs in NO_SYS mode and is polled from the
 * telemetry task.
 */

#include "rw007.h"

#include "stm32f4xx_hal.h"
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define RW_CS_PORT GPIOF
#define RW_CS_PIN GPIO_PIN_10
#define RW_INT_PORT GPIOG
#define RW_INT_PIN GPIO_PIN_11
#define RW_RST_PORT GPIOG
#define RW_RST_PIN GPIO_PIN_15

#define MASTER_MAGIC1 0x67452301U
#define MASTER_MAGIC2 0xEFCDAB89U
#define SLAVE_MAGIC1 0x98BADCFEU
#define SLAVE_MAGIC2 0x10325476U

#define DATA_TYPE_STA_ETH 1U
#define DATA_TYPE_CMD 4U
#define DATA_TYPE_RESP 5U
#define DATA_TYPE_CB 6U

#define SEC_OPEN 0x00000000U
/* RW007 security mode for a WPA2-PSK AES access point. */
#define SEC_WPA2_AES 0x00400004U

static SPI_HandleTypeDef wifi_spi;
static struct netif wifi_netif;
static uint16_t wifi_seq;
static bool wifi_joined;
static bool wifi_connect_seen;
static bool wifi_module_ready;
static bool wifi_lwip_ready;
static bool wifi_dhcp_started;
static uint32_t wifi_tx_frames;
static uint32_t wifi_rx_frames;
static uint8_t wifi_mac[6] = {0x02, 0x52, 0x57, 0x30, 0x30, 0x31};

struct join_payload {
    uint32_t security;
    uint32_t band;
    uint32_t datarate;
    int16_t channel;
    int16_t rssi;
    uint8_t ssid_len;
    uint8_t ssid[33];
    uint8_t bssid[6];
    uint8_t hidden;
    uint8_t pad[3];
    char passwd[32];
} __attribute__((packed));

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wifi_pins(void)
{
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();

    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Pin = RW_CS_PIN;
    HAL_GPIO_Init(RW_CS_PORT, &gpio);
    HAL_GPIO_WritePin(RW_CS_PORT, RW_CS_PIN, GPIO_PIN_SET);
    gpio.Pin = RW_RST_PIN;
    HAL_GPIO_Init(RW_RST_PORT, &gpio);
    HAL_GPIO_WritePin(RW_RST_PORT, RW_RST_PIN, GPIO_PIN_SET);

    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLDOWN;
    gpio.Pin = RW_INT_PIN;
    HAL_GPIO_Init(RW_INT_PORT, &gpio);

    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF5_SPI2;
    gpio.Pin = GPIO_PIN_13;
    HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_3;
    HAL_GPIO_Init(GPIOC, &gpio);
    gpio.Pin = GPIO_PIN_2;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOC, &gpio);

    __HAL_RCC_SPI2_CLK_ENABLE();
    wifi_spi.Instance = SPI2;
    wifi_spi.Init.Mode = SPI_MODE_MASTER;
    wifi_spi.Init.Direction = SPI_DIRECTION_2LINES;
    wifi_spi.Init.DataSize = SPI_DATASIZE_8BIT;
    wifi_spi.Init.CLKPolarity = SPI_POLARITY_LOW;
    wifi_spi.Init.CLKPhase = SPI_PHASE_1EDGE;
    wifi_spi.Init.NSS = SPI_NSS_SOFT;
    wifi_spi.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;
    wifi_spi.Init.FirstBit = SPI_FIRSTBIT_MSB;
    wifi_spi.Init.TIMode = SPI_TIMODE_DISABLE;
    wifi_spi.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    wifi_spi.Init.CRCPolynomial = 10;
    if (HAL_SPI_Init(&wifi_spi) != HAL_OK) {
        printf("wifi: SPI init failed\r\n");
    }
}

static bool wifi_ready(void)
{
    uint32_t start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 2000U) {
        if (HAL_GPIO_ReadPin(RW_INT_PORT, RW_INT_PIN) == GPIO_PIN_SET) {
            return true;
        }
        HAL_Delay(5);
    }
    return false;
}

static void wifi_reset(void)
{
    HAL_GPIO_WritePin(RW_CS_PORT, RW_CS_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_13, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(RW_RST_PORT, RW_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(100);
    HAL_GPIO_WritePin(RW_RST_PORT, RW_RST_PIN, GPIO_PIN_SET);
}

static void header(uint8_t *h, uint8_t type, uint16_t seq, uint16_t m2s)
{
    memset(h, 0, 16);
    h[1] = (uint8_t)((type << 4) | 0x01U);
    put16(&h[4], seq);
    put16(&h[6], m2s);
    put32(&h[8], MASTER_MAGIC1);
    put32(&h[12], MASTER_MAGIC2);
}

static bool stage1(uint16_t seq, uint16_t m2s, uint8_t *resp)
{
    uint8_t h[16];
    header(h, 1, seq, m2s);
    HAL_GPIO_WritePin(RW_CS_PORT, RW_CS_PIN, GPIO_PIN_RESET);
    HAL_Delay(1);
    HAL_StatusTypeDef st = HAL_SPI_TransmitReceive(
        &wifi_spi, h, resp, 16, 100);
    HAL_GPIO_WritePin(RW_CS_PORT, RW_CS_PIN, GPIO_PIN_SET);
    return st == HAL_OK &&
           get32(&resp[8]) == SLAVE_MAGIC1 &&
           get32(&resp[12]) == SLAVE_MAGIC2 &&
           (resp[1] >> 4) == 3;
}

static bool stage2(uint16_t seq, uint16_t m2s, const uint8_t *tx,
                   uint8_t *rx, uint16_t max_len, uint16_t *s2m_out)
{
    uint8_t h[16];
    uint8_t resp[16];
    header(h, 2, seq, m2s);
    HAL_GPIO_WritePin(RW_CS_PORT, RW_CS_PIN, GPIO_PIN_RESET);
    HAL_Delay(1);
    HAL_StatusTypeDef st = HAL_SPI_TransmitReceive(
        &wifi_spi, h, resp, 16, 100);
    const uint32_t s2m = get16(&resp[6]);
    if (s2m_out) {
        *s2m_out = (uint16_t)s2m;
    }
    uint32_t xfer = m2s > s2m ? m2s : s2m;
    xfer = (xfer + 3U) & ~3U;
    if (xfer > max_len) {
        xfer = max_len;
    }
    if (st == HAL_OK && xfer > 0) {
        HAL_Delay(1);
        st = HAL_SPI_TransmitReceive(&wifi_spi, (uint8_t *)tx, rx,
                                     (uint16_t)xfer, 200);
    }
    HAL_GPIO_WritePin(RW_CS_PORT, RW_CS_PIN, GPIO_PIN_SET);
    return st == HAL_OK &&
           get32(&resp[8]) == SLAVE_MAGIC1 &&
           get32(&resp[12]) == SLAVE_MAGIC2 &&
           (resp[1] >> 4) == 4;
}

static bool send_packet(uint32_t type, const void *data, uint16_t len)
{
    uint8_t pkt[8 + 1600];
    uint8_t rx[8 + 1600];
    uint16_t s2m = 0;
    if (len > 1600U) {
        return false;
    }
    uint32_t total = 8U + len;
    put32(&pkt[0], len);
    put32(&pkt[4], type);
    if (len) {
        memcpy(&pkt[8], data, len);
    }
    wifi_seq++;
    const uint16_t seq = wifi_seq;
    if (!stage1(seq, (uint16_t)total, rx)) {
        return false;
    }
    return stage2(seq, (uint16_t)total, pkt, rx, sizeof(rx), &s2m);
}

static bool fetch_packet(uint8_t *data, uint16_t *len, uint32_t *type)
{
    uint8_t resp[16];
    uint8_t pkt[8 + 1600];
    uint8_t zero[8];
    uint16_t s2m = 0;

    wifi_seq++;
    const uint16_t seq = wifi_seq;
    if (!stage1(seq, 0, resp)) {
        return false;
    }
    if (!stage2(seq, 0, zero, pkt, sizeof(pkt), &s2m) || s2m < 8U) {
        return false;
    }
    const uint32_t data_len = get32(&pkt[0]);
    if (data_len > s2m - 8U || data_len > *len) {
        return false;
    }
    *len = (uint16_t)data_len;
    *type = get32(&pkt[4]);
    memcpy(data, &pkt[8], data_len);
    return true;
}

static bool send_cmd(uint32_t cmd, const void *value, uint16_t value_len)
{
    uint8_t pkt[16 + 128];
    uint8_t rx[16 + 128];
    uint8_t resp[16];
    uint16_t s2m = 0;

    if (value_len > 128U) {
        return false;
    }
    const uint32_t payload_len = 8U + value_len;
    const uint32_t total = 8U + payload_len;
    put32(&pkt[0], payload_len);
    put32(&pkt[4], DATA_TYPE_CMD);
    put32(&pkt[8], cmd);
    put32(&pkt[12], value_len);
    if (value_len) {
        memcpy(&pkt[16], value, value_len);
    }
    wifi_seq++;
    const uint16_t seq = wifi_seq;
    if (!stage1(seq, (uint16_t)total, resp)) {
        return false;
    }
    return stage2(seq, (uint16_t)total, pkt, rx, sizeof(rx), &s2m);
}

static bool wait_resp(uint32_t wanted, uint32_t timeout_ms, int32_t *result)
{
    uint8_t pkt[8 + 1600];
    uint32_t type = 0;
    uint16_t len = sizeof(pkt);
    const uint32_t start = HAL_GetTick();
    while ((HAL_GetTick() - start) < timeout_ms) {
        len = sizeof(pkt);
        if (fetch_packet(pkt, &len, &type)) {
            if (type == DATA_TYPE_CB && len >= 1U && pkt[0] == 1U) {
                wifi_connect_seen = true;
            }
            if (type == DATA_TYPE_RESP && len >= 12U &&
                get32(&pkt[0]) == wanted) {
                if (result) {
                    *result = (int32_t)get32(&pkt[8]);
                }
                return true;
            }
        }
        HAL_Delay(20);
    }
    return false;
}

static bool read_value(uint32_t wanted, uint8_t *out, uint16_t *out_len,
                       uint32_t timeout_ms)
{
    uint8_t pkt[8 + 1600];
    uint32_t type = 0;
    uint16_t len = sizeof(pkt);
    const uint32_t start = HAL_GetTick();
    while ((HAL_GetTick() - start) < timeout_ms) {
        len = sizeof(pkt);
        if (fetch_packet(pkt, &len, &type) && type == DATA_TYPE_RESP &&
            len >= 12U && get32(&pkt[0]) == wanted) {
            uint32_t n = get32(&pkt[4]);
            if (n > *out_len) {
                n = *out_len;
            }
            if (n && len >= 12U + n) {
                memcpy(out, &pkt[12], n);
            }
            *out_len = (uint16_t)n;
            return true;
        }
        HAL_Delay(20);
    }
    return false;
}

static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
    (void)netif;
    if (p->tot_len < 14U || p->tot_len > 1600U) {
        return ERR_IF;
    }
    uint8_t frame[1600];
    pbuf_copy_partial(p, frame, p->tot_len, 0);
    if (send_packet(DATA_TYPE_STA_ETH, frame, (uint16_t)p->tot_len)) {
        wifi_tx_frames++;
        return ERR_OK;
    }
    return ERR_IF;
}

static err_t ethernetif_init(struct netif *netif)
{
    netif->name[0] = 'r';
    netif->name[1] = 'w';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, wifi_mac, 6);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
                   NETIF_FLAG_LINK_UP;
    netif->output = etharp_output;
    netif->linkoutput = low_level_output;
    return ERR_OK;
}

bool rw007_init(void)
{
    if (wifi_module_ready) {
        return true;
    }

    wifi_pins();
    wifi_reset();
    if (!wifi_ready()) {
        printf("[WIFI] module not ready\r\n");
        return false;
    }

    wifi_module_ready = true;
    HAL_Delay(200U);
    printf("[WIFI] RW007 ready\r\n");
    return true;
}

bool rw007_join(void)
{
    if (wifi_joined && wifi_connect_seen) {
        return true;
    }
    if (!wifi_module_ready) {
        return false;
    }

    struct join_payload join = {0};
    join.security = (WIFI_PASSWORD[0] != '\0') ? SEC_WPA2_AES : SEC_OPEN;
    join.band = 1U;
    join.ssid_len = (uint8_t)strlen(WIFI_SSID);
    if (join.ssid_len > sizeof(join.ssid)) {
        join.ssid_len = sizeof(join.ssid);
    }
    memcpy(join.ssid, WIFI_SSID, join.ssid_len);
    strncpy(join.passwd, WIFI_PASSWORD, sizeof(join.passwd) - 1U);

    HAL_Delay(1000U);
    uint32_t mode = 1U;
    int32_t mode_result = -1;
    if (send_cmd(1U, &mode, sizeof(mode)) &&
        wait_resp(1U, 5000U, &mode_result)) {
        printf("[WIFI] station mode=%ld\r\n", (long)mode_result);
    }
    HAL_Delay(500U);

    int32_t result = -1;
    for (int attempt = 0; attempt < 3 && !wifi_connect_seen; attempt++) {
        bool sent = false;
        for (int i = 0; i < 4 && !sent; i++) {
            sent = send_cmd(7U, &join, sizeof(join));
            if (!sent) {
                HAL_Delay(500);
            }
        }
        if (sent && wait_resp(7U, 10000U, &result) && result == 0) {
            wifi_joined = true;
            printf("[WIFI] joined %s (attempt %d)\r\n", WIFI_SSID, attempt + 1);
        }
        for (int i = 0; i < 50 && !wifi_connect_seen; i++) {
            uint8_t discard[8 + 1600];
            uint32_t type = 0;
            uint16_t len = sizeof(discard);
            if (fetch_packet(discard, &len, &type) &&
                type == DATA_TYPE_CB && len >= 1U && discard[0] == 1U) {
                wifi_connect_seen = true;
            }
            HAL_Delay(100);
        }
    }

    if (!wifi_joined || !wifi_connect_seen) {
        printf("[WIFI] join failed\r\n");
        return false;
    }
    printf("[WIFI] connect event=1\r\n");

    uint32_t promisc = 1U;
    int32_t promisc_result = -1;
    if (send_cmd(16U, &promisc, sizeof(promisc)) &&
        wait_resp(16U, 5000U, &promisc_result)) {
        printf("[WIFI] promisc result=%ld\r\n", (long)promisc_result);
    }

    uint8_t mac[6] = {0};
    uint16_t mac_len = sizeof(mac);
    if (send_cmd(2U, NULL, 0) && read_value(2U, mac, &mac_len, 5000U) &&
        mac_len == 6U) {
        memcpy(wifi_mac, mac, 6);
        printf("[WIFI] mac=%02X:%02X:%02X:%02X:%02X:%02X\r\n",
               wifi_mac[0], wifi_mac[1], wifi_mac[2],
               wifi_mac[3], wifi_mac[4], wifi_mac[5]);
    }

    if (!wifi_lwip_ready) {
        lwip_init();
        ip4_addr_t ip = {0}, mask = {0}, gw = {0};
        netif_add(&wifi_netif, &ip, &mask, &gw, NULL,
                  ethernetif_init, ethernet_input);
        netif_set_default(&wifi_netif);
        netif_set_link_up(&wifi_netif);
        netif_set_up(&wifi_netif);
        wifi_lwip_ready = true;
    }

    if (!wifi_dhcp_started) {
        const err_t dhcp_err = dhcp_start(&wifi_netif);
        wifi_dhcp_started = true;
        printf("[WIFI] DHCP started err=%d\r\n", (int)dhcp_err);
    }
    return true;
}

void rw007_poll(void)
{
    if (!wifi_lwip_ready) {
        return;
    }

    uint8_t pkt[8 + 1600];
    uint32_t type = 0;
    uint16_t len = sizeof(pkt);
    const bool got = fetch_packet(pkt, &len, &type);
    if (got && type == DATA_TYPE_CB && len >= 1U && pkt[0] == 1U) {
        wifi_connect_seen = true;
    }
    if (got && type == DATA_TYPE_STA_ETH && len >= 14U) {
        wifi_rx_frames++;
        struct pbuf *p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);
        if (p != NULL) {
            pbuf_take(p, pkt, len);
            if (wifi_netif.input(p, &wifi_netif) != ERR_OK) {
                pbuf_free(p);
            }
        }
    }
    sys_check_timeouts();
}

bool rw007_connected(void)
{
    return wifi_lwip_ready && wifi_joined && wifi_connect_seen &&
           dhcp_supplied_address(&wifi_netif);
}

const char *rw007_ip(void)
{
    return ip4addr_ntoa(&wifi_netif.ip_addr);
}
