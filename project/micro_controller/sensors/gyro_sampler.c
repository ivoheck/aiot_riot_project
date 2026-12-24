/*
 * Gyro sampler.
 *
 * A thread that waits for a start message, then reads the gyro every
 * GYRO_SAMPLER_PERIOD_MS until a stop message arrives. The read times are
 * scheduled from a fixed start time, so reading and printing do not add up
 * to drift.
 */

#include <stdio.h>
#include <stdint.h>

#include "gateways/coap_gateway.h"
#include "lsm6dsxx.h"
#include "lsm6dsxx_params.h"
#include "msg.h"
#include "thread.h"
#include "ztimer.h"

#include "gyro_sampler.h"

#define GYRO_SAMPLER_PERIOD_MS         (20U)
#define GYRO_SAMPLER_PRIO              (THREAD_PRIORITY_MAIN - 1)
#define GYRO_SAMPLER_MSG_TYPE_START    (0x5301)
#define GYRO_SAMPLER_MSG_TYPE_STOP     (0x5302)

static char _stack[THREAD_STACKSIZE_DEFAULT];
static kernel_pid_t _pid = KERNEL_PID_UNDEF;
static lsm6dsxx_t _dev;

/* Wait until the nth period since start has begun. */
static void _wait_for_slot(uint32_t start, uint32_t n)
{
    uint32_t deadline = start + n * GYRO_SAMPLER_PERIOD_MS;
    uint32_t now = ztimer_now(ZTIMER_MSEC);

    if (deadline > now) {
        ztimer_sleep(ZTIMER_MSEC, deadline - now);
    }
}

static void *_sampler_thread(void *arg)
{
    (void)arg;

    msg_t msg, queue[4];
    msg_init_queue(queue, 4);

    while (1) {
        msg_receive(&msg);
        if (msg.type != GYRO_SAMPLER_MSG_TYPE_START) {
            continue;
        }

        uint32_t start = ztimer_now(ZTIMER_MSEC);
        unsigned n = 1;

        while (1) {
            _wait_for_slot(start, n);

            if (msg_try_receive(&msg)) {
                if (msg.type == GYRO_SAMPLER_MSG_TYPE_STOP) {
                    break;
                }
            }

            lsm6dsxx_3d_data_t data;
            if (lsm6dsxx_read_gyro(&_dev, &data) != LSM6DSXX_OK) {
                printf("GYRO %u: read error\n", n);
            }
            else {
                printf("GYRO %u: %d %d %d\n", n, data.x, data.y, data.z);
                coap_gw_send_gyro((uint16_t)n, data.x, data.y, data.z);
            }
            n++;
        }
    }
    return NULL;
}

int gyro_sampler_init(void)
{
    if (lsm6dsxx_init(&_dev, &lsm6dsxx_params[0]) != LSM6DSXX_OK) {
        puts("gyro_sampler: gyro init failed");
        return -1;
    }

    _pid = thread_create(_stack, sizeof(_stack), GYRO_SAMPLER_PRIO, 0,
                         _sampler_thread, NULL, "gyro_sampler");
    return _pid;
}

void gyro_sampler_start(void)
{
    if (_pid == KERNEL_PID_UNDEF) {
        puts("gyro_sampler: not initialized");
        return;
    }
    msg_t msg = { .type = GYRO_SAMPLER_MSG_TYPE_START };
    msg_send(&msg, _pid);
}

void gyro_sampler_stop(void)
{
    if (_pid == KERNEL_PID_UNDEF) {
        return;
    }
    msg_t msg = { .type = GYRO_SAMPLER_MSG_TYPE_STOP };
    msg_send(&msg, _pid);
}
