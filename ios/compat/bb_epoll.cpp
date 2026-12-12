#include "bb_epoll.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

// EPOLLOUT of an edge-triggered fd is re-armed after this long at the latest.
constexpr auto kRearm = std::chrono::milliseconds(15);

struct Entry {
	int fd;
	uint32_t events;
	epoll_data_t data;
	bool out_reported = false;
	Clock::time_point out_at{};
};

struct Instance {
	std::mutex m;
	std::vector<Entry> entries;
};

std::mutex g_lock;
std::map<int, std::shared_ptr<Instance>> g_instances;

std::shared_ptr<Instance> find(int epfd) {
	std::lock_guard<std::mutex> lk(g_lock);
	auto it = g_instances.find(epfd);
	return it == g_instances.end() ? nullptr : it->second;
}

} // namespace

extern "C" int epoll_create1(int) {
	// A real descriptor so the caller can ::close() it like an epoll fd.
	int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	std::lock_guard<std::mutex> lk(g_lock);
	g_instances[fd] = std::make_shared<Instance>();  // replaces a stale closed one
	return fd;
}

extern "C" int epoll_create(int size) {
	if (size <= 0) { errno = EINVAL; return -1; }
	return epoll_create1(0);
}

extern "C" int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event) {
	auto inst = find(epfd);
	if (!inst) { errno = EBADF; return -1; }
	std::lock_guard<std::mutex> lk(inst->m);
	auto it = std::find_if(inst->entries.begin(), inst->entries.end(), [fd](const Entry &e) { return e.fd == fd; });
	switch (op) {
	case EPOLL_CTL_ADD:
		if (it != inst->entries.end()) { errno = EEXIST; return -1; }
		if (!event) { errno = EFAULT; return -1; }
		inst->entries.push_back(Entry{fd, event->events, event->data});
		return 0;
	case EPOLL_CTL_MOD:
		if (it == inst->entries.end()) { errno = ENOENT; return -1; }
		if (!event) { errno = EFAULT; return -1; }
		it->events = event->events; it->data = event->data; it->out_reported = false;
		return 0;
	case EPOLL_CTL_DEL:
		if (it == inst->entries.end()) { errno = ENOENT; return -1; }
		inst->entries.erase(it);
		return 0;
	default:
		errno = EINVAL;
		return -1;
	}
}

extern "C" int epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout) {
	if (maxevents <= 0 || !events) { errno = EINVAL; return -1; }
	auto inst = find(epfd);
	if (!inst) { errno = EBADF; return -1; }

	const auto deadline = timeout < 0 ? Clock::time_point::max()
		: Clock::now() + std::chrono::milliseconds(timeout);

	for (;;) {
		std::vector<pollfd> pfds;
		std::vector<int> fds;
		auto now = Clock::now();
		auto next_rearm = Clock::time_point::max();
		{
			std::lock_guard<std::mutex> lk(inst->m);
			pfds.reserve(inst->entries.size());
			for (Entry &e : inst->entries) {
				short want = 0;
				if (e.events & (EPOLLIN | EPOLLRDHUP)) want |= POLLIN;
				if (e.events & EPOLLPRI) want |= POLLPRI;
				if (e.events & EPOLLOUT) {
					bool armed = !(e.events & EPOLLET) || !e.out_reported || now - e.out_at >= kRearm;
					if (armed) want |= POLLOUT;
					else next_rearm = std::min(next_rearm, e.out_at + kRearm);
				}
				pfds.push_back(pollfd{e.fd, want, 0});
				fds.push_back(e.fd);
			}
		}

		auto until = std::min(deadline, next_rearm);
		int wait_ms;
		if (until == Clock::time_point::max()) wait_ms = -1;
		else {
			auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - now).count();
			wait_ms = (int)std::max<long long>(0, left);
		}

		int r = poll(pfds.empty() ? nullptr : pfds.data(), (nfds_t)pfds.size(), wait_ms);
		if (r < 0) {
			if (errno == EINTR) continue;
			return -1;
		}

		int n = 0;
		now = Clock::now();
		{
			std::lock_guard<std::mutex> lk(inst->m);
			for (size_t i = 0; i < pfds.size() && n < maxevents; ++i) {
				short rev = pfds[i].revents;
				if (!rev) continue;
				auto it = std::find_if(inst->entries.begin(), inst->entries.end(),
					[&](const Entry &e) { return e.fd == fds[i]; });
				if (it == inst->entries.end()) continue;  // removed meanwhile
				uint32_t out = 0;
				if (rev & POLLIN) out |= (it->events & EPOLLIN);
				if (rev & POLLPRI) out |= (it->events & EPOLLPRI);
				if (rev & POLLOUT) {
					out |= EPOLLOUT;
					it->out_reported = true;
					it->out_at = now;
				}
				if (rev & POLLERR) out |= EPOLLERR;
				if (rev & POLLHUP) out |= EPOLLHUP | (it->events & EPOLLRDHUP);
				if (rev & POLLNVAL) out |= EPOLLERR;
				if (!out) continue;
				events[n].events = out;
				events[n].data = it->data;
				++n;
			}
		}
		if (n > 0) return n;
		if (Clock::now() >= deadline) return 0;
	}
}
