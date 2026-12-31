// Experimental standalone connectivity probe. Not linked to the game or shipped.
// Run on a dedicated worker/process; libzt has process-global state.
// Only use an explicitly authorized private test network and test endpoints.
#include <ZeroTierSockets.h>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <thread>
#include <sys/stat.h>

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr std::array<unsigned char, 8> kProbe{'D','S','R','M','Z','T',1,0};

template<class T> bool parse(std::string_view value, T& out, int base) {
    const auto result = std::from_chars(value.data(), value.data()+value.size(), out, base);
    return result.ec == std::errc{} && result.ptr == value.data()+value.size();
}
template<class Fn> bool wait_until(Fn ready, std::chrono::seconds timeout) {
    const auto deadline = Clock::now()+timeout;
    while (Clock::now()<deadline) {
        if (ready()) return true;
        std::this_thread::sleep_for(50ms);
    }
    return false;
}
bool private_directory(const char* path) {
    struct stat st{};
    return lstat(path,&st)==0 && S_ISDIR(st.st_mode) && (st.st_mode & 0077)==0;
}
struct Node {
    bool started=false, joined=false;
    uint64_t network=0;
    Node()=default;
    Node(const Node&)=delete;
    Node& operator=(const Node&)=delete;
    ~Node() {
        if (joined) zts_net_leave(network);
        if (started) zts_node_free(); // terminal, process cannot restart libzt
    }
    bool start(const char* storage, uint64_t id) {
        network=id;
        if (!private_directory(storage)) {
            std::fprintf(stderr,"Use a private identity directory (mode 0700).\n");
            return false;
        }
        if (zts_init_from_storage(storage)!=ZTS_ERR_OK ||
            zts_init_allow_port_mapping(0)!=ZTS_ERR_OK ||
            zts_node_start()!=ZTS_ERR_OK) return false;
        started=true;
        if (!wait_until([]{return zts_node_is_online()==1;},45s)) {
            std::fprintf(stderr,"Node online timeout.\n"); return false;
        }
        std::printf("Public node ID: %010llx\n",static_cast<unsigned long long>(zts_node_get_id()));
        std::fflush(stdout);
        if (zts_net_join(network)!=ZTS_ERR_OK) return false;
        joined=true;
        if (!wait_until([&]{return zts_net_transport_is_ready(network)==1 &&
                                  zts_addr_is_assigned(network,ZTS_AF_INET)==1;},90s)) {
            std::fprintf(stderr,"Network not ready; verify private network authorization and IPv4 assignment.\n");
            return false;
        }
        return true;
    }
};
struct Socket {
    int fd=-1;
    Socket()=default;
    Socket(const Socket&)=delete;
    Socket& operator=(const Socket&)=delete;
    ~Socket(){if(fd>=0)zts_bsd_close(fd);}
    bool open(const char* local, unsigned short port, const char* peer, unsigned short remote) {
        fd=zts_bsd_socket(ZTS_AF_INET,ZTS_SOCK_DGRAM,ZTS_IPPROTO_UDP);
        if(fd<0 || zts_bind(fd,local,port)!=ZTS_ERR_OK || zts_set_blocking(fd,0)!=ZTS_ERR_OK) return false;
        zts_sockaddr_in address{};
        address.sin_len=sizeof(address); address.sin_family=ZTS_AF_INET;
        // sin_port is in network byte order; write explicitly, independent of host byte order.
        const unsigned char wire[2]={static_cast<unsigned char>(remote>>8),static_cast<unsigned char>(remote)};
        std::memcpy(&address.sin_port,wire,sizeof(wire));
        if(zts_inet_pton(ZTS_AF_INET,peer,&address.sin_addr)!=1) return false;
        return zts_bsd_connect(fd,reinterpret_cast<const zts_sockaddr*>(&address),sizeof(address))==ZTS_ERR_OK;
    }
    bool probe() {
        // Fixed test payload only. No gameplay, credentials, echo service, or arbitrary forwarding.
        // A connected UDP socket limits reads to the manually selected endpoint.
        bool sent=false, received=false;
        auto next=Clock::now(), deadline=next+30s;
        std::array<unsigned char,64> buffer{};
        while(Clock::now()<deadline) {
            const auto now=Clock::now();
            if(now>=next) {
                auto result=zts_bsd_send(fd,kProbe.data(),kProbe.size(),0);
                if(result==static_cast<ssize_t>(kProbe.size())) sent=true;
                next=now+250ms;
            }
            zts_pollfd event{fd,ZTS_POLLIN,0};
            int ready=zts_bsd_poll(&event,1,50);
            if(ready<0 || (event.revents&(ZTS_POLLERR|ZTS_POLLNVAL))) return false;
            if(ready>0 && (event.revents&ZTS_POLLIN)) {
                auto count=zts_bsd_recv(fd,buffer.data(),buffer.size(),0);
                if(count==static_cast<ssize_t>(kProbe.size()) &&
                   std::memcmp(buffer.data(),kProbe.data(),kProbe.size())==0) received=true;
            }
            // Keep sending briefly after receiving so the opposite probe can finish.
            if(sent&&received && deadline-now>2s) deadline=now+2s;
        }
        return sent&&received;
    }
};
}

int main(int argc,char** argv) {
    if(argc!=6) {
        std::fprintf(stderr,"Usage: nexus-probe PRIVATE_DIR NETWORK_HEX LOCAL_PORT PEER_IPV4 PEER_PORT\n");
        return 2;
    }
    uint64_t network=0; unsigned local=0,remote=0;
    if(std::strlen(argv[2])!=16 || !parse(std::string_view(argv[2]),network,16) || !network ||
       !parse(std::string_view(argv[3]),local,10) || !local || local>65535 ||
       !parse(std::string_view(argv[5]),remote,10) || !remote || remote>65535) return 2;
    Node node;
    if(!node.start(argv[1],network)) return 3;
    char address[ZTS_IP_MAX_STR_LEN]{};
    if(zts_addr_get_str(network,ZTS_AF_INET,address,sizeof(address))!=ZTS_ERR_OK) return 4;
    std::printf("Local virtual IPv4: %s\n",address);
    std::fflush(stdout);
    Socket socket;
    if(!socket.open(address,static_cast<unsigned short>(local),argv[4],static_cast<unsigned short>(remote))) {
        std::fprintf(stderr,"UDP setup failed.\n"); return 5;
    }
    if(!socket.probe()) {std::fprintf(stderr,"UDP probe failed or timed out.\n");return 6;}
    std::puts("Bidirectional UDP probe passed (route and peer identity not verified).");
    return 0;
}
