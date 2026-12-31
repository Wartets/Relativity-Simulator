#include "relativistic/distributed/network_utils.hpp"
#include <algorithm>
#include <cstring>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#endif

namespace Relativistic::Distributed {

std::vector<std::string> enumerate_local_ipv4_addresses() {
	std::vector<std::string> result;
#if defined(_WIN32)
	WSADATA wsa{};
	const bool wsa_ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
	if (wsa_ok) {
		char hostname[256]{};
		if (gethostname(hostname, sizeof(hostname)) == 0) {
			addrinfo hints{};
			hints.ai_family = AF_INET;
			hints.ai_socktype = SOCK_DGRAM;
			addrinfo* info = nullptr;
			if (getaddrinfo(hostname, nullptr, &hints, &info) == 0 && info != nullptr) {
				for (addrinfo* p = info; p != nullptr; p = p->ai_next) {
					if (p->ai_family == AF_INET && p->ai_addr != nullptr) {
						char buf[INET_ADDRSTRLEN]{};
						const auto* sin = reinterpret_cast<const sockaddr_in*>(p->ai_addr);
						if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf)) != nullptr) {
							std::string ip(buf);
							if (ip != "127.0.0.1" && std::find(result.begin(), result.end(), ip) == result.end()) {
								result.push_back(std::move(ip));
							}
						}
					}
				}
				freeaddrinfo(info);
			}
		}
		WSACleanup();
	}
#else
	ifaddrs* ifa = nullptr;
	if (getifaddrs(&ifa) == 0 && ifa != nullptr) {
		for (ifaddrs* p = ifa; p != nullptr; p = p->ifa_next) {
			if (p->ifa_addr != nullptr && p->ifa_addr->sa_family == AF_INET && (p->ifa_flags & IFF_UP) != 0U && (p->ifa_flags & IFF_LOOPBACK) == 0U) {
				char buf[INET_ADDRSTRLEN]{};
				const auto* sin = reinterpret_cast<const sockaddr_in*>(p->ifa_addr);
				if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf)) != nullptr) {
					std::string ip(buf);
					if (ip != "127.0.0.1" && std::find(result.begin(), result.end(), ip) == result.end()) {
						result.push_back(std::move(ip));
					}
				}
			}
		}
		freeifaddrs(ifa);
	}
#endif
	if (result.empty()) {
		result.emplace_back("127.0.0.1");
	}
	return result;
}

}
