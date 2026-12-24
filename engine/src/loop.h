#ifndef GDPI_LOOP_H
#define GDPI_LOOP_H

#include <stdbool.h>
#include <stdint.h>

/*
 * One thread, one epoll set (wepoll on Windows). Everything in relay.c and
 * dns.c runs on it, so those files need no locks of their own.
 */

struct ev_node {
    int fd;
    void (*on_event)(struct ev_node *node, uint32_t events);
};

/* Open the listeners and start the thread. */
bool loop_start(void);
/* Close every connection and wait for the thread to end. */
void loop_stop(void);
/* Run the timers now: another thread has left work for this one. */
void loop_wake(void);
bool loop_running(void);

/* Loopback port of the SOCKS5 listener (the app's own test connections). */
int loop_socks_port(void);
/* Port that redirected connections arrive on. */
int loop_relay_port(void);

int loop_add_fd(struct ev_node *node, uint32_t events);
int loop_mod_fd(struct ev_node *node, uint32_t events);
void loop_del_fd(int fd);
void loop_defer_free(void *ptr);

#endif /* GDPI_LOOP_H */
