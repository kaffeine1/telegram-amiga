/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TG_NET_H
#define TG_NET_H

/**
 * TCP/network operation result.
 *
 * TG_NET_CLOSED means the peer closed the connection cleanly. TG_NET_UNSUPPORTED
 * is returned by platform stubs that do not implement networking yet.
 * TG_NET_TIMEOUT means a bounded recv() elapsed with no data and nothing
 * consumed from the stream, so the caller may safely retry (used by the
 * encrypted-query receive loop to keep polling within its time budget instead
 * of hard-failing on the first quiet interval).
 */
typedef enum tg_net_status {
    TG_NET_OK = 0,
    TG_NET_INVALID_ARGUMENT = 1,
    TG_NET_RESOLVE_FAILED = 2,
    TG_NET_CONNECT_FAILED = 3,
    TG_NET_SEND_FAILED = 4,
    TG_NET_RECV_FAILED = 5,
    TG_NET_CLOSED = 6,
    TG_NET_UNSUPPORTED = 7,
    TG_NET_TIMEOUT = 8
} tg_net_status;

/**
 * Portable connection handle.
 *
 * platform_handle is owned by the platform backend while is_open is non-zero.
 * Callers should initialize with tg_net_connection_init() and close with
 * tg_net_close().
 */
typedef struct tg_net_connection {
    long platform_handle;
    int is_open;
#if defined(TG_GUI_DEVICES_APART)
    struct tg_proxy_link *link; /* it goes through a proxy (tg_proxy.c) */
#endif
} tg_net_connection;

/**
 * Resets a connection object to a closed state.
 */
void tg_net_connection_init(tg_net_connection *connection);

/**
 * Sets the TCP connect timeout used by platform backends that support it.
 *
 * A value of 0 keeps the platform default blocking behavior. Non-zero values
 * are expressed in seconds and are clamped by tg_net_set_connect_timeout_seconds().
 */
void tg_net_set_connect_timeout_seconds(unsigned long seconds);

/**
 * Returns the currently configured TCP connect timeout in seconds.
 *
 * A return value of 0 means no application-level timeout was requested.
 */
unsigned long tg_net_connect_timeout_seconds(void);

/**
 * Network waits run in one-second steps. Once one has lasted
 * TG_NET_BREAK_AFTER seconds, a requested break ends it as a timeout with
 * nothing consumed, and while a break is requested no new connection starts.
 * A link that answers rarely waits that long, so in practice only a stalled
 * one is cut short.
 */
#define TG_NET_BREAK_AFTER 2UL

/**
 * Installs the check behind tg_net_break_requested() (0 removes it). The GUI
 * passes one that sees a Workbench reset warning or a click on the close
 * gadget waiting in its queues, so a dead link cannot hold either for
 * minutes.
 */
void tg_net_set_break_check(int (*check)(void));

/**
 * Non-zero when the installed check asks the network to stop waiting, or the
 * user pressed Ctrl+C (tg_platform_break_pending). Only looks: nothing is
 * cleared.
 */
int tg_net_break_requested(void);

#if defined(TG_GUI_DEVICES_APART)
/**
 * Called over and over while tg_net_recv() finds nothing to read (0 removes
 * it), for what cannot stand still meanwhile. It has to be back within a few
 * hundredths of a second, some of which it should spend waiting, and must
 * not use the network.
 */
void tg_net_set_idle(void (*idle)(void));
#endif

/**
 * Opens a TCP connection to host:port.
 *
 * error_buffer is caller-owned and optional; when provided, the platform may
 * write a NUL-terminated diagnostic string. The connection must be closed with
 * tg_net_close() after a successful return.
 */
tg_net_status tg_net_connect(tg_net_connection *connection, const char *host, const char *port,
                             char *error_buffer, unsigned long error_buffer_size);

/**
 * Sends up to byte_count bytes.
 *
 * bytes_sent is caller-owned and receives the actual number of bytes written.
 * Short writes are possible and should be handled by the caller.
 */
tg_net_status tg_net_send(tg_net_connection *connection, const void *data,
                          unsigned long byte_count, unsigned long *bytes_sent,
                          char *error_buffer, unsigned long error_buffer_size);

/**
 * Receives up to buffer_size bytes into caller-owned buffer.
 *
 * bytes_received receives the actual number of bytes read. TG_NET_CLOSED means
 * the remote peer closed the connection and no more data is available.
 */
tg_net_status tg_net_recv(tg_net_connection *connection, void *buffer,
                          unsigned long buffer_size, unsigned long *bytes_received,
                          char *error_buffer, unsigned long error_buffer_size);

/**
 * Tests whether an open TCP connection can be read without blocking.
 *
 * Returns 1 when data (or EOF) is ready, 0 when the socket is currently quiet,
 * and -1 on invalid arguments or a platform polling error.
 */
int tg_net_poll_readable(tg_net_connection *connection,
                         char *error_buffer, unsigned long error_buffer_size);

/**
 * Closes an open connection. Safe to call on an already closed object.
 */
void tg_net_close(tg_net_connection *connection);

/**
 * Convenience helper that connects and immediately closes the TCP connection.
 */
tg_net_status tg_net_tcp_probe(const char *host, const char *port,
                               char *error_buffer, unsigned long error_buffer_size);

/**
 * Returns a static string for status. The caller must not free it.
 */
const char *tg_net_status_name(tg_net_status status);

/* Transfer measurement (TG_DIAG_XFER builds only, never a release): where the
   time of one file part goes. A microsecond clock, one running sum per cost
   centre, and one log line per part with the sums since the last line. In any
   other build the macros are empty statements and generate no code. */
#if defined(TG_DIAG_XFER)
enum {
    TG_XFER_RECV_US,   /* inside the platform receive (its wait included) */
    TG_XFER_RECV_CALLS,
    TG_XFER_RECV_BYTES,
    TG_XFER_SEND_US,
    TG_XFER_WAIT_US,   /* a reply's length header: server time + round trip */
    TG_XFER_STREAM_US, /* the rest of that reply */
    TG_XFER_PACKETS,
    TG_XFER_ENC_US,
    TG_XFER_DEC_US,
    TG_XFER_WRITE_US,  /* the part written to the file */
    TG_XFER_LOG_US,    /* the diagnostic log itself */
    TG_XFER_LOOP_US,   /* the GUI loop between two transfer steps */
    TG_XFER_COUNT
};
void tg_net_xfer_reset(void);
void tg_net_xfer_add(int slot, unsigned long value);
void tg_net_xfer_start(int slot);
void tg_net_xfer_stop(int slot);
void tg_net_xfer_report(const char *what, unsigned long offset);
unsigned long tg_net_xfer_clock_ms(void); /* for the log's time stamps */
/* The TCP buffers the stack gave the last connection, as the platform read
   them back (-1 = not known); logged once per connect. */
extern long tg_net_xfer_sndbuf;
extern long tg_net_xfer_rcvbuf;
#define TG_XFER_RESET() tg_net_xfer_reset()
#define TG_XFER_ADD(slot, value) tg_net_xfer_add((slot), (unsigned long)(value))
#define TG_XFER_START(slot) tg_net_xfer_start(slot)
#define TG_XFER_STOP(slot) tg_net_xfer_stop(slot)
#define TG_XFER_REPORT(what, offset) tg_net_xfer_report((what), (unsigned long)(offset))
#else
#define TG_XFER_RESET() ((void)0)
#define TG_XFER_ADD(slot, value) ((void)0)
#define TG_XFER_START(slot) ((void)0)
#define TG_XFER_STOP(slot) ((void)0)
#define TG_XFER_REPORT(what, offset) ((void)0)
#endif

#endif
