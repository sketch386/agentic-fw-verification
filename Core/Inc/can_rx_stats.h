/*
 * can_rx_stats.h
 *
 * Receive-side counters for the FDCAN Rx FIFO 0 drain loop (HW-011/HW-012, D-FW-2026-10-10-07). Header-only and
 * HAL-free so the same code runs in the firmware and in tests/test_pure_logic.c. All fields are plain uint32_t so
 * the SDO parameter table can point straight at them (read-only).
 *
 * Test frames: the CAN burst host build (main.c, CAN_BURST_HOST) sends FUNC_RECEIVE_PDO_4 frames (the dispatcher
 * ignores them: no reply, no watchdog kick) with data[0..3] = a running sequence number (LE) and data[4..7] =
 * CAN_RX_STATS_MAGIC. The receiver tracks the sequence so a lost frame shows up as a gap, independent of how many
 * frames the sender thinks it sent.
 */
#ifndef INC_CAN_RX_STATS_H_
#define INC_CAN_RX_STATS_H_

#include <stdint.h>
#include <string.h>

#define CAN_RX_STATS_DRAIN_CAP   8U                 /* must equal the cap in HAL_FDCAN_RxFifo0Callback() */
#define CAN_RX_STATS_FUNC_SHIFT  7U
#define CAN_RX_STATS_FUNC_PDO_4  0x0AU              /* FUNC_RECEIVE_PDO_4 */
#define CAN_RX_STATS_MAGIC       0xB0A57E57UL

typedef struct {
  uint32_t rx_frames;          /* frames popped from the FIFO and decoded (any ID) */
  uint32_t callbacks;          /* RX FIFO 0 new-message callbacks run */
  uint32_t drain_cap_hits;     /* callbacks that stopped at the cap with the FIFO still non-empty */
  uint32_t max_drained;        /* most frames drained in one callback */
  uint32_t max_fill_at_entry;  /* highest FIFO fill level seen on entering a callback */
  uint32_t fifo_lost_events;   /* RF0L (message lost, FIFO overrun) seen */
  uint32_t seq_received;       /* test frames (PDO_4 + magic) received */
  uint32_t seq_gaps;           /* test frames missing between consecutive received sequence numbers */
  uint32_t seq_bursts;         /* sequence restarts (a new burst began) */
  uint32_t seq_last;           /* last sequence number seen */
  uint32_t seq_have_last;      /* 1 once seq_last is valid */
} CanRxStats;

static inline void CanRxStats_reset(CanRxStats *s) {
  memset(s, 0, sizeof(*s));
}

/* Call once per callback, after the drain loop: fill level seen on entry, frames drained, FIFO level still
 * non-zero when the loop ended. */
static inline void CanRxStats_onCallback(CanRxStats *s, uint32_t fill_at_entry, uint32_t drained, uint32_t fill_left) {
  s->callbacks++;
  if (fill_at_entry > s->max_fill_at_entry) {
    s->max_fill_at_entry = fill_at_entry;
  }
  if (drained > s->max_drained) {
    s->max_drained = drained;
  }
  if (drained >= CAN_RX_STATS_DRAIN_CAP && fill_left > 0U) {
    s->drain_cap_hits++;
  }
}

static inline void CanRxStats_onFifoLost(CanRxStats *s) {
  s->fifo_lost_events++;
}

/* Call for every decoded frame. `id` is the 11-bit Standard ID. */
static inline void CanRxStats_onFrame(CanRxStats *s, uint32_t id, const uint8_t *data, uint8_t size) {
  s->rx_frames++;
  if ((id >> CAN_RX_STATS_FUNC_SHIFT) != CAN_RX_STATS_FUNC_PDO_4 || size != 8U) {
    return;
  }
  uint32_t seq, magic;
  memcpy(&seq, &data[0], sizeof(seq));
  memcpy(&magic, &data[4], sizeof(magic));
  if (magic != CAN_RX_STATS_MAGIC) {
    return;
  }
  s->seq_received++;
  if (s->seq_have_last != 0U) {
    if (seq > s->seq_last) {
      s->seq_gaps += seq - s->seq_last - 1U;          /* frames that never arrived */
    } else {
      s->seq_bursts++;                                  /* sequence restarted: a new burst, not a loss */
      s->seq_gaps += seq;                               /* a burst starts at 0: frames before this one were lost */
    }
  } else {
    s->seq_bursts++;
    s->seq_gaps += seq;                                 /* reset the counters before a burst, not in the middle of one */
  }
  s->seq_last = seq;
  s->seq_have_last = 1U;
}

#endif /* INC_CAN_RX_STATS_H_ */
