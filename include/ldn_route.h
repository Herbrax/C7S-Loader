#pragma once

#include <stdbool.h>
#include <switch.h>

typedef struct {
    char ssid[33];
    u8 node_count;
    u8 node_count_max;
    s16 channel;
    s16 link_level;
    s32 version;
    u32 host_ip;
    bool joinable;
    char problem[48];
} LdnLobbyInfo;

Result ldn_route_init(void);
int ldn_route_scan(void);
void ldn_route_scan_async(void);   /* scan on a worker thread; UI stays live */
bool ldn_route_scanning(void);     /* a scan is in progress */
int ldn_route_scan_count(void);
const LdnLobbyInfo *ldn_route_scan_item(int index);
int ldn_route_join(int index);
bool ldn_route_set_payload(const char *filename); /* pick the Civ7LDN .C7S to inject */
const char *ldn_route_payload_name(void);
int ldn_route_payload_lines(void);
void ldn_route_send_loader(void);
void ldn_route_send_test(void);
void ldn_route_send_chat(const char *text);        /* send one chat line (typed) */
void ldn_route_stop(void);
void ldn_route_start(void);
void ldn_route_shutdown(void);
bool ldn_route_active(void);
bool ldn_route_connected(void);     /* ldnConnect succeeded (link up) */
bool ldn_route_joined(void);        /* registered as a player in the lobby */
int  ldn_route_join_attempt(void);  /* FireCONN attempt 1..3 while joining */
bool ldn_route_join_failed(void);   /* the last join attempt failed */
const char *ldn_route_join_error(void);
void ldn_route_clear_join_error(void);
bool ldn_route_injecting(void);     /* loader payload lines are being sent */
int  ldn_route_chat_sent(void);
int  ldn_route_chat_total(void);
bool ldn_route_loader_sent(void);
const char *ldn_route_status(void);
const char *ldn_route_log(void);
