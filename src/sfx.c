#include <stdint.h>

#include <zvb_hardware.h>
#include <zvb_sound.h>

#include "sfx.h"
#include "sounds_generated.h"

static const uint8_t *sfx_ptr;
static uint16_t sfx_len;
static uint16_t sfx_pos;
static uint8_t sfx_active;
static uint8_t sfx_id;
static uint8_t saved_page;

static void sound_begin(void)
{
    saved_page = zvb_config_dev_idx;
    zvb_map_peripheral(ZVB_PERI_SOUND_IDX);
}

static void sound_end(void)
{
    zvb_config_dev_idx = saved_page;
}

static void fifo_fill(void)
{
    while (sfx_pos < sfx_len &&
           (zvb_peri_sound_sample_conf & BIT(ZVB_SAMPLE_CONF_FULL_BIT)) == 0) {
        zvb_peri_sound_sample_fifo = sfx_ptr[sfx_pos++];
    }
}

void sfx_init(void)
{
    sound_begin();

    zvb_sound_initialize(1);
    zvb_sound_set_channels(SAMPTAB, SAMPTAB);
    zvb_sound_set_volume(VOL_75);
    zvb_sound_set_voices_vol(SAMPTAB, VOL_100);
    zvb_sound_set_hold(SAMPTAB, 1);

    zvb_peri_sound_select = SAMPTAB;
    zvb_peri_sound_sample_conf = BIT(ZVB_SAMPLE_CONF_SIZE_BIT);
    zvb_peri_sound_sample_div = SOUND_SAMPLE_DIV;

    sound_end();

    sfx_active = 0;
    sfx_pos = 0;
    sfx_len = 0;
    sfx_id = 0xFF;
}

void sfx_play(uint8_t id)
{
    uint8_t hold;

    if (id >= SFX_COUNT)
        return;

    /* The sample voice is monophonic.  Restarting the same effect while
       it is still in the FIFO queues a second copy and makes rapid
       pushes sound garbled, so let the current copy finish first. */
    if (sfx_active && sfx_id == id)
        return;

    sound_begin();

    /* Keep the sample voice stopped while the FIFO is filled, so it
       starts on valid data instead of latching a stale/empty sample. */
    hold = zvb_peri_sound_hold;
    zvb_peri_sound_hold = (uint8_t)(hold | SAMPTAB);

    sfx_ptr = sfx_data[id];
    sfx_len = sfx_length[id];
    sfx_pos = 0;
    sfx_id = id;
    sfx_active = sfx_len ? 1 : 0;

    fifo_fill();

    zvb_peri_sound_hold = (uint8_t)(hold & ~SAMPTAB);

    sound_end();
}

void sfx_stop(void)
{
    uint8_t hold;

    sound_begin();
    hold = zvb_peri_sound_hold;
    zvb_peri_sound_hold = (uint8_t)(hold | SAMPTAB);
    sound_end();
    sfx_active = 0;
}

void sfx_service(void)
{
    uint8_t hold;

    if (!sfx_active)
        return;

    sound_begin();

    fifo_fill();

    if (sfx_pos >= sfx_len &&
        (zvb_peri_sound_sample_conf & BIT(ZVB_SAMPLE_CONF_READY_BIT))) {
        hold = zvb_peri_sound_hold;
        zvb_peri_sound_hold = (uint8_t)(hold | SAMPTAB);
        sfx_active = 0;
    }

    sound_end();
}
