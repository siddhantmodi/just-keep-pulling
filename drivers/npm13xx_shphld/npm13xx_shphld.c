/**
 * @file npm13xx_shphld.c
 * @brief The nPM13xx's SHPHLD pin as an input key (jkp,npm13xx-shphld), from the MFD's events.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT jkp_npm13xx_shphld

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/mfd/npm13xx.h>
#include <zephyr/input/input.h>
#include <zephyr/sys/util.h>

BUILD_ASSERT( CONFIG_INPUT_INIT_PRIORITY > CONFIG_MFD_NPM13XX_INIT_PRIORITY, "the MFD must be ready first" );

struct npm13xx_shphld_config {
    const struct device *mfd;
    uint16_t code;
};

struct npm13xx_shphld_data {
    const struct device *dev;
    struct gpio_callback event_cb;
};

/* The MFD fires one event at a time. */
static void on_event( const struct device *mfd, struct gpio_callback *cb, uint32_t events )
{
    struct npm13xx_shphld_data *data = CONTAINER_OF( cb, struct npm13xx_shphld_data, event_cb );
    const struct npm13xx_shphld_config *config = data->dev->config;

    ARG_UNUSED( mfd );

    input_report_key( data->dev, config->code, ( events & BIT( NPM13XX_EVENT_SHIPHOLD_PRESS ) ) != 0U, true, K_FOREVER );
}

static int npm13xx_shphld_init( const struct device *dev )
{
    const struct npm13xx_shphld_config *config = dev->config;
    struct npm13xx_shphld_data *data = dev->data;

    if( !device_is_ready( config->mfd ) ) {
        return -ENODEV;
    }

    data->dev = dev;
    gpio_init_callback( &data->event_cb, on_event, BIT( NPM13XX_EVENT_SHIPHOLD_PRESS ) | BIT( NPM13XX_EVENT_SHIPHOLD_RELEASE ) );
    return mfd_npm13xx_add_callback( config->mfd, &data->event_cb );
}

#define NPM13XX_SHPHLD_DEFINE( inst )                                                                                                  \
    BUILD_ASSERT( DT_NODE_HAS_PROP( DT_INST_PARENT( inst ), host_int_gpios ), "the PMIC needs host-int-gpios to deliver the events" ); \
    static const struct npm13xx_shphld_config npm13xx_shphld_config_##inst = {                                                         \
        .mfd = DEVICE_DT_GET( DT_INST_PARENT( inst ) ),                                                                                \
        .code = DT_INST_PROP( inst, zephyr_code ),                                                                                     \
    };                                                                                                                                 \
    static struct npm13xx_shphld_data npm13xx_shphld_data_##inst;                                                                      \
    DEVICE_DT_INST_DEFINE( inst, npm13xx_shphld_init, NULL, &npm13xx_shphld_data_##inst, &npm13xx_shphld_config_##inst, POST_KERNEL,   \
                           CONFIG_INPUT_INIT_PRIORITY, NULL );

DT_INST_FOREACH_STATUS_OKAY( NPM13XX_SHPHLD_DEFINE )
