#pragma once
#include <Arduino.h>
typedef enum { SPI1_HOST, SPI2_HOST, SPI3_HOST } spi_host_device_t;
#define SPI_DMA_CH_AUTO 3
#define SPI_CLK_SRC_DEFAULT 0
#define ESP_INTR_CPU_AFFINITY_AUTO 0
#define SPICOMMON_BUSFLAG_MASTER 1
#define SPICOMMON_BUSFLAG_GPIO_PINS 2
#define SPI_DEVICE_HALFDUPLEX 16
#define SPI_TRANS_MODE_DIO 1
#define SPI_TRANS_MODE_QIO 2
#define SPI_TRANS_USE_RXDATA 4
#define SPI_TRANS_USE_TXDATA 8
#define SPI_TRANS_MULTILINE_ADDR 16
#define SPI_TRANS_VARIABLE_CMD 32
#define SPI_TRANS_VARIABLE_ADDR 64
#define SPI_TRANS_VARIABLE_DUMMY 128
#define SPI_TRANS_MULTILINE_CMD 512
struct spi_bus_config_t {
    int mosi_io_num, miso_io_num, sclk_io_num, quadwp_io_num, quadhd_io_num, data4_io_num, data5_io_num, data6_io_num, data7_io_num;
    int max_transfer_sz;
    uint32_t flags;
    int isr_cpu_id, intr_flags;
};
struct spi_transaction_t {
    uint32_t flags;
    uint16_t cmd;
    uint64_t addr;
    size_t length, rxlength;
    void* user;
    union { const void* tx_buffer; uint8_t tx_data[4]; };
    union { void* rx_buffer; uint8_t rx_data[4]; };
};
struct spi_transaction_ext_t { spi_transaction_t base; uint8_t command_bits, address_bits, dummy_bits; };
struct spi_device_interface_config_t {
    uint8_t command_bits, address_bits, dummy_bits, mode;
    int clock_source;
    uint16_t duty_cycle_pos, cs_ena_pretrans;
    uint8_t cs_ena_posttrans;
    int clock_speed_hz, input_delay_ns, spics_io_num;
    uint32_t flags;
    int queue_size;
    void (*pre_cb)(spi_transaction_t*);
    void (*post_cb)(spi_transaction_t*);
};
struct SpiDevice;
typedef SpiDevice* spi_device_handle_t;
esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t* c, int dma);
esp_err_t spi_bus_free(spi_host_device_t host);
esp_err_t spi_bus_add_device(spi_host_device_t host, const spi_device_interface_config_t* c, spi_device_handle_t* out);
esp_err_t spi_device_acquire_bus(spi_device_handle_t d, TickType_t wait);
void      spi_device_release_bus(spi_device_handle_t d);
esp_err_t spi_device_polling_start(spi_device_handle_t d, spi_transaction_t* t, TickType_t wait);
esp_err_t spi_device_polling_end(spi_device_handle_t d, TickType_t wait);
esp_err_t spi_device_polling_transmit(spi_device_handle_t d, spi_transaction_t* t);
esp_err_t spi_device_queue_trans(spi_device_handle_t d, spi_transaction_t* t, TickType_t wait);
esp_err_t spi_device_get_trans_result(spi_device_handle_t d, spi_transaction_t** t, TickType_t wait);
