#pragma once

/* Gyro sampler: reads the gyro in fixed intervals while a long press lasts. */

/* Starts the sampler thread. It waits for gyro_sampler_start(). Returns the
 * thread pid, or a negative value on error (-1 if the board has no gyro). */
int gyro_sampler_init(void);

/* Start sampling at GYRO_SAMPLER_PERIOD_MS until gyro_sampler_stop(). */
void gyro_sampler_start(void);

/* Stop sampling. Takes effect within one period, without blocking. */
void gyro_sampler_stop(void);
