#include <stdint.h>

#include <zos_errors.h>
#include <zos_vfs.h>

#include "progress.h"

#define SAVE_SIZE (4 + 50)

static uint8_t save_buf[SAVE_SIZE];

static zos_dev_t open_progress(uint8_t flags)
{
    zos_dev_t dev;

    dev = open(PROGRESS_FILE, flags);
    if (dev < 0)
        dev = open("H:/" PROGRESS_FILE, flags);
    if (dev < 0)
        dev = open("A:/" PROGRESS_FILE, flags);
    return dev;
}

uint8_t progress_load(uint8_t *flags, uint8_t count)
{
    zos_dev_t dev;
    uint16_t size;
    uint16_t got = 0;
    uint8_t i;

    if (count > 50)
        count = 50;

    for (i = 0; i < count; i++)
        flags[i] = 0;

    dev = open_progress(O_RDONLY);
    if (dev < 0)
        return 0;

    while (got < SAVE_SIZE) {
        size = (uint16_t)(SAVE_SIZE - got);
        if (read(dev, save_buf + got, &size) != ERR_SUCCESS || size == 0)
            break;
        got += size;
    }
    close(dev);

    if (got < SAVE_SIZE)
        return 0;
    if (save_buf[0] != PROGRESS_MAGIC0 ||
        save_buf[1] != PROGRESS_MAGIC1 ||
        save_buf[2] != PROGRESS_MAGIC2 ||
        save_buf[3] != PROGRESS_VERSION)
        return 0;

    for (i = 0; i < count; i++)
        flags[i] = save_buf[4 + i] ? 1 : 0;

    return 1;
}

void progress_save(const uint8_t *flags, uint8_t count)
{
    zos_dev_t dev;
    uint16_t size;
    uint16_t put = 0;
    uint8_t i;

    save_buf[0] = PROGRESS_MAGIC0;
    save_buf[1] = PROGRESS_MAGIC1;
    save_buf[2] = PROGRESS_MAGIC2;
    save_buf[3] = PROGRESS_VERSION;
    if (count > 50)
        count = 50;
    for (i = count; i < 50; i++)
        save_buf[4 + i] = 0;
    for (i = 0; i < count; i++)
        save_buf[4 + i] = flags[i] ? 1 : 0;

    dev = open_progress(O_WRONLY | O_CREAT | O_TRUNC);
    if (dev < 0)
        return;

    while (put < SAVE_SIZE) {
        size = (uint16_t)(SAVE_SIZE - put);
        if (write(dev, save_buf + put, &size) != ERR_SUCCESS || size == 0)
            break;
        put += size;
    }
    close(dev);
}
