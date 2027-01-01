// SPDX-License-Identifier: Apache-2.0
// Standalone product build. No configured peers, ESP-NOW startup or link key.
#include "private/radio.h"

int sj_radio_role(void) { return 0; }
bool sj_radio_start(void) { return false; }
void sj_radio_stop(void) {}

bool sj_radio_send(const void *data, size_t length)
{
    (void)data;
    (void)length;
    return false;
}

size_t sj_radio_recv(void *data, size_t capacity, int64_t *arrival_us)
{
    (void)data;
    (void)capacity;
    (void)arrival_us;
    return 0;
}
