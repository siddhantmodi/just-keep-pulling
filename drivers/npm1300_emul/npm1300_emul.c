/**
 * @file npm1300_emul.c
 * @brief nPM1300 emulator for native_sim (nordic,npm1300 on a zephyr,i2c-emul-controller bus).
 *
 * Registers are addressed by a base and an offset byte, as on the real chip:
 * a write starts with them and may carry data, possibly in further messages;
 * a read continues from the last address written. Writes are stored, and a few have the chip's
 * effect: starting an ADC measurement fills the result registers, the
 * ship mode task is recorded unless VBUS is present (and can end the
 * simulation), and the event registers set, clear and enable events, which
 * drive host-int-gpios (an emulated GPIO) as the GPOIRQ pin would. Changing
 * USB or SHPHLD latches its events. The chosen jkp,usb-key input device, if
 * any, plugs USB in or out at each press.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define DT_DRV_COMPAT nordic_npm1300

#include <zephyr/drivers/emul.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_emul.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/i2c_emul.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/util.h>

#include <jkp/drivers/npm1300_emul.h>

#if defined( CONFIG_JKP_NPM1300_EMUL_SHIP_MODE_EXITS )
#include <posix_board_if.h>
#endif

LOG_MODULE_REGISTER( npm1300_emul, CONFIG_JKP_NPM1300_EMUL_LOG_LEVEL );

#define BASE_COUNT 0x20U

/* Registers with an effect (nPM1300 product specification). */
#define MAIN_BASE            0x00U
#define MAIN_OFFSET_EVENTS   0x02U /* groups of SET, CLR, INTENSET, INTENCLR */
#define MAIN_EVENT_GROUPS    9U
#define EVENT_GROUP_SHPHLD   4U
#define SHPHLD_EVENT_PRESS   0x01U
#define SHPHLD_EVENT_RELEASE 0x02U
#define EVENT_GROUP_VBUS     5U
#define VBUS_EVENT_DETECTED  0x01U
#define VBUS_EVENT_REMOVED   0x02U

#define VBUS_BASE           0x02U
#define VBUS_OFFSET_STATUS  0x07U
#define VBUS_STATUS_PRESENT 0x01U

#define CHGR_BASE                    0x03U
#define CHGR_OFFSET_STATUS           0x34U
#define CHGR_STATUS_BATTERY_DETECTED 0x01U
#define CHGR_STATUS_COMPLETED        0x02U
#define CHGR_STATUS_CONSTANT_CURRENT 0x08U

#define ADC_BASE             0x05U
#define ADC_OFFSET_TASK_VBAT 0x00U
#define ADC_OFFSET_TASK_DIE  0x02U
#define ADC_OFFSET_RESULTS   0x10U

#define SHIP_BASE        0x0BU
#define SHIP_OFFSET_SHIP 0x02U

/* Battery current status in the ADC results. */
#define IBAT_STAT_DISCHARGE     0x04U
#define IBAT_STAT_CHARGE_NORMAL 0x0FU

/* 10-bit ADC codes: VBAT full scale is 5 V; 512 is an NTC at 25 C; 466 is about 25 C on the die. */
#define VBAT_FULL_SCALE_MV 5000U
#define ADC_MAX            1023U
#define NTC_25C_CODE       512U
#define DIE_25C_CODE       466U

#define DEFAULT_BATTERY_MV 3750U

struct npm1300_emul_config {
    struct gpio_dt_spec host_int;
};

struct npm1300_emul_data {
    struct k_spinlock lock;
    struct k_mutex line_lock; /* orders the interrupt line's updates */
    uint8_t registers[BASE_COUNT][256];
    uint8_t events[MAIN_EVENT_GROUPS];
    uint8_t inten[MAIN_EVENT_GROUPS];
    uint8_t base;
    uint8_t offset;
    uint32_t battery_mv;
    bool charging;
    bool charge_complete;
    bool vbus;
    bool ship_mode;
};

/* Lay the codes out as the chip does: 8 MSBs per channel, 2 LSBs packed together. */
static void fill_adc_results( struct npm1300_emul_data *data )
{
    uint8_t *results = &data->registers[ADC_BASE][ADC_OFFSET_RESULTS];
    uint32_t vbat = MIN( ( data->battery_mv * 1024U + VBAT_FULL_SCALE_MV / 2U ) / VBAT_FULL_SCALE_MV, ADC_MAX );

    results[0] = data->charging ? IBAT_STAT_CHARGE_NORMAL : IBAT_STAT_DISCHARGE;
    results[1] = (uint8_t)( vbat >> 2 );
    results[2] = (uint8_t)( NTC_25C_CODE >> 2 );
    results[3] = (uint8_t)( DIE_25C_CODE >> 2 );
    results[5] = (uint8_t)( ( vbat & 0x3U ) | ( ( NTC_25C_CODE & 0x3U ) << 2 ) | ( ( DIE_25C_CODE & 0x3U ) << 4 ) );
    results[8] = 0; /* battery current: none */
    results[10] = 0;
}

static void update_status( struct npm1300_emul_data *data )
{
    data->registers[CHGR_BASE][CHGR_OFFSET_STATUS] = CHGR_STATUS_BATTERY_DETECTED | ( data->charging ? CHGR_STATUS_CONSTANT_CURRENT : 0U ) |
                                                     ( data->charge_complete ? CHGR_STATUS_COMPLETED : 0U );
    data->registers[VBUS_BASE][VBUS_OFFSET_STATUS] = data->vbus ? VBUS_STATUS_PRESENT : 0U;
}

/* SET and CLR read as the events, INTENSET and INTENCLR as the enables. */
static void write_event_register( struct npm1300_emul_data *data, uint8_t offset, uint8_t value )
{
    uint8_t group = ( offset - MAIN_OFFSET_EVENTS ) / 4U;
    uint8_t *group_registers = &data->registers[MAIN_BASE][MAIN_OFFSET_EVENTS + group * 4U];

    switch( ( offset - MAIN_OFFSET_EVENTS ) % 4U ) {
    case 0:
        data->events[group] |= value;
        break;
    case 1:
        data->events[group] &= ~value;
        break;
    case 2:
        data->inten[group] |= value;
        break;
    default:
        data->inten[group] &= ~value;
        break;
    }

    group_registers[0] = group_registers[1] = data->events[group];
    group_registers[2] = group_registers[3] = data->inten[group];
}

#if DT_ANY_INST_HAS_PROP_STATUS_OKAY( host_int_gpios )
static bool interrupt_active( const struct npm1300_emul_data *data )
{
    for( uint8_t group = 0; group < MAIN_EVENT_GROUPS; group++ ) {
        if( ( data->events[group] & data->inten[group] ) != 0U ) {
            return true;
        }
    }

    return false;
}

/* Called with line_lock held, not the spinlock: the GPIO's callbacks run here. */
static void update_line( const struct emul *target )
{
    const struct npm1300_emul_config *config = target->cfg;
    struct npm1300_emul_data *data = target->data;
    bool active = false;

    if( config->host_int.port == NULL ) {
        return;
    }

    K_SPINLOCK( &data->lock )
    {
        active = interrupt_active( data );
    }
    /* Fails until the MFD driver configures the pin, while no event is enabled. */
    (void)gpio_emul_input_set( config->host_int.port, config->host_int.pin, active != ( ( config->host_int.dt_flags & GPIO_ACTIVE_LOW ) != 0U ) );
}
#else
static void update_line( const struct emul *target )
{
    ARG_UNUSED( target );
}
#endif

static void write_register( struct npm1300_emul_data *data, uint8_t base, uint8_t offset, uint8_t value )
{
    if( base >= BASE_COUNT ) {
        return;
    }

    if( base == MAIN_BASE && offset >= MAIN_OFFSET_EVENTS && offset < MAIN_OFFSET_EVENTS + MAIN_EVENT_GROUPS * 4U ) {
        write_event_register( data, offset, value );
        return;
    }

    data->registers[base][offset] = value;

    if( base == ADC_BASE && offset >= ADC_OFFSET_TASK_VBAT && offset <= ADC_OFFSET_TASK_DIE && value != 0U ) {
        fill_adc_results( data );
    } else if( base == SHIP_BASE && offset == SHIP_OFFSET_SHIP && value != 0U ) {
        if( data->vbus ) {
            /* The host must wait for VBUS removal before ship mode. */
            LOG_WRN( "ship mode ignored: VBUS present" );
        } else {
            data->ship_mode = true;
            LOG_INF( "ship mode entered" );
        }
    }
}

static int npm1300_emul_transfer( const struct emul *target, struct i2c_msg *msgs, int num_msgs, int addr )
{
    struct npm1300_emul_data *data = target->data;

    ARG_UNUSED( addr );

    k_mutex_lock( &data->line_lock, K_FOREVER );
    K_SPINLOCK( &data->lock )
    {
        /*
         * Bytes written since the start (or a repeated start) of the transfer:
         * the first two are the register address, the rest are data. A write
         * message without a repeated start continues the previous one.
         */
        uint32_t written = 0;
        uint32_t read = 0;

        for( int m = 0; m < num_msgs; m++ ) {
            struct i2c_msg *msg = &msgs[m];

            if( ( msg->flags & I2C_MSG_RESTART ) != 0U ) {
                written = 0;
            }

            if( ( msg->flags & I2C_MSG_READ ) != 0U ) {
                for( uint32_t i = 0; i < msg->len; i++, read++ ) {
                    msg->buf[i] = data->base < BASE_COUNT ? data->registers[data->base][(uint8_t)( data->offset + read )] : 0U;
                }

                continue;
            }

            for( uint32_t i = 0; i < msg->len; i++, written++ ) {
                if( written == 0U ) {
                    data->base = msg->buf[i];
                } else if( written == 1U ) {
                    data->offset = msg->buf[i];
                    read = 0;
                } else {
                    write_register( data, data->base, (uint8_t)( data->offset + written - 2U ), msg->buf[i] );
                }
            }
        }
    }
    update_line( target );
    k_mutex_unlock( &data->line_lock );

#if defined( CONFIG_JKP_NPM1300_EMUL_SHIP_MODE_EXITS )
    if( npm1300_emul_in_ship_mode( target ) ) {
        posix_exit( 0 );
    }
#endif

    return 0;
}

void npm1300_emul_set_battery_mv( const struct emul *target, uint32_t millivolts )
{
    struct npm1300_emul_data *data = target->data;

    K_SPINLOCK( &data->lock )
    {
        data->battery_mv = millivolts;
    }
}

void npm1300_emul_set_charging( const struct emul *target, bool charging )
{
    struct npm1300_emul_data *data = target->data;

    K_SPINLOCK( &data->lock )
    {
        data->charging = charging;
        update_status( data );
    }
}

void npm1300_emul_set_charge_complete( const struct emul *target, bool complete )
{
    struct npm1300_emul_data *data = target->data;

    K_SPINLOCK( &data->lock )
    {
        data->charge_complete = complete;
        update_status( data );
    }
}

void npm1300_emul_set_vbus( const struct emul *target, bool present )
{
    struct npm1300_emul_data *data = target->data;

    k_mutex_lock( &data->line_lock, K_FOREVER );
    K_SPINLOCK( &data->lock )
    {
        if( data->vbus != present ) {
            write_event_register( data, MAIN_OFFSET_EVENTS + EVENT_GROUP_VBUS * 4U, present ? VBUS_EVENT_DETECTED : VBUS_EVENT_REMOVED );
        }

        data->vbus = present;
        update_status( data );
    }
    update_line( target );
    k_mutex_unlock( &data->line_lock );
}

void npm1300_emul_shphld( const struct emul *target, bool pressed )
{
    struct npm1300_emul_data *data = target->data;

    k_mutex_lock( &data->line_lock, K_FOREVER );
    K_SPINLOCK( &data->lock )
    {
        write_event_register( data, MAIN_OFFSET_EVENTS + EVENT_GROUP_SHPHLD * 4U, pressed ? SHPHLD_EVENT_PRESS : SHPHLD_EVENT_RELEASE );
    }
    update_line( target );
    k_mutex_unlock( &data->line_lock );
}

bool npm1300_emul_in_ship_mode( const struct emul *target )
{
    struct npm1300_emul_data *data = target->data;
    bool ship_mode = false;

    K_SPINLOCK( &data->lock )
    {
        ship_mode = data->ship_mode;
    }
    return ship_mode;
}

static int npm1300_emul_init( const struct emul *target, const struct device *parent )
{
    struct npm1300_emul_data *data = target->data;

    ARG_UNUSED( parent );

    k_mutex_init( &data->line_lock );
    data->battery_mv = DEFAULT_BATTERY_MV;
    update_status( data );
    return 0;
}

static const struct i2c_emul_api npm1300_emul_api = {
    .transfer = npm1300_emul_transfer,
};

#define NPM1300_EMUL_DEFINE( inst )                                          \
    static const struct npm1300_emul_config npm1300_emul_config_##inst = {   \
        .host_int = GPIO_DT_SPEC_INST_GET_OR( inst, host_int_gpios, { 0 } ), \
    };                                                                       \
    static struct npm1300_emul_data npm1300_emul_data_##inst;                \
    EMUL_DT_INST_DEFINE( inst, npm1300_emul_init, &npm1300_emul_data_##inst, &npm1300_emul_config_##inst, &npm1300_emul_api, NULL )

DT_INST_FOREACH_STATUS_OKAY( NPM1300_EMUL_DEFINE )

#if DT_HAS_CHOSEN( jkp_usb_key )
static void on_usb_key( struct input_event *evt, void *user_data )
{
    const struct emul *target = EMUL_DT_GET( DT_DRV_INST( 0 ) );
    struct npm1300_emul_data *data = target->data;
    bool present = false;

    ARG_UNUSED( user_data );

    if( evt->type != INPUT_EV_KEY || evt->value == 0 ) {
        return;
    }

    K_SPINLOCK( &data->lock )
    {
        present = !data->vbus;
    }
    npm1300_emul_set_vbus( target, present );
    LOG_INF( "USB %s", present ? "plugged in" : "unplugged" );
}

INPUT_CALLBACK_DEFINE( DEVICE_DT_GET( DT_CHOSEN( jkp_usb_key ) ), on_usb_key, NULL );
#endif
