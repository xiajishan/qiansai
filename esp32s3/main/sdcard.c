#include "sdcard.h"
#include "esp_vfs_fat.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "driver/spi_master.h"
#include "sdmmc_cmd.h"
#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include <dirent.h>
#include <string.h>
#include <sys/stat.h>

static const char *TAG = "sdcard";

static spi_device_handle_t sd_handle = NULL;
static sdmmc_card_t *sd_card = NULL;
static bool sd_mounted = false;

esp_err_t sdcard_init(void)
{
    esp_err_t ret;

    /* 如果已经挂载过，先卸载 */
    if (sd_mounted) {
        sdcard_deinit();
    }

    /* SPI总线配置 */
    spi_bus_config_t bus_cfg = {
        .mosi_io_num     = SD_MOSI_GPIO,
        .miso_io_num     = SD_MISO_GPIO,
        .sclk_io_num     = SD_CLK_GPIO,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = 4000,
    };

    ret = spi_bus_initialize(SPI2_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPI bus init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* SPI设备配置 */
    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 20 * 1000 * 1000,     /* 20 MHz */
        .mode           = 0,
        .spics_io_num   = SD_CS_GPIO,
        .queue_size     = 7,
    };

    ret = spi_bus_add_device(SPI2_HOST, &dev_cfg, &sd_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPI add device failed: %s", esp_err_to_name(ret));
        spi_bus_free(SPI2_HOST);
        return ret;
    }

    /* FAT文件系统挂载配置 */
    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files              = 5,
        .allocation_unit_size   = 4 * 1024,
    };

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();

    sdspi_device_config_t slot_cfg = {
        .host_id   = host.slot,
        .gpio_cs   = SD_CS_GPIO,
        .gpio_cd   = GPIO_NUM_NC,
        .gpio_wp   = GPIO_NUM_NC,
        .gpio_int  = GPIO_NUM_NC,
    };

    ret = esp_vfs_fat_sdspi_mount(SD_MOUNT_POINT, &host, &slot_cfg, &mount_cfg, &sd_card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SD mount failed: %s", esp_err_to_name(ret));
        spi_bus_remove_device(sd_handle);
        sd_handle = NULL;
        spi_bus_free(SPI2_HOST);
        return ret;
    }

    sd_mounted = true;
    ESP_LOGI(TAG, "SD card mounted at %s", SD_MOUNT_POINT);

    /* 打印容量信息 */
    size_t total_kb, free_kb;
    if (sdcard_get_usage(&total_kb, &free_kb) == ESP_OK) {
        ESP_LOGI(TAG, "SD total: %zu KB, free: %zu KB", total_kb, free_kb);
    }

    return ESP_OK;
}

void sdcard_deinit(void)
{
    if (!sd_mounted) return;

    esp_vfs_fat_sdcard_unmount(SD_MOUNT_POINT, sd_card);
    sd_card = NULL;

    if (sd_handle != NULL) {
        spi_bus_remove_device(sd_handle);
        sd_handle = NULL;
    }

    spi_bus_free(SPI2_HOST);
    sd_mounted = false;
    ESP_LOGI(TAG, "SD card deinitialized");
}

bool sdcard_is_mounted(void)
{
    return sd_mounted;
}

esp_err_t sdcard_get_usage(size_t *out_total_kb, size_t *out_free_kb)
{
    if (!sd_mounted) return ESP_ERR_INVALID_STATE;

    FATFS *fs;
    DWORD free_clusters;
    FRESULT res = f_getfree(SD_MOUNT_POINT, &free_clusters, &fs);
    if (res != FR_OK) {
        ESP_LOGE(TAG, "f_getfree failed: %d", res);
        return ESP_FAIL;
    }

    size_t total_sectors = (fs->n_fatent - 2) * fs->csize;
    size_t free_sectors  = free_clusters * fs->csize;

    if (out_total_kb) {
        *out_total_kb = (total_sectors / 1024) * fs->ssize;
    }
    if (out_free_kb) {
        *out_free_kb = (free_sectors / 1024) * fs->ssize;
    }

    return ESP_OK;
}

esp_err_t sdcard_list_files(const char *path)
{
    if (!sd_mounted) return ESP_ERR_INVALID_STATE;

    DIR *dir = opendir(path);
    if (!dir) {
        ESP_LOGE(TAG, "Failed to open dir: %s", path);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "--- Files in %s ---", path);

    struct dirent *entry;
    int count = 0;
    while ((entry = readdir(dir)) != NULL) {
        char full_path[512];
        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

        struct stat st;
        if (stat(full_path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                ESP_LOGI(TAG, "  [DIR]  %s", entry->d_name);
            } else {
                ESP_LOGI(TAG, "  [FILE] %s (%ld bytes)", entry->d_name, (long)st.st_size);
            }
        } else {
            ESP_LOGI(TAG, "  %s", entry->d_name);
        }
        count++;
    }

    closedir(dir);
    ESP_LOGI(TAG, "--- %d entries ---", count);
    return ESP_OK;
}
