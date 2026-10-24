/*
 * rx_fifo_watch.h
 *
 * Main-loop detector for a stuck FDCAN Rx FIFO 0 (D-FW-2026-10-24-12). The Rx FIFO is normally emptied by the new-message interrupt within
 * microseconds. If it ends up non-empty with no interrupt callback running (a failed read left frames behind and the FIFO then filled, or an
 * interrupt was missed), nothing else drains it and reception stays dead (D-FW-2026-10-24-10). This watch sees "FIFO non-empty and the
 * callback counter has not moved" across at least RX_FIFO_WATCH_STUCK_MS and reports it once. Header-only and HAL-free so the same code runs in
 * the firmware (main.c) and in tests/test_pure_logic.c.
 */
#ifndef INC_RX_FIFO_WATCH_H_
#define INC_RX_FIFO_WATCH_H_

#include <stdint.h>

#define RX_FIFO_WATCH_STUCK_MS  5U    /* normal frames are drained in tens of microseconds; 5 ms of no progress with a non-empty FIFO is stuck */

typedef struct {
  uint32_t armed;       /* 1 = a non-empty FIFO was seen and is being timed */
  uint32_t seen_cb;     /* callback counter when the timing started */
  uint32_t seen_ms;     /* tick when the timing started */
  uint32_t events;      /* times the FIFO was declared stuck */
} RxFifoWatch;

static inline void RxFifoWatch_reset(RxFifoWatch *w) {
  w->armed = 0U;
  w->seen_cb = 0U;
  w->seen_ms = 0U;
  w->events = 0U;
}

/* Call once per main-loop pass. fill: Rx FIFO 0 fill level now. callbacks: count of Rx callbacks run so far. now_ms: millisecond tick.
 * Returns 1 when the FIFO has been non-empty for RX_FIFO_WATCH_STUCK_MS with no callback in between (the caller then drains it), else 0. */
static inline uint8_t RxFifoWatch_onPass(RxFifoWatch *w, uint32_t fill, uint32_t callbacks, uint32_t now_ms) {
  if (fill == 0U) {
    w->armed = 0U;
    return 0U;
  }
  if (!w->armed || callbacks != w->seen_cb) {
    w->armed = 1U;
    w->seen_cb = callbacks;
    w->seen_ms = now_ms;
    return 0U;
  }
  if ((uint32_t)(now_ms - w->seen_ms) < RX_FIFO_WATCH_STUCK_MS) {
    return 0U;
  }
  w->armed = 0U;
  w->events++;
  return 1U;
}

#endif /* INC_RX_FIFO_WATCH_H_ */
