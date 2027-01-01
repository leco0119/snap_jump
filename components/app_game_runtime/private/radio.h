// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SJ_RADIO_MTU 1470  /* ESP-NOW v2 payload bytes */
/* Cover the 220 ms disconnect window at 60 Hz plus two touch edges. */
enum { SJ_RADIO_RX_SLOTS = 16 };

/* Stable radio index for discovery and resolving ties. After the title
 * screen either node can run the world. Unpaired hardware returns 0. */
int sj_radio_role(void);
bool sj_radio_start(void);
void sj_radio_stop(void);

/* No wait for a peer. True confirms queueing only. Caller retains data.
 * On busy/error, retry the current state on a subsequent game tick. */
bool sj_radio_send(const void *data, size_t length);

/* Pop one complete packet, or return 0. Use an SJ_RADIO_MTU-byte buffer.
 * Oversize packets are discarded. Optional arrival_us is local esp_timer time. */
size_t sj_radio_recv(void *data, size_t capacity, int64_t *arrival_us);
