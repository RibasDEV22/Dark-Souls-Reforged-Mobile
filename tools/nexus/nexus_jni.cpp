#include "com_dsrnative_nexus_NativeNode.h"
#include <ZeroTierSockets.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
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

// Caller holds lock. Terminal cleanup; no retry after initialization begins.
void finish(State terminal) {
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
