/*
 * Gyro sampler.
 *
 * A thread that waits for a start message, then reads the gyro every
 * GYRO_SAMPLER_PERIOD_MS until a stop message arrives. The read times are
 * scheduled from a fixed start time, so reading and printing do not add up
 * to drift.
 */

#include <stdio.h>

#include "msg.h"
#include "saul.h"
#include "saul_reg.h"
#include "thread.h"
#include "ztimer.h"

#include "gyro_sampler.h"

#define GYRO_SAMPLER_PERIOD_MS         (20U)
#define GYRO_SAMPLER_PRIO              (THREAD_PRIORITY_MAIN - 1)
#define GYRO_SAMPLER_MSG_TYPE_START    (0x5301)
#define GYRO_SAMPLER_MSG_TYPE_STOP     (0x5302)

static char _stack[THREAD_STACKSIZE_DEFAULT];
static kernel_pid_t _pid = KERNEL_PID_UNDEF;
static saul_reg_t *_gyro;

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

            phydat_t data;
            int dims = saul_reg_read(_gyro, &data);
            if (dims != 3) {
                printf("GYRO %u: read error %d\n", n, dims);
            }
            else {
                printf("GYRO %u: %d %d %d\n", n,
                       data.val[0], data.val[1], data.val[2]);
            }
            n++;
        }
    }
    return NULL;
}

int gyro_sampler_init(void)
{
    _gyro = saul_reg_find_type(SAUL_SENSE_GYRO);
    if (_gyro == NULL) {
        puts("gyro_sampler: no gyro found");
        return -1;
    }

    _pid = thread_create(_stack, sizeof(_stack), GYRO_SAMPLER_PRIO, 0,
                         _sampler_thread, NULL, "gyro_sampler");
    return _pid;
}

void gyro_sampler_start(void)
{
    msg_t msg = { .type = GYRO_SAMPLER_MSG_TYPE_START };
    msg_send(&msg, _pid);
}

void gyro_sampler_stop(void)
{
    msg_t msg = { .type = GYRO_SAMPLER_MSG_TYPE_STOP };
    msg_send(&msg, _pid);
}
