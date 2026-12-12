/* Minimal epoll(7) emulation on top of poll(2), for platforms without epoll
 * (iOS). Only what the AoE engine's net code uses: epoll_create1, epoll_ctl
 * (ADD/MOD/DEL) and epoll_wait, with EPOLLIN/OUT/ERR/HUP/RDHUP and an
 * emulated EPOLLET (EPOLLOUT is reported once per edge, re-armed at most every
 * few milliseconds so nothing can stall and nothing busy-spins).
 * The epoll handle is a real file descriptor, so ::close() works on it. */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EPOLLIN     0x001u
#define EPOLLPRI    0x002u
#define EPOLLOUT    0x004u
#define EPOLLERR    0x008u
#define EPOLLHUP    0x010u
#define EPOLLRDHUP  0x2000u
#define EPOLLET     (1u << 31)

#define EPOLL_CTL_ADD 1
#define EPOLL_CTL_DEL 2
#define EPOLL_CTL_MOD 3

typedef union epoll_data {
	void *ptr;
	int fd;
	uint32_t u32;
	uint64_t u64;
} epoll_data_t;

struct epoll_event {
	uint32_t events;
	epoll_data_t data;
};

int epoll_create1(int flags);
int epoll_create(int size);
int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event);
int epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout);

#ifdef __cplusplus
}
#endif
