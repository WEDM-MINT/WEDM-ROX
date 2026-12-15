/* bez_ant.h - wersja tylko na Bluetooth (make BEZ_ANT=1).
 * Po co: program bez klucza sieci ANT+, ktorego nie wolno rozpowszechniac. Funkcje sd_ant_* sa zastapione pustymi,
 * ktore zwracaja blad, wiec kanaly ANT+ nigdy sie nie otwieraja, a reszta programu nie wymaga zmian.
 * Dolaczac po ant_interface.h. Wszystkie czujniki ida wtedy przez BLE (czujnik.c). */
#ifndef BEZ_ANT_H
#define BEZ_ANT_H
#ifdef BEZ_ANT
#include <stdint.h>
static inline uint32_t bez_ant_(int n, ...) { (void)n; return 1; }
#undef sd_ant_channel_rx_search_timeout_set   /* w ant_interface.h to makra */
#undef sd_ant_channel_open
#define sd_ant_enable(...)                                  bez_ant_(0, __VA_ARGS__)
#define sd_ant_event_get(...)                               bez_ant_(0, __VA_ARGS__)
#define sd_ant_network_address_set(...)                     bez_ant_(0, __VA_ARGS__)
#define sd_ant_lib_config_set(...)                          bez_ant_(0, __VA_ARGS__)
#define sd_ant_channel_assign(...)                          bez_ant_(0, __VA_ARGS__)
#define sd_ant_channel_id_set(...)                          bez_ant_(0, __VA_ARGS__)
#define sd_ant_channel_radio_freq_set(...)                  bez_ant_(0, __VA_ARGS__)
#define sd_ant_channel_period_set(...)                      bez_ant_(0, __VA_ARGS__)
#define sd_ant_channel_rx_search_timeout_set(...)           bez_ant_(0, __VA_ARGS__)
#define sd_ant_channel_low_priority_rx_search_timeout_set(...) bez_ant_(0, __VA_ARGS__)
#define sd_ant_channel_open(...)                            bez_ant_(0, __VA_ARGS__)
#define sd_ant_channel_close(...)                           bez_ant_(0, __VA_ARGS__)
#define sd_ant_broadcast_message_tx(...)                    bez_ant_(0, __VA_ARGS__)
#define sd_ant_acknowledge_message_tx(...)                  bez_ant_(0, __VA_ARGS__)
#endif
#endif
