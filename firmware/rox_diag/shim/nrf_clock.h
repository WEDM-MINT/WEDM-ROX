/* Minimalny zamiennik nrf_clock.h dla sterownika USB TinyUSB (dcd_nrf5x.c).
 * Dlaczego: pelny nrfx z SDK 15.3 ciagnie sdk_config.h i glue,
 * a sterownik potrzebuje tylko trzech funkcji zegara HF. API jak nrfx 1.x. */
#ifndef ROX_SHIM_NRF_CLOCK_H
#define ROX_SHIM_NRF_CLOCK_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "nrf.h"

typedef enum { NRF_CLOCK_HFCLK_LOW_ACCURACY = 0, NRF_CLOCK_HFCLK_HIGH_ACCURACY = 1 } nrf_clock_hfclk_t;
typedef enum {
    NRF_CLOCK_TASK_HFCLKSTART = offsetof(NRF_CLOCK_Type, TASKS_HFCLKSTART),
    NRF_CLOCK_TASK_HFCLKSTOP  = offsetof(NRF_CLOCK_Type, TASKS_HFCLKSTOP),
} nrf_clock_task_t;
typedef enum {
    NRF_CLOCK_EVENT_HFCLKSTARTED = offsetof(NRF_CLOCK_Type, EVENTS_HFCLKSTARTED),
} nrf_clock_event_t;

static inline bool nrf_clock_hf_is_running(nrf_clock_hfclk_t src)
{
    uint32_t s = NRF_CLOCK->HFCLKSTAT;
    return (s & CLOCK_HFCLKSTAT_STATE_Msk) && ((s & CLOCK_HFCLKSTAT_SRC_Msk) == ((uint32_t)src << CLOCK_HFCLKSTAT_SRC_Pos));
}
static inline void nrf_clock_task_trigger(nrf_clock_task_t t) { *(volatile uint32_t *)((uint8_t *)NRF_CLOCK + t) = 1; }
static inline void nrf_clock_event_clear(nrf_clock_event_t e)
{
    *(volatile uint32_t *)((uint8_t *)NRF_CLOCK + e) = 0;
    (void)*(volatile uint32_t *)((uint8_t *)NRF_CLOCK + e);
}
#endif
