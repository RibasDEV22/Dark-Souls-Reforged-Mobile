#include "com_dsrnative_nexus_NativeNode.h"
#include <ZeroTierSockets.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

namespace {
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
enum State : jint { Failed=-1, New=0, Starting=1, Joining=2, Ready=3, Closed=4 };
std::mutex lock;
State state=New;
bool started=false, joined=false;
uint64_t network=0;
Clock::time_point deadline{};
constexpr size_t max_packet=1180;
int udp=-1;
jlong active_handle=0, next_handle=0;
void close_udp() {
    if (udp>=0) (void)zts_bsd_close(udp);
    udp=-1;
    active_handle=0;
}
bool private_ipv4(const unsigned char* p) {
    return p[0]==10 || (p[0]==172 && p[1]>=16 && p[1]<=31) ||
        (p[0]==192 && p[1]==168);
}
bool transient_socket_error(ssize_t result) {
    return result==ZTS_ERR_SOCKET && (zts_errno==ZTS_EAGAIN || zts_errno==ZTS_EINTR);
}

// Caller holds lock. Terminal cleanup; no retry after initialization begins.
void finish(State terminal) {
    close_udp();
    if (joined) { (void)zts_net_leave(network); joined=false; }
    if (started) { (void)zts_node_free(); started=false; }
    network=0;
    state=terminal;
}
bool private_dir(const char* path) {
    struct stat info{};
    return lstat(path,&info)==0 && S_ISDIR(info.st_mode) &&
        info.st_uid==geteuid() && (info.st_mode & 0077)==0;
}
bool transport_ready() {
    return zts_node_is_online()==1 && zts_net_transport_is_ready(network)==1 &&
        zts_addr_is_assigned(network,ZTS_AF_INET)==1;
}
}

JNIEXPORT jint JNICALL Java_com_dsrnative_nexus_NativeNode_nativeStart(
        JNIEnv* env,jclass,jbyteArray bytes,jlong id) {
    std::lock_guard guard(lock);
    if (state!=New) return state;
    if (!bytes || id==0) return Failed;
    const jsize n=env->GetArrayLength(bytes);
    if (n<=0 || n>4095) return Failed;
    std::array<char,4096> path{};
    env->GetByteArrayRegion(bytes,0,n,reinterpret_cast<jbyte*>(path.data()));
    if (env->ExceptionCheck()) return Failed;
    if (path[0]!='/' || std::find(path.begin(),path.begin()+n,'\0')!=path.begin()+n ||
        !private_dir(path.data())) return Failed;
    network=static_cast<uint64_t>(id);
    // Do not permit another initialization attempt after touching global SDK state.
    state=Failed;
    if (zts_init_from_storage(path.data())!=ZTS_ERR_OK ||
        zts_init_allow_port_mapping(0)!=ZTS_ERR_OK ||
        zts_node_start()!=ZTS_ERR_OK) {
        finish(Failed);
        return state;
    }
    started=true;
    deadline=Clock::now()+45s;
    state=Starting;
    return state;
}

JNIEXPORT jint JNICALL Java_com_dsrnative_nexus_NativeNode_nativePoll(JNIEnv*,jclass) {
    std::lock_guard guard(lock);
    const auto now=Clock::now();
    if (state==Starting) {
        if (now>=deadline) finish(Failed);
        else if (zts_node_is_online()==1) {
            if (zts_net_join(network)!=ZTS_ERR_OK) finish(Failed);
            else { joined=true; state=Joining; deadline=now+90s; }
        }
    } else if (state==Joining) {
        if (now>=deadline) finish(Failed);
        else if (transport_ready()) state=Ready;
    } else if (state==Ready && !transport_ready()) {
        // Allow the existing node/network to recover, never reinitialize it.
        close_udp();
        state=Joining;
        deadline=now+90s;
    }
    return state;
}

JNIEXPORT jlong JNICALL Java_com_dsrnative_nexus_NativeNode_nativeNodeId(JNIEnv*,jclass) {
    std::lock_guard guard(lock);
    if (!started || zts_node_is_online()!=1) return 0;
    return static_cast<jlong>(zts_node_get_id());
}

JNIEXPORT jstring JNICALL Java_com_dsrnative_nexus_NativeNode_nativeIpv4(JNIEnv* env,jclass) {
    std::lock_guard guard(lock);
    if (state!=Ready || !transport_ready()) return nullptr;
    std::array<char,ZTS_IP_MAX_STR_LEN> address{};
    if (zts_addr_get_str(network,ZTS_AF_INET,address.data(),address.size())!=ZTS_ERR_OK)
        return nullptr;
    address.back()='\0';
    return env->NewStringUTF(address.data());
}

JNIEXPORT void JNICALL Java_com_dsrnative_nexus_NativeNode_nativeShutdown(JNIEnv*,jclass) {
    std::lock_guard guard(lock);
    if (state!=Closed) finish(Closed);
}


// All socket operations share the node lock. A stale Java handle must not close
// or send through a subsequently opened descriptor.
JNIEXPORT jlong JNICALL Java_com_dsrnative_nexus_NativeNode_nativeOpenUdp(
        JNIEnv* env,jclass,jbyteArray peer,jint local_port,jint remote_port) {
    std::lock_guard guard(lock);
    if (state!=Ready || !transport_ready() || udp>=0 || !peer ||
        env->GetArrayLength(peer)!=4 || local_port<1 || local_port>65535 ||
        remote_port<1 || remote_port>65535 || next_handle==std::numeric_limits<jlong>::max()) return 0;
    std::array<unsigned char,4> remote{};
    env->GetByteArrayRegion(peer,0,4,reinterpret_cast<jbyte*>(remote.data()));
    if (env->ExceptionCheck() || !private_ipv4(remote.data())) return 0;
    std::array<char,ZTS_IP_MAX_STR_LEN> local{};
    std::array<unsigned char,4> local_bytes{};
    if (zts_addr_get_str(network,ZTS_AF_INET,local.data(),local.size())!=ZTS_ERR_OK ||
        zts_inet_pton(ZTS_AF_INET,local.data(),local_bytes.data())!=1 ||
        !private_ipv4(local_bytes.data()) || local_bytes==remote) return 0;
    udp=zts_bsd_socket(ZTS_AF_INET,ZTS_SOCK_DGRAM,ZTS_IPPROTO_UDP);
    if (udp<0) return 0;
    zts_sockaddr_in address{};
    address.sin_len=sizeof(address);
    address.sin_family=ZTS_AF_INET;
    unsigned char port[2]={static_cast<unsigned char>(remote_port>>8),
        static_cast<unsigned char>(remote_port)};
    std::memcpy(&address.sin_port,port,sizeof(port));
    std::memcpy(&address.sin_addr,remote.data(),remote.size());
    if (zts_bind(udp,local.data(),static_cast<unsigned short>(local_port))!=ZTS_ERR_OK ||
        zts_set_blocking(udp,0)!=ZTS_ERR_OK ||
        zts_bsd_connect(udp,reinterpret_cast<const zts_sockaddr*>(&address),sizeof(address))!=ZTS_ERR_OK) {
        close_udp();
        return 0;
    }
    active_handle=++next_handle;
    return active_handle;
}
namespace {
bool ready_handle(jlong handle) {
    if (handle<=0 || active_handle!=handle || udp<0) return false;
    if (state==Ready && transport_ready()) return true;
    close_udp();
    return false;
}
}
JNIEXPORT jint JNICALL Java_com_dsrnative_nexus_NativeNode_nativeSendUdp(
        JNIEnv* env,jclass,jlong handle,jbyteArray packet) {
    std::lock_guard guard(lock);
    if (!ready_handle(handle) || !packet) return -1;
    const jsize length=env->GetArrayLength(packet);
    if (length<28 || length>static_cast<jsize>(max_packet)) return -1;
    std::array<unsigned char,max_packet> buffer{};
    env->GetByteArrayRegion(packet,0,length,reinterpret_cast<jbyte*>(buffer.data()));
    if (env->ExceptionCheck()) return -1;
    auto sent=zts_bsd_send(udp,buffer.data(),static_cast<size_t>(length),0);
    if (sent==length) return length;
    if (transient_socket_error(sent)) return 0;
    close_udp();
    return -1;
}
JNIEXPORT jint JNICALL Java_com_dsrnative_nexus_NativeNode_nativeReceiveUdp(
        JNIEnv* env,jclass,jlong handle,jbyteArray output) {
    std::lock_guard guard(lock);
    if (!ready_handle(handle) || !output ||
        env->GetArrayLength(output)!=static_cast<jsize>(max_packet+1)) return -1;
    // Extra byte ensures a truncated oversized packet is never passed to AEAD.
    std::array<unsigned char,max_packet+1> buffer{};
    const auto received=zts_bsd_recv(udp,buffer.data(),buffer.size(),0);
    if (received>=0) {
        if (received<28 || received>static_cast<ssize_t>(max_packet)) return 0;
        env->SetByteArrayRegion(output,0,static_cast<jsize>(received),
            reinterpret_cast<const jbyte*>(buffer.data()));
        return env->ExceptionCheck() ? -1 : static_cast<jint>(received);
    }
    if (transient_socket_error(received)) return 0;
    close_udp();
    return -1;
}
JNIEXPORT void JNICALL Java_com_dsrnative_nexus_NativeNode_nativeCloseUdp(
        JNIEnv*,jclass,jlong handle) {
    std::lock_guard guard(lock);
    if (handle>0 && active_handle==handle) close_udp();
}

JNIEXPORT jbyteArray JNICALL Java_com_dsrnative_nexus_NativeNode_nativeSignIdentityChallenge(
        JNIEnv* env,jclass,jbyteArray transcript) {
    std::lock_guard guard(lock);
    if (state!=Ready || !transport_ready() || !transcript || env->GetArrayLength(transcript)!=97)
        return nullptr;
    std::array<unsigned char,97> input{};
    std::array<unsigned char,96> proof{};
    env->GetByteArrayRegion(transcript,0,input.size(),reinterpret_cast<jbyte*>(input.data()));
    if (env->ExceptionCheck()) return nullptr;
    if (zts_nexus_sign_identity_challenge(network,input.data(),input.size(),proof.data(),proof.size())!=ZTS_ERR_OK)
        return nullptr;
    jbyteArray output=env->NewByteArray(proof.size());
    if (output) env->SetByteArrayRegion(output,0,proof.size(),reinterpret_cast<const jbyte*>(proof.data()));
    return env->ExceptionCheck()?nullptr:output;
}
